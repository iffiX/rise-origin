// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rs_world_remote_client.h"

#include <array>
#include <boost/asio/connect.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/post.hpp>
#include <boost/asio/read.hpp>
#include <boost/asio/write.hpp>
#include <chrono>
#include <cstring>

#include "rise_origin/rsc/rs_rsc_archive.h"
#include "rise_origin/utils/serialization/rs_fast_serialization.h"
#include "rise_origin/utils/string/rs_format.h"
#include "rise_origin/utils/version/rs_version.h"
#include "rs_world_remote_data.h"

namespace rise {

RS_WorldRemoteClient::RS_WorldRemoteClient(RS_MemoryProvider *host_provider)
    : _host_provider(host_provider),
      _status_receiver(std::make_shared<RS_WorldStatusReceiver>()),
      _socket(_io_context),
      _heartbeat_timer(_io_context) {}

void RS_WorldRemoteClient::init() {
    if (logging::get("root")) {
        _logger = logging::get("root")->clone("world remote client");
    }
    for (Pack &pack : _recv_packs) pack.memory = RS_NdMemory<RByte>(0, _host_provider);
}

void RS_WorldRemoteClient::connect(
    const std::string &url,
    const std::string &username,
    const std::string &password
) {
    if (_is_connected) {
        RS_THROW(
            RS_CommunicationException("Client is already connected, session [{}]", _session_id)
        );
    }

    std::string address;
    std::string port;
    bool is_tls_enabled = false;
    _readUrl(url, address, port, is_tls_enabled);

    // The handshake is the one exchange that runs on the calling thread, since there is nothing to
    // serve until it is done. Every way out of it closes the connection again rather than leaving
    // one nobody holds.
    try {
        _handshakeOpenConnection(url, address, port, is_tls_enabled);
        _handshakeExchangeHello(url, username, password);
    } catch (...) {
        _tls_stream.reset();
        _tls_context.reset();
        boost::system::error_code error;
        _socket.shutdown(boost::asio::ip::tcp::socket::shutdown_both, error);
        _socket.close(error);
        throw;
    }

    // The connection counts as made once the server has answered for it, so a handshake that failed
    // never leaves a client that believes it is connected.
    _last_alive_time = _getNowTime();
    _last_send_time = _last_alive_time;
    _is_connected = true;

    RS_LOG(_logger, debug, "Connected to server as '{}', session {}.", username, _session_id);
    _io_thread = std::thread(&RS_WorldRemoteClient::_ioThreadFunc, this);
}

void RS_WorldRemoteClient::disconnect() {
    // Thread safe stop guard, so the connection is ended once however many ask for it.
    if (_is_disconnected.exchange(true)) return;
    _status_receiver->close();
    _is_connected = false;

    // The socket is closed by the io thread or by free, never from here, since a close under a
    // running read is what corrupts the reactor.
    _io_context.stop();
    _wakeEveryWaiter();
}

void RS_WorldRemoteClient::free() {
    if (_io_thread.joinable()) _io_thread.join();

    boost::system::error_code error;
    _socket.shutdown(boost::asio::ip::tcp::socket::shutdown_both, error);
    _socket.close(error);

    _codec.reset();
    _tls_stream.reset();
    _tls_context.reset();
    _frames.clear();
    _sending = IOFrame();
    _reading = IOFrame();
    {
        std::lock_guard lock(_buffer_mutex);
        for (Pack &pack : _recv_packs) {
            pack.memory = RS_NdMemory<RByte>();
            pack.state = PackState::FREE;
        }
    }
    {
        std::lock_guard lock(_message_mutex);
        _message.clear();
    }
    {
        std::lock_guard lock(_pending_mutex);
        _pending_response.clear();
        _pending_task.clear();
    }
}

bool RS_WorldRemoteClient::isConnected() const { return _is_connected; }

RBigIndex RS_WorldRemoteClient::getSessionId() const { return _session_id; }

const std::string &RS_WorldRemoteClient::getWorldName() const { return _world_name; }

const std::shared_ptr<RS_WorldStatusReceiver> &RS_WorldRemoteClient::getStatusReceiver() const {
    return _status_receiver;
}

bool RS_WorldRemoteClient::exchange(RBigFloat &time, std::vector<RS_WorldController> &controllers) {
    // The callback ran between calls, so what the controllers hold now is this client's control.
    // A client that holds none still answers, since the world waits for every client it stepped.
    RS_NdMemory<RByte> pack(0, _host_provider);
    try {
        _codec->encodeClient(controllers, pack);
    } catch (const std::exception &error) {
        RS_LOG(_logger, warn, "Cannot pack the control: {}.", error.what());
        return false;
    }
    _ioQueueFrame(
        RSE_WORLD_REMOTE_MESSAGE_TYPE_CONTROL_RESPONSE,
        0,
        RS_Bytes(pack.toMemoryPtr().as<RByte>(), pack.size())
    );

    // The server sends a step every time, whether or not this client holds a controller, so the
    // wait is only ended by a step or by the connection going. The heartbeat is what says the
    // server is gone, so no wait here needs a deadline of its own.
    RIndex index = RS_NULL_INDEX;
    {
        std::unique_lock lock(_buffer_mutex);
        _buffer_ready_cv.wait(lock, [this] {
            return _findNewestReadyPackIndex(_recv_packs) != RS_NULL_INDEX || !_is_connected;
        });
        index = _takeNewestReadyPackIndex(_recv_packs);
    }
    if (index == RS_NULL_INDEX) return false;

    bool is_read = true;
    try {
        _codec->decodeClient(_recv_packs[index].memory, time, controllers);
    } catch (const std::exception &error) {
        RS_LOG(_logger, warn, "Cannot read the step: {}.", error.what());
        is_read = false;
    }

    std::lock_guard lock(_buffer_mutex);
    _recv_packs[index].state = PackState::FREE;
    return is_read;
}

void RS_WorldRemoteClient::callHandle(
    const RS_WorldRemoteHandleRequest &request,
    RS_WorldRemoteHandleResponse &response
) {
    RS_Bytes payload;
    RS_FastSerializer serializer{RS_FastSerializationContainer(payload)};
    serializer("request", const_cast<RS_WorldRemoteHandleRequest &>(request));

    RBigIndex request_id = _next_request_id++;
    _ioQueueFrame(RSE_WORLD_REMOTE_MESSAGE_TYPE_HANDLE_REQUEST, request_id, std::move(payload));

    // Every call is answered, a read inside a transaction included, so the wait is only ended by
    // the answer or by the connection going.
    std::unique_lock lock(_pending_mutex);
    _pending_ready_cv.wait(lock, [this, request_id] {
        return _pending_response.count(request_id) > 0 || !_is_connected;
    });

    auto answer = _pending_response.find(request_id);
    if (answer == _pending_response.end()) {
        _status_receiver->requireValid();
        RS_THROW(RS_CommunicationException("The connection dropped before the answer arrived"));
    }
    response = answer->second;
    _pending_response.erase(answer);
}

std::shared_future<RS_WorldTaskData> RS_WorldRemoteClient::callHandleTask(
    const RS_WorldRemoteHandleRequest &request
) {
    RS_Bytes payload;
    RS_FastSerializer serializer{RS_FastSerializationContainer(payload)};
    serializer("request", const_cast<RS_WorldRemoteHandleRequest &>(request));

    PendingTask pending;
    pending.method = request.method;
    std::shared_future<RS_WorldTaskData> future = pending.promise.get_future().share();

    // The call is registered before it is sent, so its answer cannot arrive first and find
    // nobody waiting for it. The io thread clears the flag before it answers what it holds, so a
    // call reading the flag under this lock is either answered by it or answered here.
    RBigIndex request_id = _next_request_id++;
    {
        std::lock_guard lock(_pending_mutex);
        if (!_is_connected) {
            _failPendingTask(pending.promise);
            return future;
        }
        _pending_task.emplace(request_id, std::move(pending));
    }
    _ioQueueFrame(RSE_WORLD_REMOTE_MESSAGE_TYPE_HANDLE_REQUEST, request_id, std::move(payload));
    return future;
}

std::vector<RS_WorldMessage> RS_WorldRemoteClient::getWorldMessages(
    RSize max_count,
    RBigIndex oldest_index,
    RBigIndex newest_index,
    RSE_WorldMessageLevel level
) const {
    std::lock_guard lock(_message_mutex);
    std::vector<RS_WorldMessage> result;
    for (const RS_WorldMessage &message : _message) {
        if (message.index < oldest_index) continue;
        if (message.index >= newest_index) break;
        if (message.level < level) continue;
        result.push_back(message);
    }
    if (result.size() > max_count) {
        result.erase(result.begin(), result.end() - static_cast<std::ptrdiff_t>(max_count));
    }
    return result;
}

RBigIndex RS_WorldRemoteClient::getNewestWorldMessageIndex() const {
    std::lock_guard lock(_message_mutex);
    if (_message.empty()) return RS_NULL_BIG_INDEX;
    return _message.back().index;
}

RBigIndex RS_WorldRemoteClient::getOldestWorldMessageIndex() const {
    std::lock_guard lock(_message_mutex);
    if (_message.empty()) return RS_NULL_BIG_INDEX;
    return _message.front().index;
}

RSize RS_WorldRemoteClient::getWorldMessageBufferSize() const {
    std::lock_guard lock(_message_mutex);
    return _message_capacity;
}

void RS_WorldRemoteClient::setWorldMessageBufferSize(RSize max_messages) {
    std::lock_guard lock(_message_mutex);
    _message_capacity = max_messages;
    while (_message.size() > _message_capacity) _message.pop_front();
}

RS_WorldMessage RS_WorldRemoteClient::waitForWorldMessage(RSE_WorldMessageLevel level) {
    std::unique_lock lock(_message_mutex);
    RBigIndex since = _message.empty() ? 0 : _message.back().index + 1;
    RS_WorldMessage found;
    _message_ready_cv.wait(lock, [this, since, level, &found] {
        for (const RS_WorldMessage &message : _message) {
            if (message.index < since) continue;
            if (message.level < level) continue;
            found = message;
            return true;
        }
        return !_status_receiver->isValid();
    });
    return found;
}

void RS_WorldRemoteClient::_ioThreadFunc() {
    _ioReadOneFrame();
    _ioCheckConnection();
    _io_context.run();

    RS_LOG(_logger, info, "Disconnected.");
    _status_receiver->fail("The connection ended");
    _is_connected = false;
    _wakeEveryWaiter();

    // A call still waiting when the connection ends is finished as never answered, so nothing
    // blocks on a task that can never arrive.
    std::lock_guard lock(_pending_mutex);
    for (auto &[request_id, pending] : _pending_task) _failPendingTask(pending.promise);
    _pending_task.clear();
    _pending_ready_cv.notify_all();
}

void RS_WorldRemoteClient::_ioReadOneFrame() {
    if (!_is_connected) return;

    auto on_payload = [this](const boost::system::error_code &error, size_t) {
        if (error) {
            _ioCloseConnection(format("The connection ended while reading: {}", error.message()));
            return;
        }
        _ioDispatchFrame();
        _ioReadOneFrame();
    };

    auto on_header = [this, on_payload](const boost::system::error_code &error, size_t) {
        if (error) {
            _ioCloseConnection(format("The connection ended while reading: {}", error.message()));
            return;
        }

        // What the server may send is fixed, so a frame of any other kind is a server this client
        // cannot read.
        RSE_WorldRemoteMessageType type = _reading.header.type;
        if (type != RSE_WORLD_REMOTE_MESSAGE_TYPE_STATUS &&
            type != RSE_WORLD_REMOTE_MESSAGE_TYPE_INFO &&
            type != RSE_WORLD_REMOTE_MESSAGE_TYPE_MESSAGE &&
            type != RSE_WORLD_REMOTE_MESSAGE_TYPE_HANDLE_RESPONSE &&
            type != RSE_WORLD_REMOTE_MESSAGE_TYPE_CONTROL_REQUEST &&
            type != RSE_WORLD_REMOTE_MESSAGE_TYPE_HEARTBEAT) {
            _ioCloseConnection(
                format("The server sent a {} frame it cannot send here", enumToString(type))
            );
            return;
        }
        if (_reading.header.size > RS_WORLD_REMOTE_MAX_FRAME_SIZE) {
            _ioCloseConnection(format(
                "The server sent a {} frame of {} bytes, over the {} threshold",
                enumToString(type),
                _reading.header.size,
                RS_WORLD_REMOTE_MAX_FRAME_SIZE
            ));
            return;
        }

        // A step is read straight into the pack it will be decoded from, so the biggest frame of
        // all is never copied. Every other frame is small and lands in the reused payload.
        _reading.pack_index = RS_NULL_INDEX;
        boost::asio::mutable_buffer buffer;
        if (type == RSE_WORLD_REMOTE_MESSAGE_TYPE_CONTROL_REQUEST) {
            {
                std::lock_guard lock(_buffer_mutex);
                _reading.pack_index = _takeWritablePackIndex(_recv_packs);
            }
            if (_reading.pack_index == RS_NULL_INDEX) {
                _ioCloseConnection("Both step packs are being read, so this step cannot be taken");
                return;
            }

            // Protect from memory resize exception.
            try {
                _recv_packs[_reading.pack_index].memory.resize(_reading.header.size, false);
            } catch (const std::exception &failure) {
                _ioCloseConnection(format("Failed to read payload: {}", failure.what()));
                return;
            }
            buffer = boost::asio::mutable_buffer(
                _recv_packs[_reading.pack_index].memory.toMemoryPtr().as<RByte>(),
                _reading.header.size
            );
        } else {
            // Protect from memory resize exception.
            try {
                _reading.payload.resize(_reading.header.size, false);
            } catch (const std::exception &failure) {
                _ioCloseConnection(format("Failed to read payload: {}", failure.what()));
                return;
            }
            buffer = boost::asio::mutable_buffer(_reading.payload.ptr(), _reading.header.size);
        }

        if (_reading.header.size == 0) {
            _ioDispatchFrame();
            _ioReadOneFrame();
            return;
        }
        if (_tls_stream != nullptr) {
            boost::asio::async_read(*_tls_stream, buffer, on_payload);
        } else {
            boost::asio::async_read(_socket, buffer, on_payload);
        }
    };

    boost::asio::mutable_buffer buffer(&_reading.header, sizeof(_reading.header));
    if (_tls_stream != nullptr) {
        boost::asio::async_read(*_tls_stream, buffer, on_header);
    } else {
        boost::asio::async_read(_socket, buffer, on_header);
    }
}

void RS_WorldRemoteClient::_ioWriteOneFrame() {
    if (!_is_connected || _is_writing || _frames.empty()) return;

    _sending = std::move(_frames.front());
    _frames.pop_front();
    _is_writing = true;
    _last_send_time = _getNowTime();

    // The frame is held whole until the write is done, since the buffers below are read long after
    // this call has returned.
    std::array<boost::asio::const_buffer, 2> buffer = {
        boost::asio::buffer(&_sending.header, sizeof(_sending.header)),
        boost::asio::buffer(_sending.payload.ptr(), _sending.payload.size())
    };

    auto on_written = [this](const boost::system::error_code &error, size_t) {
        _sending = IOFrame();
        _is_writing = false;
        if (error) {
            _ioCloseConnection(format("The connection ended while sending: {}", error.message()));
            return;
        }
        _ioWriteOneFrame();
    };

    if (_tls_stream != nullptr) {
        boost::asio::async_write(*_tls_stream, buffer, on_written);
    } else {
        boost::asio::async_write(_socket, buffer, on_written);
    }
}

void RS_WorldRemoteClient::_ioDispatchFrame() {
    // A whole frame arrived, so the server is there.
    _last_alive_time = _getNowTime();

    RS_BytesView payload = _reading.payload.toView();
    try {
        if (_reading.header.type == RSE_WORLD_REMOTE_MESSAGE_TYPE_STATUS) {
            RS_WorldRemoteStatus data;
            RS_FastDeserializer deserializer;
            deserializer.setData(payload);
            deserializer("status", data);

            RS_LOG(_logger, debug, "World reached status {}.", data.status);
            _status_receiver->deliverStatus(RSE_WorldStatus(data.status));
            if (isWorldEnd(RSE_WorldStatus(data.status))) {
                // An ended world answers no call. The end status is the answer to every call
                // still waiting.
                {
                    std::lock_guard lock(_pending_mutex);
                    for (auto &[request_id, pending] : _pending_task) {
                        _failPendingTask(pending.promise);
                    }
                    _pending_task.clear();
                }
                _wakeEveryWaiter();
            }

        } else if (_reading.header.type == RSE_WORLD_REMOTE_MESSAGE_TYPE_INFO) {
            RS_WorldRemoteInfo data;
            RS_FastDeserializer deserializer;
            deserializer.setData(payload);
            deserializer("info", data);

            std::unordered_map<std::string, std::string> info;
            for (RIndex i = 0; i < data.names.size() && i < data.values.size(); i++) {
                info[data.names[i]] = data.values[i];
            }
            _status_receiver->deliverInfo(std::move(info));

        } else if (_reading.header.type == RSE_WORLD_REMOTE_MESSAGE_TYPE_MESSAGE) {
            RS_WorldRemoteHandleMessageResult data;
            RS_FastDeserializer deserializer;
            deserializer.setData(payload);
            deserializer("message", data);

            std::lock_guard lock(_message_mutex);
            for (const RS_WorldRemoteHandleMessage &message : data.message) {
                _message.push_back(_getWorldMessage(message));
            }
            while (_message.size() > _message_capacity) _message.pop_front();
            _message_ready_cv.notify_all();

        } else if (_reading.header.type == RSE_WORLD_REMOTE_MESSAGE_TYPE_HANDLE_RESPONSE) {
            RS_WorldRemoteHandleResponse response;
            RS_FastDeserializer deserializer;
            deserializer.setData(payload);
            deserializer("response", response);

            std::lock_guard lock(_pending_mutex);
            auto task = _pending_task.find(_reading.header.request_id);
            if (task != _pending_task.end()) {
                task->second.promise.set_value(_getTaskData(task->second.method, response));
                _pending_task.erase(task);
            } else {
                _pending_response[_reading.header.request_id] = std::move(response);
            }
            _pending_ready_cv.notify_all();

        } else if (_reading.header.type == RSE_WORLD_REMOTE_MESSAGE_TYPE_CONTROL_REQUEST) {
            {
                std::lock_guard lock(_buffer_mutex);
                _recv_packs[_reading.pack_index].state = PackState::READY;
                _recv_packs[_reading.pack_index].ready_order = _next_ready_order++;
            }
            _reading.pack_index = RS_NULL_INDEX;
            _buffer_ready_cv.notify_all();
        }
    } catch (const std::exception &error) {
        _ioCloseConnection(format("Cannot read a frame: {}", error.what()));
    }
}

void RS_WorldRemoteClient::_ioQueueFrame(
    RSE_WorldRemoteMessageType type,
    RBigIndex request_id,
    RS_Bytes payload
) {
    // The outgoing list belongs to the io thread, so a caller on any other thread hands the frame
    // over rather than touching it.
    boost::asio::post(
        _io_context, [this, type, request_id, payload = std::move(payload)]() mutable {
            if (!_is_connected) return;
            if (_frames.size() >= RS_WORLD_REMOTE_MAX_WAITING_FRAME_NUM) {
                _ioCloseConnection(format(
                    "The server has {} frames waiting to go out, so it is disconnected",
                    _frames.size()
                ));
                return;
            }

            IOFrame frame;
            frame.header.type = type;
            frame.header.request_id = request_id;
            frame.header.size = payload.size();
            frame.payload = std::move(payload);
            _frames.push_back(std::move(frame));
            _ioWriteOneFrame();
        }
    );
}

void RS_WorldRemoteClient::_ioCheckConnection() {
    auto timeout_time = RBigIndex(RBigFloat(_heartbeat_timeout_seconds) * 1e9);
    auto interval_time = RBigIndex(RBigFloat(_heartbeat_interval_seconds) * 1e9);
    RBigIndex now_time = _getNowTime();

    if (now_time - _last_alive_time > timeout_time) {
        _ioCloseConnection(
            format("The server has said nothing for {} seconds", _heartbeat_timeout_seconds)
        );
        return;
    }

    if (_frames.size() >= RS_WORLD_REMOTE_MAX_WAITING_FRAME_NUM) {
        _ioCloseConnection(format(
            "The server has {} frames waiting to go out, so it is disconnected", _frames.size()
        ));
        return;
    }

    // A heartbeat goes out only when the connection has been quiet.
    if (now_time - _last_send_time >= interval_time) {
        IOFrame frame;
        frame.header.type = RSE_WORLD_REMOTE_MESSAGE_TYPE_HEARTBEAT;
        frame.header.request_id = 0;
        frame.header.size = 0;
        _frames.push_back(std::move(frame));
        _ioWriteOneFrame();
    }

    _heartbeat_timer.expires_after(
        std::chrono::duration_cast<std::chrono::steady_clock::duration>(
            std::chrono::duration<RFloat>(_heartbeat_interval_seconds)
        )
    );
    _heartbeat_timer.async_wait([this](const boost::system::error_code &error) {
        if (error) return;
        _ioCheckConnection();
    });
}

void RS_WorldRemoteClient::_ioCloseConnection(const std::string &reason) {
    if (!_is_connected) return;
    RS_LOG(_logger, warn, "{}.", reason);

    _status_receiver->fail(reason);
    _is_connected = false;
    boost::system::error_code error;
    _heartbeat_timer.cancel(error);
    _socket.shutdown(boost::asio::ip::tcp::socket::shutdown_both, error);
    _socket.close(error);
    _wakeEveryWaiter();
}

void RS_WorldRemoteClient::_handshakeOpenConnection(
    const std::string &url,
    const std::string &address,
    const std::string &port,
    bool is_tls_enabled
) {
    try {
        boost::asio::ip::tcp::resolver resolver(_io_context);
        boost::asio::connect(_socket, resolver.resolve(address, port));
    } catch (const boost::system::system_error &error) {
        RS_THROW(
            RS_CommunicationException("Cannot reach server [{}]: {}", url, error.code().message())
        );
    }

    // A server that vanished without closing says nothing at all, so the kernel is asked to probe
    // for it and the reader is told by the failing read rather than waiting on it for ever.
    boost::system::error_code keep_alive_error;
    _socket.set_option(boost::asio::socket_base::keep_alive(true), keep_alive_error);
    if (!is_tls_enabled) return;

    _tls_context =
        std::make_unique<boost::asio::ssl::context>(boost::asio::ssl::context::tlsv13_client);

    // The server's own default is a certificate it signed itself, so the certificate is not checked
    // here and the connection is encrypted rather than proven.
    // TODO: check certificate in the future.
    _tls_context->set_verify_mode(boost::asio::ssl::verify_none);
    _tls_stream = std::make_unique<boost::asio::ssl::stream<boost::asio::ip::tcp::socket &>>(
        _socket, *_tls_context
    );

    boost::system::error_code tls_error;
    _tls_stream->handshake(boost::asio::ssl::stream_base::client, tls_error);
    if (tls_error) {
        RS_THROW(RS_CommunicationException(
            "Cannot secure the connection to server [{}]: {}", url, tls_error.message()
        ));
    }
}

void RS_WorldRemoteClient::_handshakeExchangeHello(
    const std::string &url,
    const std::string &username,
    const std::string &password
) {
    RS_WorldRemoteClientHello hello;
    hello.engine_version = RS_ENGINE_VERSION;
    hello.username = username;
    hello.password = password;

    RS_Bytes payload;
    RS_FastSerializer serializer{RS_FastSerializationContainer(payload)};
    serializer("hello", hello);
    if (!_handshakeWriteFrame(RSE_WORLD_REMOTE_MESSAGE_TYPE_HANDSHAKE, payload)) {
        RS_THROW(RS_CommunicationException("Cannot send the handshake to server [{}]", url));
    }

    RS_WorldRemoteMessageHeader header;
    RS_NdMemory<RByte> answer_payload(0, _host_provider);
    if (!_handshakeReadFrame(header, answer_payload)) {
        RS_THROW(RS_CommunicationException("Server [{}] refused the handshake", url));
    }

    RS_WorldRemoteServerHello answer;
    RS_FastDeserializer deserializer;
    deserializer.setData(
        RS_BytesView(answer_payload.toMemoryPtr().as<RByte>(), answer_payload.size())
    );
    deserializer("hello", answer);

    if (!answer.is_admitted) {
        RS_THROW(RS_CommunicationException("Server [{}] refused: {}", url, answer.error));
    }

    RS_Version server_version;
    RS_Version client_version;
    server_version.fromString(answer.engine_version);
    client_version.fromString(RS_ENGINE_VERSION);
    if (server_version.major != client_version.major ||
        server_version.minor != client_version.minor) {
        RS_THROW(RS_CommunicationException(
            "Server [{}] engine version [{}] cannot serve [{}]",
            url,
            answer.engine_version,
            RS_ENGINE_VERSION
        ));
    }

    _session_id = answer.session_id;
    _heartbeat_interval_seconds = answer.heartbeat_interval_seconds;
    _heartbeat_timeout_seconds = answer.heartbeat_timeout_seconds;
    _world_name = answer.world_name;
    _status_receiver->deliverStatus(RSE_WorldStatus(answer.status));
    _codec = std::make_unique<RS_RemoteControlCodec>(
        answer.is_encoding_enabled,
        answer.video_encode_min_pixel_num,
        answer.video_encode_thread_num,
        _host_provider
    );
}

bool RS_WorldRemoteClient::_handshakeReadFrame(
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
    if (header.size > RS_WORLD_REMOTE_MAX_HELLO_SIZE) return false;

    payload.resize(header.size, false);
    if (header.size == 0) return true;

    boost::asio::mutable_buffer buffer(payload.toMemoryPtr().as<RByte>(), header.size);
    if (_tls_stream != nullptr) {
        boost::asio::read(*_tls_stream, buffer, error);
    } else {
        boost::asio::read(_socket, buffer, error);
    }
    return !error;
}

bool RS_WorldRemoteClient::_handshakeWriteFrame(
    RSE_WorldRemoteMessageType type,
    const RS_Bytes &payload
) {
    RS_WorldRemoteMessageHeader header;
    header.type = type;
    header.request_id = 0;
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

RIndex RS_WorldRemoteClient::_findNewestReadyPackIndex(Pack (&packs)[2]) {
    RIndex index = RS_NULL_INDEX;
    for (RIndex i = 0; i < 2; i++) {
        if (packs[i].state != PackState::READY) continue;
        if (index == RS_NULL_INDEX || packs[i].ready_order > packs[index].ready_order) index = i;
    }
    return index;
}

RIndex RS_WorldRemoteClient::_takeNewestReadyPackIndex(Pack (&packs)[2]) {
    RIndex index = _findNewestReadyPackIndex(packs);
    if (index == RS_NULL_INDEX) return RS_NULL_INDEX;

    // Taking the newest is what makes every older one stale, so they are given up here rather than
    // read after it and put the reader back in time.
    for (RIndex i = 0; i < 2; i++) {
        if (i != index && packs[i].state == PackState::READY) packs[i].state = PackState::FREE;
    }
    packs[index].state = PackState::TAKEN;
    return index;
}

RIndex RS_WorldRemoteClient::_takeWritablePackIndex(Pack (&packs)[2]) {
    RIndex index = RS_NULL_INDEX;
    for (RIndex i = 0; i < 2; i++) {
        if (packs[i].state == PackState::FREE) {
            index = i;
            break;
        }
    }
    if (index == RS_NULL_INDEX) {
        for (RIndex i = 0; i < 2; i++) {
            if (packs[i].state != PackState::READY) continue;
            if (index == RS_NULL_INDEX || packs[i].ready_order < packs[index].ready_order) {
                index = i;
            }
        }
    }
    if (index != RS_NULL_INDEX) packs[index].state = PackState::FILLING;
    return index;
}

void RS_WorldRemoteClient::_wakeEveryWaiter() {
    // Each lock is taken before its wake, so a waiter is either already asleep or has not read the
    // connected flag yet, and none of them sleeps through the connection going.
    {
        std::lock_guard lock(_buffer_mutex);
        _buffer_ready_cv.notify_all();
    }
    {
        std::lock_guard lock(_pending_mutex);
        _pending_ready_cv.notify_all();
    }
    std::lock_guard lock(_message_mutex);
    _message_ready_cv.notify_all();
}

void RS_WorldRemoteClient::_failPendingTask(std::promise<RS_WorldTaskData> &promise) {
    try {
        _status_receiver->requireValid();
        RS_THROW(RS_CommunicationException("The connection has dropped"));
    } catch (const RS_BaseException &) {
        promise.set_exception(std::current_exception());
    }
}

RS_WorldTaskData RS_WorldRemoteClient::_getTaskData(
    const std::string &method,
    const RS_WorldRemoteHandleResponse &response
) {
    if (!response.is_ok) {
        return RS_WorldTaskDataFailed{
            RSE_WorldTaskFailReason(response.fail_reason), response.error
        };
    }

    const bool is_add = method == "addResource" || method == "addEssence" ||
                        method == "updateEssence" || method == "addEntity" ||
                        method == "addRecord" || method == "addSignal" || method == "addRecorder" ||
                        method == "addController";
    if (is_add) return RS_WorldTaskDataSuccess{RS_Any(response.created_gid)};
    if (response.result.empty()) return RS_WorldTaskDataSuccess{};

    RS_FastDeserializer deserializer;
    deserializer.setData(response.result.toView());

    if (method == "getWorld") {
        RS_WorldRemoteHandleRSCResult result;
        deserializer("result", result);
        return RS_WorldTaskDataSuccess{
            RS_Any(rsc::RS_RSCArchive::fromBytes<rsc::RSC_World>(result.rsc.toView()))
        };
    }
    if (method == "getWorldCharacterizationNames" ||
        method == "getModifiableCharacterizationNames" ||
        method == "getOwnedCharacterizationNames") {
        RS_WorldCharacterizationNames result;
        deserializer("result", result);
        return RS_WorldTaskDataSuccess{RS_Any(std::move(result))};
    }
    if (method == "findDirectDependencies" || method == "findDirectDependents") {
        RS_WorldRemoteHandleCharacterizationNameListResult result;
        deserializer("result", result);
        return RS_WorldTaskDataSuccess{RS_Any(std::move(result.names))};
    }
    if (method == "isEntityFrozen") {
        RS_WorldRemoteHandleBoolResult result;
        deserializer("result", result);
        return RS_WorldTaskDataSuccess{RS_Any(result.value)};
    }

    const bool is_gid = method.size() > 3 && method.compare(method.size() - 3, 3, "GID") == 0;
    if (is_gid) {
        RS_WorldRemoteHandleIndexResult result;
        deserializer("result", result);
        return RS_WorldTaskDataSuccess{RS_Any(RGid(result.value))};
    }
    const bool is_name = method.size() > 4 && method.compare(method.size() - 4, 4, "Name") == 0;
    if (is_name) {
        RS_WorldRemoteHandleStringResult result;
        deserializer("result", result);
        return RS_WorldTaskDataSuccess{RS_Any(std::move(result.value))};
    }

    RS_WorldRemoteHandleRSCResult result;
    deserializer("result", result);
    RS_BytesView rsc = result.rsc.toView();
    if (method == "findResource") {
        rsc::RSC_ResourceVariant variant;
        rsc::RS_RSCArchive::fromBytesVariant(rsc, variant);
        return RS_WorldTaskDataSuccess{RS_Any(std::move(variant))};
    }
    if (method == "findEssence") {
        rsc::RSC_EssenceVariant variant;
        rsc::RS_RSCArchive::fromBytesVariant(rsc, variant);
        return RS_WorldTaskDataSuccess{RS_Any(std::move(variant))};
    }
    if (method == "findEntity") {
        rsc::RSC_EntityVariant variant;
        rsc::RS_RSCArchive::fromBytesVariant(rsc, variant);
        return RS_WorldTaskDataSuccess{RS_Any(std::move(variant))};
    }
    if (method == "findRecord") {
        rsc::RSC_RecordVariant variant;
        rsc::RS_RSCArchive::fromBytesVariant(rsc, variant);
        return RS_WorldTaskDataSuccess{RS_Any(std::move(variant))};
    }
    if (method == "findSignal") {
        rsc::RSC_SignalVariant variant;
        rsc::RS_RSCArchive::fromBytesVariant(rsc, variant);
        return RS_WorldTaskDataSuccess{RS_Any(std::move(variant))};
    }
    if (method == "findRecorder") {
        rsc::RSC_RecorderVariant variant;
        rsc::RS_RSCArchive::fromBytesVariant(rsc, variant);
        return RS_WorldTaskDataSuccess{RS_Any(std::move(variant))};
    }
    if (method == "findController") {
        rsc::RSC_ControllerVariant variant;
        rsc::RS_RSCArchive::fromBytesVariant(rsc, variant);
        return RS_WorldTaskDataSuccess{RS_Any(std::move(variant))};
    }
    RS_THROW(RS_CommunicationException("The answer of handle method [{}] cannot be read", method));
}

RBigIndex RS_WorldRemoteClient::_getNowTime() {
    return RBigIndex(
        std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch()
        )
            .count()
    );
}

void RS_WorldRemoteClient::_readUrl(
    const std::string &url,
    std::string &address,
    std::string &port,
    bool &is_tls_enabled
) {
    const std::string plain_scheme = "rise_origin://";
    const std::string tls_scheme = "rise_origin_tls://";

    std::string scheme;
    if (url.compare(0, tls_scheme.size(), tls_scheme) == 0) {
        scheme = tls_scheme;
        is_tls_enabled = true;
    } else if (url.compare(0, plain_scheme.size(), plain_scheme) == 0) {
        scheme = plain_scheme;
        is_tls_enabled = false;
    } else {
        RS_THROW(RS_InvalidArgumentException(
            "Url [{}] is not of the form rise_origin://address:port or "
            "rise_origin_tls://address:port",
            url
        ));
    }

    RBigIndex separator = url.rfind(':');
    if (separator < scheme.size()) {
        RS_THROW(RS_InvalidArgumentException(
            "Url [{}] is not of the form rise_origin://address:port or "
            "rise_origin_tls://address:port",
            url
        ));
    }

    address = url.substr(scheme.size(), separator - scheme.size());
    port = url.substr(separator + 1);
    if (address.empty() || port.empty() ||
        port.find_first_not_of("0123456789") != std::string::npos) {
        RS_THROW(RS_InvalidArgumentException(
            "Url [{}] is not of the form rise_origin://address:port or "
            "rise_origin_tls://address:port",
            url
        ));
    }
}

RS_WorldMessage RS_WorldRemoteClient::_getWorldMessage(const RS_WorldRemoteHandleMessage &data) {
    RS_WorldMessage message;
    message.index = data.index;
    message.time = std::chrono::system_clock::time_point(
        std::chrono::duration_cast<std::chrono::system_clock::duration>(
            std::chrono::nanoseconds(data.time)
        )
    );
    message.level = RSE_WorldMessageLevel(data.level);
    message.text = data.text;
    return message;
}

}  // namespace rise
