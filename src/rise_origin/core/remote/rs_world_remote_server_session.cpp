// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rs_world_remote_server_session.h"

#include <array>
#include <boost/asio/read.hpp>
#include <boost/asio/write.hpp>
#include <chrono>

#include "rise_origin/rsc/rs_rsc_archive.h"
#include "rise_origin/utils/serialization/rs_fast_serialization.h"
#include "rise_origin/utils/string/rs_format.h"
#include "rise_origin/utils/version/rs_version.h"

namespace rise {

/// Bytes a reader takes at a time, so a long payload keeps saying the other end is still there.
inline constexpr RBigSize RS_WORLD_REMOTE_READ_CHUNK_SIZE = 1 << 18;

RS_WorldRemoteServerSession::RS_WorldRemoteServerSession(
    RBigIndex id,
    boost::asio::ip::tcp::socket socket,
    boost::asio::ssl::context *tls_context,
    const rsc::RSC_SimulationRemote &config,
    RS_MemoryProvider *host_provider,
    RS_WorldUserDatabase *user_database
)
    : _id(id),
      _host_provider(host_provider),
      _user_database(user_database),
      _socket(std::move(socket)),
      _codec(config.codec, host_provider),
      _is_encoding_enabled(config.codec.is_encoding_enabled),
      _video_encode_min_pixel_num(config.codec.video_encode_min_pixel_num),
      _video_encode_thread_num(config.codec.video_encoder
                                   .as<rsc::RSC_SimulationRemoteVideoEncoderSoftwareAv1>()
                                   .thread_num),
      _client_timeout_seconds(config.client_timeout_seconds),
      _send_pack{RS_NdMemory<RByte>(0, host_provider), RS_NdMemory<RByte>(0, host_provider)},
      _tls_context(tls_context),
      _recv_pack(0, host_provider) {}

void RS_WorldRemoteServerSession::init() {
    if (logging::get("root")) {
        _logger = logging::get("root")->clone(format("world remote session {}", _id));
    }

    // A client that vanished without closing says nothing at all, so the kernel is asked to probe
    // for it and the reader is told by the failing read rather than waiting on it for ever.
    boost::system::error_code keep_alive_error;
    _socket.set_option(boost::asio::socket_base::keep_alive(true), keep_alive_error);
    _setLastReadTime();

    // Securing the connection is the first thing said over it, and it is done here rather than in
    // the constructor so that a client which cannot be secured is refused instead of ending the
    // thread that accepted it.
    if (_tls_context != nullptr) {
        _tls_stream = std::make_unique<boost::asio::ssl::stream<boost::asio::ip::tcp::socket &>>(
            _socket, *_tls_context
        );
        boost::system::error_code error;
        _tls_stream->handshake(boost::asio::ssl::stream_base::server, error);
        if (error) {
            RS_THROW(
                RS_CommunicationException("Cannot secure the connection: {}", error.message())
            );
        }
    }

    _write_queue = std::make_unique<RS_ThreadQueue>();
    _encode_queue = std::make_unique<RS_ThreadQueue>();
    _handle_queue = std::make_unique<RS_ThreadQueue>();
    _task_queue = std::make_unique<RS_ThreadQueue>();
    _ownership_queue = std::make_unique<RS_ThreadQueue>();
    _is_connected = true;
}

void RS_WorldRemoteServerSession::start(
    const std::shared_ptr<RS_WorldHandle> &handle,
    const std::string &user_name,
    RSE_WorldSessionScope scope,
    std::function<void()> on_disconnect
) {
    _user_name = user_name;
    _on_disconnect = std::move(on_disconnect);
    RS_WorldUserOwnership ownership = _user_database->findOwnership(user_name);

    // The client starts owning what it left behind, so coming back lands it on its own objects
    // rather than on a name it can no longer make.
    _handle = std::make_shared<RS_WorldSessionHandle>(
        handle,
        scope,
        ownership.resources,
        ownership.essences,
        ownership.entities,
        ownership.records,
        ownership.signals,
        ownership.recorders,
        ownership.controllers
    );
    for (const std::string &name : ownership.entities) {
        try {
            _handle->unfreezeEntity(name);
        } catch (const std::exception &error) {
            RS_LOG(_logger, warn, "Cannot unfreeze entity [{}]: {}.", name, error.what());
        }
    }

    RS_WorldRemoteServerHello answer;
    answer.session_id = _id;
    answer.engine_version = RS_ENGINE_VERSION;
    answer.is_encoding_enabled = _is_encoding_enabled;
    answer.video_encode_min_pixel_num = _video_encode_min_pixel_num;
    answer.video_encode_thread_num = _video_encode_thread_num;
    answer.status = RIndex(_handle->getStatus());
    answer.message_buffer_size = _handle->getMessageBufferSize();
    for (const RS_WorldMessage &message : _handle->getMessagesMatching()) {
        answer.message.push_back(_getMessageData(message));
    }

    RS_Bytes payload;
    RS_FastSerializer serializer{RS_FastSerializationContainer(payload)};
    serializer("hello", answer);
    if (!_writeMessage(RSE_WORLD_REMOTE_MESSAGE_TYPE_HANDSHAKE, 0, payload)) {
        RS_THROW(RS_CommunicationException("Cannot answer the handshake of '{}'", user_name));
    }

    _read_thread = std::thread(&RS_WorldRemoteServerSession::_readThreadFunc, this);
}

void RS_WorldRemoteServerSession::stop() {
    // The reader clears the connected flag the moment the socket closes, so the teardown is guarded
    // by its own flag rather than by that one.
    if (_is_stopped.exchange(true)) return;
    _is_connected = false;

    _closeSocket();
    _recv_ready.notify_all();
}

void RS_WorldRemoteServerSession::free() {
    if (_read_thread.joinable()) _read_thread.join();

    // The socket is closed by now, so a frame still waiting would only fail; each queue drops what
    // it holds and its own destructor waits for the one task already running.
    if (_write_queue) _write_queue->clear();
    if (_encode_queue) _encode_queue->clear();
    if (_handle_queue) _handle_queue->clear();
    if (_task_queue) _task_queue->clear();
    _write_queue.reset();
    _encode_queue.reset();
    _handle_queue.reset();
    _task_queue.reset();
    _ownership_queue.reset();

    _freezeOwnedEntities();
}

bool RS_WorldRemoteServerSession::isConnected() const { return _is_connected; }

RBigIndex RS_WorldRemoteServerSession::getId() const { return _id; }

const std::string &RS_WorldRemoteServerSession::getUserName() const { return _user_name; }

std::string RS_WorldRemoteServerSession::getError() const {
    std::lock_guard lock(_error_mutex);
    return _error;
}

RS_WorldRemoteClientHello RS_WorldRemoteServerSession::readHello() {
    RS_WorldRemoteMessageHeader header;
    if (!_readMessage(header, _recv_pack)) {
        RS_THROW(RS_CommunicationException("Cannot read the hello of client {}", _id));
    }

    RS_WorldRemoteClientHello hello;
    RS_FastDeserializer deserializer;
    deserializer.setData(RS_BytesView(_recv_pack.toMemoryPtr().as<RByte>(), _recv_pack.size()));
    deserializer("hello", hello);

    RS_Version client_version;
    RS_Version server_version;
    client_version.fromString(hello.engine_version);
    server_version.fromString(RS_ENGINE_VERSION);
    if (client_version.major != server_version.major ||
        client_version.minor != server_version.minor) {
        RS_THROW(RS_CommunicationException(
            "Client engine version [{}] cannot be served by [{}]",
            hello.engine_version,
            RS_ENGINE_VERSION
        ));
    }
    return hello;
}

void RS_WorldRemoteServerSession::sendStatus(RSE_WorldStatus status) {
    RS_WorldRemoteStatus data;
    data.status = RIndex(status);

    RS_Bytes payload;
    RS_FastSerializer serializer{RS_FastSerializationContainer(payload)};
    serializer("status", data);

    _queueWriteMessage(RSE_WORLD_REMOTE_MESSAGE_TYPE_STATUS, 0, std::move(payload));
}

void RS_WorldRemoteServerSession::sendMessages(const std::vector<RS_WorldMessage> &messages) {
    if (messages.empty()) return;

    RS_WorldRemoteHandleMessageResult data;
    for (const RS_WorldMessage &message : messages)
        data.message.push_back(_getMessageData(message));

    RS_Bytes payload;
    RS_FastSerializer serializer{RS_FastSerializationContainer(payload)};
    serializer("message", data);

    _queueWriteMessage(RSE_WORLD_REMOTE_MESSAGE_TYPE_MESSAGE, 0, std::move(payload));
}

std::future<bool> RS_WorldRemoteServerSession::sendControl(
    RBigFloat time,
    const std::vector<RS_WorldController> &controllers
) {
    // The controllers are read on the encoding thread while the caller waits on this future, which
    // is what lets every session pack its own step at once instead of one after another.
    return _encode_queue->submitTask([this, time, &controllers]() -> bool {
        if (!_is_connected) return false;

        // Every step is where a client that stopped feeding its transaction is noticed, so nothing
        // has to keep a clock of its own.
        _dropStaleTransaction();
        _getOwnedControllers(controllers);

        // Find a not used pack slot, or replace a waiting one that is still not sent.
        RIndex fill_index = RS_NULL_INDEX;
        {
            std::lock_guard lock(_send_mutex);
            for (RIndex i = 0; i < 2; i++) {
                if (_send_pack_state[i] == PackState::FREE) fill_index = i;
            }
            if (fill_index == RS_NULL_INDEX) {
                for (RIndex i = 0; i < 2; i++) {
                    if (_send_pack_state[i] == PackState::WAITING) fill_index = i;
                }
            }
            if (fill_index == RS_NULL_INDEX) {
                _setError("Every outgoing pack is busy");
                return false;
            }
            _send_pack_state[fill_index] = PackState::FILLING;
        }

        try {
            _codec.encodeServer(time, _owned_controller, _send_pack[fill_index]);
        } catch (const std::exception &error) {
            std::lock_guard lock(_send_mutex);
            _send_pack_state[fill_index] = PackState::FREE;
            _setError(format("Cannot pack the step: {}", error.what()));
            return false;
        }

        {
            std::lock_guard lock(_send_mutex);
            _send_pack_state[fill_index] = PackState::WAITING;
        }
        _queueWritePack();
        return true;
    });
}

bool RS_WorldRemoteServerSession::hasControl() const {
    std::lock_guard lock(_recv_mutex);
    return _has_recv_pack;
}

bool RS_WorldRemoteServerSession::waitControl(RFloat timeout_seconds) {
    std::unique_lock lock(_recv_mutex);
    return _recv_ready.wait_for(lock, std::chrono::duration<RFloat>(timeout_seconds), [this] {
        return _has_recv_pack || !_is_connected;
    }) && _has_recv_pack;
}

bool RS_WorldRemoteServerSession::recvControl(std::vector<RS_WorldController> &controllers) {
    // The read thread rebinds _recv_pack under the lock, make a stable reference first.
    RS_NdMemory<RByte> pack;
    {
        std::lock_guard lock(_recv_mutex);
        if (!_has_recv_pack) return false;
        _has_recv_pack = false;
        pack = _recv_pack;
    }

    _getOwnedControllers(controllers);
    if (_owned_controller.empty()) return true;

    try {
        _codec.decodeServer(pack, _owned_controller);
    } catch (const std::exception &error) {
        _setError(format("Cannot read the control: {}", error.what()));
        return false;
    }
    return true;
}

void RS_WorldRemoteServerSession::_readThreadFunc() {
    while (_is_connected) {
        RS_WorldRemoteMessageHeader header;
        RS_NdMemory<RByte> payload(0, _host_provider);
        if (!_readMessage(header, payload)) break;

        if (header.type == RSE_WORLD_REMOTE_MESSAGE_TYPE_CONTROL_RESPONSE) {
            std::lock_guard lock(_recv_mutex);
            _recv_pack = payload;
            _has_recv_pack = true;
            _recv_ready.notify_one();
        } else if (header.type == RSE_WORLD_REMOTE_MESSAGE_TYPE_HANDLE_REQUEST) {
            RS_WorldRemoteHandleRequest request;
            RS_FastDeserializer deserializer;
            deserializer.setData(RS_BytesView(payload.toMemoryPtr().as<RByte>(), payload.size()));
            deserializer("request", request);
            // Handing the call to its own thread keeps this one free to take the client's control
            // frame, which a synchronous step is waiting for while the call runs.
            RBigIndex request_id = header.request_id;
            _handle_queue->detachTask([this, request_id, request = std::move(request)] {
                RS_LOG(_logger, debug, "Serving handle call {} [{}].", request_id, request.method);
                _serveOrHoldHandleRequest(request_id, request);
            });
        }
    }
    RS_LOG(_logger, info, "Client disconnected.");
    _is_connected = false;
    _recv_ready.notify_all();
    if (_on_disconnect) _on_disconnect();
}

void RS_WorldRemoteServerSession::_closeSocket() {
    boost::system::error_code error;
    _socket.shutdown(boost::asio::ip::tcp::socket::shutdown_both, error);
    _socket.close(error);
}

void RS_WorldRemoteServerSession::_setError(const std::string &error) {
    RS_LOG(_logger, warn, "{}.", error);
    std::lock_guard lock(_error_mutex);
    _error = error;
}

void RS_WorldRemoteServerSession::_setLastReadTime() {
    _last_read_time = std::chrono::duration_cast<std::chrono::nanoseconds>(
                          std::chrono::steady_clock::now().time_since_epoch()
    )
                          .count();
}

bool RS_WorldRemoteServerSession::_readMessage(
    RS_WorldRemoteMessageHeader &header,
    RS_NdMemory<RByte> &payload
) {
    boost::system::error_code error;
    if (_tls_stream != nullptr) {
        boost::asio::read(*_tls_stream, boost::asio::buffer(&header, sizeof(header)), error);
    } else {
        boost::asio::read(_socket, boost::asio::buffer(&header, sizeof(header)), error);
    }
    if (error) return false;
    _setLastReadTime();

    payload.resize(header.size, false);
    if (header.size == 0) return true;

    RByte *data = payload.toMemoryPtr().as<RByte>();
    for (RBigSize read_size = 0; read_size < header.size;) {
        RBigSize chunk_size =
            RS_MIN(RBigSize(RS_WORLD_REMOTE_READ_CHUNK_SIZE), header.size - read_size);
        boost::asio::mutable_buffer buffer(data + read_size, chunk_size);
        if (_tls_stream != nullptr) {
            boost::asio::read(*_tls_stream, buffer, error);
        } else {
            boost::asio::read(_socket, buffer, error);
        }
        if (error) return false;
        _setLastReadTime();
        read_size += chunk_size;
    }
    return true;
}

bool RS_WorldRemoteServerSession::_writeMessage(
    RSE_WorldRemoteMessageType type,
    RBigIndex request_id,
    const RS_Bytes &payload
) {
    RS_WorldRemoteMessageHeader header;
    header.type = type;
    header.request_id = request_id;
    header.size = payload.size();

    std::array<boost::asio::const_buffer, 2> buffer = {
        boost::asio::buffer(&header, sizeof(header)),
        boost::asio::buffer(payload.ptr(), payload.size())
    };

    boost::system::error_code error;
    if (_tls_stream != nullptr) {
        boost::asio::write(*_tls_stream, buffer, error);
    } else {
        boost::asio::write(_socket, buffer, error);
    }
    return !error;
}

void RS_WorldRemoteServerSession::_queueWriteMessage(
    RSE_WorldRemoteMessageType type,
    RBigIndex request_id,
    RS_Bytes payload
) {
    if (!_write_queue) return;
    _write_queue->detachTask([this, type, request_id, payload = std::move(payload)] {
        if (_writeMessage(type, request_id, payload)) return;
        _setError("The connection ended while sending");
        _is_connected = false;
        _recv_ready.notify_all();
    });
}

void RS_WorldRemoteServerSession::_queueWritePack() {
    if (!_write_queue) return;
    _write_queue->detachTask([this] {
        RIndex index = RS_NULL_INDEX;
        {
            std::lock_guard lock(_send_mutex);
            for (RIndex i = 0; i < 2; i++) {
                if (_send_pack_state[i] == PackState::WAITING) index = i;
            }
            // Both slots are either empty or being filled, so there is nothing to send.
            if (index == RS_NULL_INDEX) return;
            _send_pack_state[index] = PackState::SENDING;
        }

        RS_Bytes payload(_send_pack[index].toMemoryPtr().as<RByte>(), _send_pack[index].size());
        bool is_written = _writeMessage(RSE_WORLD_REMOTE_MESSAGE_TYPE_CONTROL_REQUEST, 0, payload);

        {
            std::lock_guard lock(_send_mutex);
            _send_pack_state[index] = PackState::FREE;
        }
        if (is_written) return;
        _setError("The connection ended while sending the step");
        _is_connected = false;
        _recv_ready.notify_all();
    });
}

void RS_WorldRemoteServerSession::_serveOrHoldHandleRequest(
    RBigIndex request_id,
    const RS_WorldRemoteHandleRequest &request
) {
    std::unique_lock lock(_transaction_mutex);

    if (request.method == "beginModificationTransaction") {
        _is_transaction_open = true;
        _transaction_time = std::chrono::steady_clock::now();
        _transaction_request.clear();
        lock.unlock();

        RS_WorldRemoteHandleResponse response;
        response.is_ok = true;
        _queueResponse(request_id, response);
        return;
    }

    if (request.method == "endModificationTransaction") {
        _is_transaction_open = false;
        std::deque<std::pair<RBigIndex, RS_WorldRemoteHandleRequest>> held;
        held.swap(_transaction_request);
        lock.unlock();

        _dispatchTransaction(held);

        RS_WorldRemoteHandleResponse response;
        response.is_ok = true;
        _queueResponse(request_id, response);
        return;
    }

    // Nothing a client says inside its transaction is acted on until it closes it, so its calls
    // keep the order it made them in and the world sees them as one.
    if (_is_transaction_open) {
        _transaction_time = std::chrono::steady_clock::now();
        _transaction_request.emplace_back(request_id, request);
        return;
    }
    lock.unlock();

    _serveHandleRequest(request_id, request);
}

void RS_WorldRemoteServerSession::_dispatchTransaction(
    const std::deque<std::pair<RBigIndex, RS_WorldRemoteHandleRequest>> &held
) {
    if (held.empty()) return;

    // The world's api lock is taken here and given up at the end of this call, so it is held for
    // the dispatch and never for as long as a client takes to send its next word.
    _handle->beginModificationTransaction();
    for (const auto &[request_id, request] : held) _serveHandleRequest(request_id, request);
    _handle->endModificationTransaction();
}

void RS_WorldRemoteServerSession::_dropStaleTransaction() {
    std::deque<std::pair<RBigIndex, RS_WorldRemoteHandleRequest>> held;
    {
        std::lock_guard lock(_transaction_mutex);
        if (!_is_transaction_open) return;

        // A client in lockstep sends a control frame every step, so the wait is measured from what
        // it last said about its transaction rather than from what it last sent.
        std::chrono::duration<RFloat> waited = std::chrono::steady_clock::now() - _transaction_time;
        if (waited.count() < _client_timeout_seconds) return;

        _is_transaction_open = false;
        held.swap(_transaction_request);
    }

    RS_LOG(_logger, warn, "Transaction of '{}' went stale and was dropped.", _user_name);
    for (const auto &[request_id, request] : held) {
        RS_WorldRemoteHandleResponse response;
        response.is_ok = false;
        response.error = "The transaction was dropped, since it was left open";
        _queueResponse(request_id, response);
    }
}

void RS_WorldRemoteServerSession::_serveHandleRequest(
    RBigIndex request_id,
    const RS_WorldRemoteHandleRequest &request
) {
    const std::string &method = request.method;
    const RS_Bytes &bytes = request.argument;

    RS_WorldRemoteHandleResponse response;
    response.is_ok = true;
    try {
        // Identity and info.
        if (method == "name") {
            RS_WorldRemoteHandleStringResult result;
            result.value = _handle->name();
            response.result = _getResultBytes(result);
        } else if (method == "getInfo") {
            RS_WorldRemoteHandleStringResult result;
            result.value =
                _handle->getInfo(_getArgument<RS_WorldRemoteHandleNameArgument>(bytes).name);
            response.result = _getResultBytes(result);

            // State. Reading and waiting on the status are answered by the client, off the
            // status this session sends, so only the commands travel.
        } else if (method == "pause") {
            _handle->pause();
        } else if (method == "resume") {
            _handle->resume();
        } else if (method == "terminate") {
            _handle->terminate();

            // Messages.
        } else if (method == "setMessageBufferSize") {
            _handle->setMessageBufferSize(
                _getArgument<RS_WorldRemoteHandleSizeArgument>(bytes).size
            );

            // Modification transactions.
        } else if (method == "beginModificationTransaction") {
            _handle->beginModificationTransaction();
        } else if (method == "endModificationTransaction") {
            _handle->endModificationTransaction();

            // Root.
        } else if (method == "getWorld") {
            RS_WorldRemoteHandleRSCResult result;
            result.rsc = rsc::RS_RSCArchive::toBytesAny(_handle->getWorld());
            response.result = _getResultBytes(result);
        } else if (method == "getWorldCharacterizationNames") {
            RS_WorldCharacterizationNames result = _handle->getWorldCharacterizationNames();
            response.result = _getResultBytes(result);
        } else if (method == "getModifiableCharacterizationNames") {
            RS_WorldCharacterizationNames result = _handle->getModifiableCharacterizationNames();
            response.result = _getResultBytes(result);
        } else if (method == "getOwnedCharacterizationNames") {
            RS_WorldCharacterizationNames result = _handle->getOwnedCharacterizationNames();
            response.result = _getResultBytes(result);
        } else if (method == "setSimulation") {
            auto argument = _getArgument<RS_WorldRemoteHandleRSCArgument>(bytes);
            _queueTask(
                request_id,
                _handle->setSimulation(
                    rsc::RS_RSCArchive::fromBytes<rsc::RSC_Simulation>(argument.rsc.toView())
                )
            );
            return;

            // Resource.
        } else if (method == "addResource") {
            auto value = _getRSCArgument<rsc::RSC_ResourceVariant>(bytes);
            std::string name = _getRSCName(value);
            _checkOwnership(RSE_WORLD_USER_OBJECT_TYPE_RESOURCE, name);
            RS_WorldTask task = _handle->addResource(value);
            _queueResolveOwnership(RSE_WORLD_USER_OBJECT_TYPE_RESOURCE, name, task, true);
            _queueTask(request_id, task);
            return;
        } else if (method == "removeResource") {
            std::string name = _getArgument<RS_WorldRemoteHandleNameArgument>(bytes).name;
            RS_WorldTask task = _handle->removeResource(name);
            _queueResolveOwnership(RSE_WORLD_USER_OBJECT_TYPE_RESOURCE, name, task, false);
            _queueTask(request_id, task);
            return;
        } else if (method == "findResource") {
            RS_WorldRemoteHandleRSCResult result;
            result.rsc = rsc::RS_RSCArchive::toBytesVariant(
                _handle->findResource(_getArgument<RS_WorldRemoteHandleNameArgument>(bytes).name)
            );
            response.result = _getResultBytes(result);
        } else if (method == "findResourceGID") {
            RS_WorldRemoteHandleIndexResult result;
            result.value = _handle->findResourceGID(
                _getArgument<RS_WorldRemoteHandleNameArgument>(bytes).name
            );
            response.result = _getResultBytes(result);
        } else if (method == "findResourceName") {
            RS_WorldRemoteHandleStringResult result;
            result.value =
                _handle->findResourceName(_getArgument<RS_WorldRemoteHandleGidArgument>(bytes).gid);
            response.result = _getResultBytes(result);

            // Essence.
        } else if (method == "addEssence") {
            auto value = _getRSCArgument<rsc::RSC_EssenceVariant>(bytes);
            std::string name = _getRSCName(value);
            _checkOwnership(RSE_WORLD_USER_OBJECT_TYPE_ESSENCE, name);
            RS_WorldTask task = _handle->addEssence(value);
            _queueResolveOwnership(RSE_WORLD_USER_OBJECT_TYPE_ESSENCE, name, task, true);
            _queueTask(request_id, task);
            return;
        } else if (method == "updateEssence") {
            auto argument = _getArgument<RS_WorldRemoteHandleNameAndRSCArgument>(bytes);
            rsc::RSC_EssenceVariant essence;
            rsc::RS_RSCArchive::fromBytesVariant(argument.rsc.toView(), essence);
            _queueTask(request_id, _handle->updateEssence(argument.name, essence));
            return;
        } else if (method == "removeEssence") {
            std::string name = _getArgument<RS_WorldRemoteHandleNameArgument>(bytes).name;
            RS_WorldTask task = _handle->removeEssence(name);
            _queueResolveOwnership(RSE_WORLD_USER_OBJECT_TYPE_ESSENCE, name, task, false);
            _queueTask(request_id, task);
            return;
        } else if (method == "findEssence") {
            RS_WorldRemoteHandleRSCResult result;
            result.rsc = rsc::RS_RSCArchive::toBytesVariant(
                _handle->findEssence(_getArgument<RS_WorldRemoteHandleNameArgument>(bytes).name)
            );
            response.result = _getResultBytes(result);
        } else if (method == "findEssenceGID") {
            RS_WorldRemoteHandleIndexResult result;
            result.value =
                _handle->findEssenceGID(_getArgument<RS_WorldRemoteHandleNameArgument>(bytes).name);
            response.result = _getResultBytes(result);
        } else if (method == "findEssenceName") {
            RS_WorldRemoteHandleStringResult result;
            result.value =
                _handle->findEssenceName(_getArgument<RS_WorldRemoteHandleGidArgument>(bytes).gid);
            response.result = _getResultBytes(result);

            // Entity.
        } else if (method == "addEntity") {
            auto value = _getRSCArgument<rsc::RSC_EntityVariant>(bytes);
            std::string name = _getRSCName(value);
            _checkOwnership(RSE_WORLD_USER_OBJECT_TYPE_ENTITY, name);
            RS_WorldTask task = _handle->addEntity(value);
            _queueResolveOwnership(RSE_WORLD_USER_OBJECT_TYPE_ENTITY, name, task, true);
            _queueTask(request_id, task);
            return;
        } else if (method == "removeEntity") {
            std::string name = _getArgument<RS_WorldRemoteHandleNameArgument>(bytes).name;
            RS_WorldTask task = _handle->removeEntity(name);
            _queueResolveOwnership(RSE_WORLD_USER_OBJECT_TYPE_ENTITY, name, task, false);
            _queueTask(request_id, task);
            return;
        } else if (method == "freezeEntity") {
            _queueTask(
                request_id,
                _handle->freezeEntity(_getArgument<RS_WorldRemoteHandleNameArgument>(bytes).name)
            );
            return;
        } else if (method == "unfreezeEntity") {
            _queueTask(
                request_id,
                _handle->unfreezeEntity(_getArgument<RS_WorldRemoteHandleNameArgument>(bytes).name)
            );
            return;
        } else if (method == "findEntity") {
            RS_WorldRemoteHandleRSCResult result;
            result.rsc = rsc::RS_RSCArchive::toBytesVariant(
                _handle->findEntity(_getArgument<RS_WorldRemoteHandleNameArgument>(bytes).name)
            );
            response.result = _getResultBytes(result);
        } else if (method == "isEntityFrozen") {
            RS_WorldRemoteHandleBoolResult result;
            result.value =
                _handle->isEntityFrozen(_getArgument<RS_WorldRemoteHandleNameArgument>(bytes).name);
            response.result = _getResultBytes(result);
        } else if (method == "findEntityGID") {
            RS_WorldRemoteHandleIndexResult result;
            result.value =
                _handle->findEntityGID(_getArgument<RS_WorldRemoteHandleNameArgument>(bytes).name);
            response.result = _getResultBytes(result);
        } else if (method == "findEntityName") {
            RS_WorldRemoteHandleStringResult result;
            result.value =
                _handle->findEntityName(_getArgument<RS_WorldRemoteHandleGidArgument>(bytes).gid);
            response.result = _getResultBytes(result);

            // Record.
        } else if (method == "addRecord") {
            auto value = _getRSCArgument<rsc::RSC_RecordVariant>(bytes);
            std::string name = _getRSCName(value);
            _checkOwnership(RSE_WORLD_USER_OBJECT_TYPE_RECORD, name);
            RS_WorldTask task = _handle->addRecord(value);
            _queueResolveOwnership(RSE_WORLD_USER_OBJECT_TYPE_RECORD, name, task, true);
            _queueTask(request_id, task);
            return;
        } else if (method == "removeRecord") {
            std::string name = _getArgument<RS_WorldRemoteHandleNameArgument>(bytes).name;
            RS_WorldTask task = _handle->removeRecord(name);
            _queueResolveOwnership(RSE_WORLD_USER_OBJECT_TYPE_RECORD, name, task, false);
            _queueTask(request_id, task);
            return;
        } else if (method == "findRecord") {
            RS_WorldRemoteHandleRSCResult result;
            result.rsc = rsc::RS_RSCArchive::toBytesVariant(
                _handle->findRecord(_getArgument<RS_WorldRemoteHandleNameArgument>(bytes).name)
            );
            response.result = _getResultBytes(result);
        } else if (method == "findRecordGID") {
            RS_WorldRemoteHandleIndexResult result;
            result.value =
                _handle->findRecordGID(_getArgument<RS_WorldRemoteHandleNameArgument>(bytes).name);
            response.result = _getResultBytes(result);
        } else if (method == "findRecordName") {
            RS_WorldRemoteHandleStringResult result;
            result.value =
                _handle->findRecordName(_getArgument<RS_WorldRemoteHandleGidArgument>(bytes).gid);
            response.result = _getResultBytes(result);

            // Signal.
        } else if (method == "addSignal") {
            auto value = _getRSCArgument<rsc::RSC_SignalVariant>(bytes);
            std::string name = _getRSCName(value);
            _checkOwnership(RSE_WORLD_USER_OBJECT_TYPE_SIGNAL, name);
            RS_WorldTask task = _handle->addSignal(value);
            _queueResolveOwnership(RSE_WORLD_USER_OBJECT_TYPE_SIGNAL, name, task, true);
            _queueTask(request_id, task);
            return;
        } else if (method == "removeSignal") {
            std::string name = _getArgument<RS_WorldRemoteHandleNameArgument>(bytes).name;
            RS_WorldTask task = _handle->removeSignal(name);
            _queueResolveOwnership(RSE_WORLD_USER_OBJECT_TYPE_SIGNAL, name, task, false);
            _queueTask(request_id, task);
            return;
        } else if (method == "findSignal") {
            RS_WorldRemoteHandleRSCResult result;
            result.rsc = rsc::RS_RSCArchive::toBytesVariant(
                _handle->findSignal(_getArgument<RS_WorldRemoteHandleNameArgument>(bytes).name)
            );
            response.result = _getResultBytes(result);
        } else if (method == "findSignalGID") {
            RS_WorldRemoteHandleIndexResult result;
            result.value =
                _handle->findSignalGID(_getArgument<RS_WorldRemoteHandleNameArgument>(bytes).name);
            response.result = _getResultBytes(result);
        } else if (method == "findSignalName") {
            RS_WorldRemoteHandleStringResult result;
            result.value =
                _handle->findSignalName(_getArgument<RS_WorldRemoteHandleGidArgument>(bytes).gid);
            response.result = _getResultBytes(result);

            // Recorder.
        } else if (method == "addRecorder") {
            auto value = _getRSCArgument<rsc::RSC_RecorderVariant>(bytes);
            std::string name = _getRSCName(value);
            _checkOwnership(RSE_WORLD_USER_OBJECT_TYPE_RECORDER, name);
            RS_WorldTask task = _handle->addRecorder(value);
            _queueResolveOwnership(RSE_WORLD_USER_OBJECT_TYPE_RECORDER, name, task, true);
            _queueTask(request_id, task);
            return;
        } else if (method == "removeRecorder") {
            std::string name = _getArgument<RS_WorldRemoteHandleNameArgument>(bytes).name;
            RS_WorldTask task = _handle->removeRecorder(name);
            _queueResolveOwnership(RSE_WORLD_USER_OBJECT_TYPE_RECORDER, name, task, false);
            _queueTask(request_id, task);
            return;
        } else if (method == "findRecorder") {
            RS_WorldRemoteHandleRSCResult result;
            result.rsc = rsc::RS_RSCArchive::toBytesVariant(
                _handle->findRecorder(_getArgument<RS_WorldRemoteHandleNameArgument>(bytes).name)
            );
            response.result = _getResultBytes(result);
        } else if (method == "findRecorderGID") {
            RS_WorldRemoteHandleIndexResult result;
            result.value = _handle->findRecorderGID(
                _getArgument<RS_WorldRemoteHandleNameArgument>(bytes).name
            );
            response.result = _getResultBytes(result);
        } else if (method == "findRecorderName") {
            RS_WorldRemoteHandleStringResult result;
            result.value =
                _handle->findRecorderName(_getArgument<RS_WorldRemoteHandleGidArgument>(bytes).gid);
            response.result = _getResultBytes(result);

            // Controller.
        } else if (method == "addController") {
            auto controller = _getRSCArgument<rsc::RSC_ControllerVariant>(bytes);
            std::string name = _getRSCName(controller);
            _checkOwnership(RSE_WORLD_USER_OBJECT_TYPE_CONTROLLER, name);
            RS_WorldTask task = _handle->addController(controller);
            _queueResolveOwnership(RSE_WORLD_USER_OBJECT_TYPE_CONTROLLER, name, task, true);
            _queueTask(request_id, task);
            return;
        } else if (method == "removeController") {
            std::string name = _getArgument<RS_WorldRemoteHandleNameArgument>(bytes).name;
            RS_WorldTask task = _handle->removeController(name);
            _queueResolveOwnership(RSE_WORLD_USER_OBJECT_TYPE_CONTROLLER, name, task, false);
            _queueTask(request_id, task);
            return;
        } else if (method == "findController") {
            RS_WorldRemoteHandleRSCResult result;
            result.rsc = rsc::RS_RSCArchive::toBytesVariant(
                _handle->findController(_getArgument<RS_WorldRemoteHandleNameArgument>(bytes).name)
            );
            response.result = _getResultBytes(result);
        } else if (method == "findControllerGID") {
            RS_WorldRemoteHandleIndexResult result;
            result.value = _handle->findControllerGID(
                _getArgument<RS_WorldRemoteHandleNameArgument>(bytes).name
            );
            response.result = _getResultBytes(result);
        } else if (method == "findControllerName") {
            RS_WorldRemoteHandleStringResult result;
            result.value = _handle->findControllerName(
                _getArgument<RS_WorldRemoteHandleGidArgument>(bytes).gid
            );
            response.result = _getResultBytes(result);
        } else {
            RS_THROW(RS_CommunicationException("Handle method [{}] is unknown", method));
        }
    } catch (const std::exception &error) {
        RS_LOG(_logger, warn, "Handle call [{}] failed: {}.", method, error.what());
        response.is_ok = false;
        response.result = RS_Bytes();
        response.error = error.what();
    }
    _queueResponse(request_id, response);
}

void RS_WorldRemoteServerSession::_queueTask(RBigIndex request_id, RS_WorldTask task) {
    _task_queue->detachTask([this, request_id, task = std::move(task)] {
        // The command runs on the world's own thread, so waiting here is what keeps the server of
        // handle calls free to take this client's next one.
        RS_WorldTaskData data = task.get();

        RS_WorldRemoteHandleResponse response;
        response.is_ok = !data.is<RS_WorldTaskDataFailed>();
        if (data.is<RS_WorldTaskDataFailed>()) {
            response.error = data.as<RS_WorldTaskDataFailed>().error;
        } else if (data.is<RS_WorldTaskDataCreated>()) {
            response.created_gid = data.as<RS_WorldTaskDataCreated>().gid;
            response.created_name = data.as<RS_WorldTaskDataCreated>().name;
        }
        _queueResponse(request_id, response);
    });
}

void RS_WorldRemoteServerSession::_queueResponse(
    RBigIndex request_id,
    RS_WorldRemoteHandleResponse &response
) {
    RS_Bytes payload;
    RS_FastSerializer serializer{RS_FastSerializationContainer(payload)};
    serializer("response", response);

    _queueWriteMessage(
        RSE_WORLD_REMOTE_MESSAGE_TYPE_HANDLE_RESPONSE, request_id, std::move(payload)
    );
}

void RS_WorldRemoteServerSession::_checkOwnership(
    RSE_WorldUserObjectType type,
    const std::string &name
) {
    std::string owner = _user_database->findOwner(type, name);
    if (!owner.empty() && owner != _user_name) {
        RS_THROW(RS_InvalidAccessException("Name [{}] is held by another account", name));
    }
}

void RS_WorldRemoteServerSession::_queueResolveOwnership(
    RSE_WorldUserObjectType type,
    const std::string &name,
    const RS_WorldTask &task,
    bool is_added
) {
    if (!_ownership_queue) return;
    _ownership_queue->detachTask([this, type, name, task, is_added] {
        // An account holds a name from the moment its object was made until the moment it is gone,
        // so a command that did not happen leaves the record exactly as it was.
        if (!task.isValid() || task.get().is<RS_WorldTaskDataFailed>()) return;
        if (is_added) {
            _user_database->setOwner(type, name, _user_name);
        } else {
            _user_database->clearOwner(type, name);
        }
    });
}

void RS_WorldRemoteServerSession::_getOwnedControllers(
    const std::vector<RS_WorldController> &controllers
) {
    std::lock_guard lock(_owned_controller_mutex);
    _owned_controller.clear();
    for (const RS_WorldController &controller : controllers) {
        if (_handle->checkControllerOwnership(controller.name)) {
            _owned_controller.push_back(controller);
        }
    }
}

void RS_WorldRemoteServerSession::_freezeOwnedEntities() {
    if (!_handle) return;

    RSize frozen_num = 0;
    RS_WorldCharacterizationNames owned = _handle->getOwnedCharacterizationNames();
    for (const std::string &name : owned.entities) {
        try {
            _handle->freezeEntity(name);
            frozen_num++;
        } catch (const std::exception &error) {
            RS_LOG(_logger, warn, "Cannot freeze entity [{}]: {}.", name, error.what());
        }
    }
    if (frozen_num > 0) {
        RS_LOG(_logger, info, "Froze {} entities of '{}'.", frozen_num, _user_name);
    }
}

RS_WorldRemoteHandleMessage RS_WorldRemoteServerSession::_getMessageData(
    const RS_WorldMessage &message
) {
    RS_WorldRemoteHandleMessage data;
    data.index = message.index;
    data.time =
        std::chrono::duration_cast<std::chrono::nanoseconds>(message.time.time_since_epoch())
            .count();
    data.level = RIndex(message.level);
    data.text = message.text;
    return data;
}

}  // namespace rise
