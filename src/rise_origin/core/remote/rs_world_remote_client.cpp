// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rs_world_remote_client.h"

#include <array>
#include <boost/asio/connect.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/read.hpp>
#include <boost/asio/write.hpp>
#include <chrono>

#include "rise_origin/utils/serialization/rs_fast_serialization.h"
#include "rise_origin/utils/string/rs_format.h"
#include "rise_origin/utils/version/rs_version.h"
#include "rs_world_remote_data.h"

namespace rise {

RS_WorldRemoteClient::RS_WorldRemoteClient(RS_MemoryProvider *host_provider)
    : _host_provider(host_provider), _socket(_io_context) {}

void RS_WorldRemoteClient::init() {
    if (logging::get("root")) {
        _logger = logging::get("root")->clone("world remote client");
    }
    _recv_pack = RS_NdMemory<RByte>(0, _host_provider);
    _write_queue = std::make_unique<RS_ThreadQueue>();
}

void RS_WorldRemoteClient::connect(
    const std::string &url,
    const std::string &username,
    const std::string &password,
    RFloat server_timeout_seconds
) {
    if (_is_connected) {
        RS_THROW(
            RS_CommunicationException("Client is already connected, session [{}]", _session_id)
        );
    }

    std::string host;
    std::string port;
    bool is_tls_enabled = false;
    _readUrl(url, host, port, is_tls_enabled);
    _server_timeout_seconds = server_timeout_seconds;

    try {
        boost::asio::ip::tcp::resolver resolver(_io_context);
        boost::asio::connect(_socket, resolver.resolve(host, port));
    } catch (const boost::system::system_error &error) {
        RS_THROW(
            RS_CommunicationException("Cannot reach server [{}]: {}", url, error.code().message())
        );
    }

    // A server that vanished without closing says nothing at all, so the kernel is asked to probe
    // for it and the reader is told by the failing read rather than waiting on it for ever.
    boost::system::error_code keep_alive_error;
    _socket.set_option(boost::asio::socket_base::keep_alive(true), keep_alive_error);

    // The socket is open from here on, so every way out of the handshake closes it again rather
    // than leaving a connection nobody holds.
    try {
        // Start TLS when enabled.
        if (is_tls_enabled) {
            _tls_context = std::make_unique<boost::asio::ssl::context>(
                boost::asio::ssl::context::tlsv13_client
            );
            // The server's own default is a certificate it signed itself, so the certificate is
            // not checked here and the connection is encrypted rather than proven.
            // TODO: check certificate in the future.
            _tls_context->set_verify_mode(boost::asio::ssl::verify_none);
            _tls_stream =
                std::make_unique<boost::asio::ssl::stream<boost::asio::ip::tcp::socket &>>(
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

        RS_WorldRemoteClientHello hello;
        hello.engine_version = RS_ENGINE_VERSION;
        hello.username = username;
        hello.password = password;

        RS_Bytes payload;
        RS_FastSerializer serializer{RS_FastSerializationContainer(payload)};
        serializer("hello", hello);
        if (!_writeMessage(RSE_WORLD_REMOTE_MESSAGE_TYPE_HANDSHAKE, 0, payload)) {
            RS_THROW(RS_CommunicationException("Cannot send the handshake to server [{}]", url));
        }

        RS_WorldRemoteMessageHeader header;
        RS_NdMemory<RByte> answer_payload(0, _host_provider);
        if (!_readMessage(header, answer_payload)) {
            RS_THROW(RS_CommunicationException("Server [{}] refused the handshake", url));
        }

        RS_WorldRemoteServerHello answer;
        RS_FastDeserializer deserializer;
        deserializer.setData(
            RS_BytesView(answer_payload.toMemoryPtr().as<RByte>(), answer_payload.size())
        );
        deserializer("hello", answer);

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
        {
            std::lock_guard lock(_status_mutex);
            _world_status = RSE_WorldStatus(answer.status);
        }
        {
            std::lock_guard lock(_message_mutex);
            _message_capacity = answer.message_buffer_size;
            for (const RS_WorldRemoteHandleMessage &message : answer.message) {
                _message.push_back(_getWorldMessage(message));
            }
        }
        _codec = std::make_unique<RS_RemoteControlCodec>(
            answer.is_encoding_enabled,
            answer.video_encode_min_pixel_num,
            answer.video_encode_thread_num,
            _host_provider
        );
    } catch (const RS_BaseException &) {
        _tls_stream.reset();
        _tls_context.reset();
        _closeSocket();
        throw;
    } catch (const std::exception &error) {
        _tls_stream.reset();
        _tls_context.reset();
        _closeSocket();
        RS_THROW(
            RS_CommunicationException("Handshake with server [{}] failed: {}", url, error.what())
        );
    }

    // The connection counts as made once the server has answered for it, so a handshake that failed
    // never leaves a client that believes it is connected.
    _is_connected = true;

    RS_LOG(_logger, debug, "Connected to server as '{}', session {}.", username, _session_id);
    _read_thread = std::thread(&RS_WorldRemoteClient::_readThreadFunc, this);
}

void RS_WorldRemoteClient::disconnect() {
    _is_connected = false;
    _closeSocket();

    _recv_ready.notify_all();
    _pending_ready.notify_all();
    _status_ready.notify_all();
    _message_ready.notify_all();
}

void RS_WorldRemoteClient::free() {
    if (_read_thread.joinable()) _read_thread.join();

    // The socket is closed by now, so a frame still waiting would only fail; it is dropped and the
    // writer is left to finish the one it holds, which fails at once for the same reason.
    if (_write_queue) {
        _write_queue->clear();
        _write_queue.reset();
    }

    _codec.reset();
    _tls_stream.reset();
    _tls_context.reset();
    _recv_pack = RS_NdMemory<RByte>();
    _has_recv_pack = false;
    _message.clear();
    _pending_response.clear();
    _pending_task.clear();
}

bool RS_WorldRemoteClient::isConnected() const { return _is_connected; }

RBigIndex RS_WorldRemoteClient::getSessionId() const { return _session_id; }

std::string RS_WorldRemoteClient::getError() const {
    std::lock_guard lock(_error_mutex);
    return _error;
}

RSE_WorldStatus RS_WorldRemoteClient::getWorldStatus() const {
    std::lock_guard lock(_status_mutex);
    return _world_status;
}

RSE_WorldStatus RS_WorldRemoteClient::waitForWorldStatusChange(RSE_WorldStatus last_status) {
    std::unique_lock lock(_status_mutex);
    _status_ready.wait(lock, [this, last_status] {
        return _world_status != last_status || !_is_connected;
    });
    return _world_status;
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
    _message_ready.wait(lock, [this, since, level, &found] {
        for (const RS_WorldMessage &message : _message) {
            if (message.index < since) continue;
            if (message.level < level) continue;
            found = message;
            return true;
        }
        return !_is_connected;
    });
    return found;
}

bool RS_WorldRemoteClient::exchange(RBigFloat &time, std::vector<RS_WorldController> &controllers) {
    // The callback ran between calls, so what the controllers hold now is this client's control.
    // A client that holds none still answers, since the world waits for every client it stepped.
    RS_NdMemory<RByte> pack(0, _host_provider);
    try {
        _codec->encodeClient(controllers, pack);
    } catch (const std::exception &error) {
        _setError(format("Cannot pack the control: {}", error.what()));
        return false;
    }
    _queueWriteMessage(
        RSE_WORLD_REMOTE_MESSAGE_TYPE_CONTROL_RESPONSE,
        0,
        RS_Bytes(pack.toMemoryPtr().as<RByte>(), pack.size())
    );

    // The server will send a step every time, whether or not this client holds a controller, so
    // silence past the timeout means it stopped serving.
    std::unique_lock lock(_recv_mutex);
    _recv_ready.wait_for(lock, std::chrono::duration<RFloat>(_server_timeout_seconds), [this] {
        return _has_recv_pack || !_is_connected;
    });
    if (!_has_recv_pack) {
        // Set error only if the connection is still alive, otherwise its client side disconnecting.
        if (_is_connected) _setError("The server did not send a step in time");
        return false;
    }
    // The read thread rebinds _recv_pack under the lock, make a stable reference first.
    _has_recv_pack = false;
    RS_NdMemory<RByte> step_pack = _recv_pack;
    lock.unlock();

    try {
        _codec->decodeClient(step_pack, time, controllers);
    } catch (const std::exception &error) {
        _setError(format("Cannot read the step: {}", error.what()));
        return false;
    }
    return true;
}

void RS_WorldRemoteClient::callHandle(
    const RS_WorldRemoteHandleRequest &request,
    RS_WorldRemoteHandleResponse &response
) {
    RS_Bytes payload;
    RS_FastSerializer serializer{RS_FastSerializationContainer(payload)};
    serializer("request", const_cast<RS_WorldRemoteHandleRequest &>(request));

    RBigIndex request_id = _next_request_id++;
    _queueWriteMessage(
        RSE_WORLD_REMOTE_MESSAGE_TYPE_HANDLE_REQUEST, request_id, std::move(payload)
    );

    // A call made inside this client's own transaction is answered when it closes it, so that
    // one is not timed.
    std::unique_lock lock(_pending_mutex);
    if (request.method == "beginModificationTransaction") _is_transaction_open = true;
    if (_is_transaction_open) {
        _pending_ready.wait(lock, [this, request_id] {
            return _pending_response.count(request_id) > 0 || !_is_connected;
        });
    } else {
        _pending_ready.wait_for(
            lock, std::chrono::duration<RFloat>(_server_timeout_seconds), [this, request_id] {
                return _pending_response.count(request_id) > 0 || !_is_connected;
            }
        );
    }

    auto answer = _pending_response.find(request_id);
    if (answer == _pending_response.end()) {
        response.is_ok = false;
        response.error = _is_connected ? "The server did not answer in time"
                                       : "The connection dropped before the answer arrived";
        _setError(response.error);
        return;
    }
    response = answer->second;
    _pending_response.erase(answer);
    if (request.method == "endModificationTransaction") _is_transaction_open = false;
}

RS_WorldTask RS_WorldRemoteClient::callHandleTask(const RS_WorldRemoteHandleRequest &request) {
    RS_Bytes payload;
    RS_FastSerializer serializer{RS_FastSerializationContainer(payload)};
    serializer("request", const_cast<RS_WorldRemoteHandleRequest &>(request));

    std::promise<RS_WorldTaskData> promise;
    std::shared_future<RS_WorldTaskData> future = promise.get_future().share();

    // The command is registered before it is sent, so its answer cannot arrive first and find
    // nobody waiting for it.
    RBigIndex request_id = _next_request_id++;
    {
        std::lock_guard lock(_pending_mutex);
        _pending_task.emplace(request_id, std::move(promise));
    }
    _queueWriteMessage(
        RSE_WORLD_REMOTE_MESSAGE_TYPE_HANDLE_REQUEST, request_id, std::move(payload)
    );
    return RS_WorldTask(future);
}

void RS_WorldRemoteClient::_readThreadFunc() {
    while (_is_connected) {
        RS_WorldRemoteMessageHeader header;
        RS_NdMemory<RByte> payload(0, _host_provider);
        if (!_readMessage(header, payload)) break;

        if (header.type == RSE_WORLD_REMOTE_MESSAGE_TYPE_STATUS) {
            RS_WorldRemoteStatus status;
            RS_FastDeserializer deserializer;
            deserializer.setData(RS_BytesView(payload.toMemoryPtr().as<RByte>(), payload.size()));
            deserializer("status", status);

            std::lock_guard lock(_status_mutex);
            _world_status = RSE_WorldStatus(status.status);
            RS_LOG(_logger, debug, "World reached status {}.", status.status);
            _status_ready.notify_all();
        } else if (header.type == RSE_WORLD_REMOTE_MESSAGE_TYPE_MESSAGE) {
            RS_WorldRemoteHandleMessageResult data;
            RS_FastDeserializer deserializer;
            deserializer.setData(RS_BytesView(payload.toMemoryPtr().as<RByte>(), payload.size()));
            deserializer("message", data);

            std::lock_guard lock(_message_mutex);
            for (const RS_WorldRemoteHandleMessage &message : data.message) {
                _message.push_back(_getWorldMessage(message));
            }
            while (_message_capacity != 0 && _message.size() > _message_capacity) {
                _message.pop_front();
            }
            _message_ready.notify_all();
        } else if (header.type == RSE_WORLD_REMOTE_MESSAGE_TYPE_HANDLE_RESPONSE) {
            RS_WorldRemoteHandleResponse response;
            RS_FastDeserializer deserializer;
            deserializer.setData(RS_BytesView(payload.toMemoryPtr().as<RByte>(), payload.size()));
            deserializer("response", response);

            std::lock_guard lock(_pending_mutex);
            auto task = _pending_task.find(header.request_id);
            if (task != _pending_task.end()) {
                RS_WorldTaskData data;
                if (!response.is_ok) {
                    data = RS_WorldTaskDataFailed{response.error};
                } else if (response.created_gid != RS_NULL_INDEX) {
                    data = RS_WorldTaskDataCreated{response.created_gid, response.created_name};
                } else {
                    data = RS_WorldTaskDataSuccess{};
                }
                task->second.set_value(std::move(data));
                _pending_task.erase(task);
            } else {
                _pending_response[header.request_id] = std::move(response);
            }
            _pending_ready.notify_all();
        } else if (header.type == RSE_WORLD_REMOTE_MESSAGE_TYPE_CONTROL_REQUEST) {
            std::lock_guard lock(_recv_mutex);
            _recv_pack = payload;
            _has_recv_pack = true;
            _recv_ready.notify_one();
        }
    }
    RS_LOG(_logger, info, "Disconnected.");
    _is_connected = false;
    _recv_ready.notify_all();
    _status_ready.notify_all();
    _message_ready.notify_all();

    // A command still waiting when the connection drops finishes as a failure, so nothing blocks
    // on a task that can never arrive.
    std::lock_guard lock(_pending_mutex);
    for (auto &[request_id, promise] : _pending_task) {
        promise.set_value(
            RS_WorldTaskDataFailed{"The connection dropped before the answer arrived"}
        );
    }
    _pending_task.clear();
    _pending_ready.notify_all();
}

void RS_WorldRemoteClient::_closeSocket() {
    boost::system::error_code error;
    _socket.shutdown(boost::asio::ip::tcp::socket::shutdown_both, error);
    _socket.close(error);
}

void RS_WorldRemoteClient::_setError(const std::string &error) {
    RS_LOG(_logger, warn, "{}.", error);
    std::lock_guard lock(_error_mutex);
    _error = error;
}

bool RS_WorldRemoteClient::_readMessage(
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

bool RS_WorldRemoteClient::_writeMessage(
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

void RS_WorldRemoteClient::_queueWriteMessage(
    RSE_WorldRemoteMessageType type,
    RBigIndex request_id,
    RS_Bytes payload
) {
    if (!_write_queue) return;
    _write_queue->detachTask([this, type, request_id, payload = std::move(payload)] {
        if (_writeMessage(type, request_id, payload)) return;

        // The server cannot be written to, so it cannot answer either, and everything waiting on it
        // is told now rather than left there.
        _setError("The connection ended while sending");
        _is_connected = false;
        _recv_ready.notify_all();
        _pending_ready.notify_all();
        _status_ready.notify_all();
        _message_ready.notify_all();
    });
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
