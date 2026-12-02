// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rs_world_remote_server.h"

#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/x509.h>

#include <boost/asio/connect.hpp>
#include <boost/asio/executor_work_guard.hpp>
#include <boost/asio/ip/address.hpp>
#include <boost/asio/post.hpp>
#include <boost/asio/read.hpp>
#include <boost/asio/write.hpp>
#include <chrono>
#include <utility>

#include "rise_origin/core/worker/rs_world_worker.h"
#include "rise_origin/rsc/rs_rsc_archive.h"
#include "rise_origin/utils/serialization/rs_fast_serialization.h"
#include "rise_origin/utils/string/rs_format.h"
#include "rise_origin/utils/version/rs_version.h"

namespace rise {

/// Time the check thread sleeps between two sweeps.
inline constexpr RBigIndex RS_WORLD_REMOTE_CHECK_INTERVAL_MS = 100;

void RS_WorldRemoteServer::init(
    const rsc::RSC_SimulationRemote &config,
    RS_MemoryProvider *host_provider
) {
    _config = config;
    _host_provider = host_provider;
    if (logging::get("root")) {
        _logger = logging::get("root")->clone("world remote server");
    }

    if (_config.security.is_tls_enabled) {
        _io_tls_context =
            std::make_unique<boost::asio::ssl::context>(boost::asio::ssl::context::tlsv13_server);
        if (_config.security.is_self_signed) {
            _ioMakeSelfSignedCertificate();
        } else {
            boost::system::error_code error;
            _io_tls_context->use_certificate_chain_file(_config.security.cert_path, error);
            if (error) {
                RS_THROW(RS_InvalidArgumentException(
                    "Cannot read the certificate [{}]: {}",
                    _config.security.cert_path,
                    error.message()
                ));
            }
            _io_tls_context->use_private_key_file(
                _config.security.key_path, boost::asio::ssl::context::pem, error
            );
            if (error) {
                RS_THROW(RS_InvalidArgumentException(
                    "Cannot read the key [{}]: {}", _config.security.key_path, error.message()
                ));
            }
        }
    }

    // One io loop today. Every loop is one thread and the connections that thread alone serves, so
    // more of them is more of this vector and nothing else.
    _io_loops.push_back(std::make_unique<IOLoop>());

    _control_pool = std::make_unique<RS_ThreadPool>();
    _handle_execution_queue = std::make_unique<RS_ThreadQueue>();
    _handle_world_task_queue = std::make_unique<RS_ThreadQueue>();
    _session_admit_queue = std::make_unique<RS_ThreadQueue>();
    _session_cleanup_queue = std::make_unique<RS_ThreadQueue>();
}

void RS_WorldRemoteServer::start(RS_WorldModuleWeakReference<RS_WorldSupervisor> supervisor) {
    _supervisor = std::move(supervisor);

    boost::system::error_code error;
    boost::asio::ip::address address = boost::asio::ip::make_address(_config.bind_address, error);
    if (error) {
        RS_THROW(RS_InvalidArgumentException(
            "Cannot serve on address [{}]: {}", _config.bind_address, error.message()
        ));
    }

    // The acceptor lives on the first io loop, and hands each new socket to the loop that will own
    // it for the rest of its life.
    _io_acceptor = std::make_unique<boost::asio::ip::tcp::acceptor>(_io_loops[0]->context);
    boost::asio::ip::tcp::endpoint endpoint(address, uint16_t(_config.port));
    _io_acceptor->open(endpoint.protocol(), error);
    if (!error)
        _io_acceptor->set_option(boost::asio::ip::tcp::acceptor::reuse_address(true), error);
    if (!error) _io_acceptor->bind(endpoint, error);
    if (!error) _io_acceptor->listen(boost::asio::socket_base::max_listen_connections, error);
    if (error) {
        RS_THROW(RS_InvalidArgumentException(
            "Cannot serve on {}:{}: {}", _config.bind_address, RIndex(_config.port), error.message()
        ));
    }

    _server_id = RS_MODULE_SYNC(_supervisor, registerRemoteServer, self());
    _is_running = true;
    _ioAcceptOneClient();
    for (RIndex i = 0; i < RIndex(_io_loops.size()); i++) {
        _io_loops[i]->thread = std::thread(&RS_WorldRemoteServer::_ioLoopThreadFunc, this, i);
    }
    _session_check_thread = std::thread(&RS_WorldRemoteServer::_sessionCheckThreadFunc, this);
    RS_LOG(_logger, info, "Serving on {}:{}.", _config.bind_address, RIndex(_config.port));
}

void RS_WorldRemoteServer::stop() {
    _is_running = false;

    // Every socket is closed by the thread that owns it, and that thread ends its loop right after.
    for (RIndex i = 0; i < RIndex(_io_loops.size()); i++) {
        IOLoop &loop = *_io_loops[i];
        boost::asio::post(loop.context, [this, &loop, i] {
            if (i == 0 && _io_acceptor) {
                boost::system::error_code error;
                _io_acceptor->close(error);
            }
            // Dropping one takes it out of the list, so the walk steps past it first.
            for (auto it = loop.connections.begin(); it != loop.connections.end();) {
                std::shared_ptr<IOConnection> connection = *it;
                ++it;
                _ioDropConnection(connection);
            }
            loop.connections.clear();
            loop.context.stop();
        });
    }

    {
        std::lock_guard lock(_session_mutex);
        for (SessionEntry &entry : _sessions) entry.session->stop();
    }
    _supervisor.reset();
}

void RS_WorldRemoteServer::free() {
    for (std::unique_ptr<IOLoop> &loop : _io_loops) {
        if (loop->thread.joinable()) loop->thread.join();
    }
    if (_session_check_thread.joinable()) _session_check_thread.join();

    // The queues are stopped before the sessions they hand work to, so nothing is still writing
    // into a session while it is freed. The control pool goes first, since a session waits for its
    // control tasks.
    _session_admit_queue.reset();
    _control_pool.reset();
    _handle_execution_queue.reset();
    _handle_world_task_queue.reset();
    _session_cleanup_queue.reset();

    // What the cleanup queue did not already take is freed on this thread, which costs no switch.
    std::vector<SessionEntry> sessions;
    {
        std::lock_guard lock(_session_mutex);
        sessions.swap(_sessions);
    }
    for (SessionEntry &entry : sessions) {
        entry.session->stop();
        _sessionFree(entry.session);
    }

    _io_acceptor.reset();
    _io_loops.clear();
    _io_tls_context.reset();
}

RSize RS_WorldRemoteServer::getClientNum() const {
    std::lock_guard lock(_session_mutex);
    return RSize(_sessions.size());
}

RIndex RS_WorldRemoteServer::getServerId() const { return _server_id; }

void RS_WorldRemoteServer::submitControlTask(std::function<void()> task) {
    if (_control_pool) _control_pool->detachTask(std::move(task));
}

void RS_WorldRemoteServer::submitHandleRequest(
    RBigIndex session_id,
    RBigIndex request_id,
    const RS_WorldRemoteHandleParsedRequest &request
) {
    if (!_handle_execution_queue) return;
    _handle_execution_queue->detachTask([this, session_id, request_id, request] {
        std::shared_ptr<RS_WorldRemoteServerSession> session = _sessionFind(session_id);
        if (!session) return;
        RS_LOG(_logger, debug, "Serving handle call {} [{}].", request_id, request.method);
        _handleRunRequest(session, request_id, request);
    });
}

void RS_WorldRemoteServer::submitHandleTransaction(
    RBigIndex session_id,
    RBigIndex request_id,
    std::deque<std::pair<RBigIndex, RS_WorldRemoteHandleParsedRequest>> transaction_requests
) {
    if (!_handle_execution_queue) return;
    _handle_execution_queue->detachTask(
        [this, session_id, request_id, transaction_requests = std::move(transaction_requests)] {
            std::shared_ptr<RS_WorldRemoteServerSession> session = _sessionFind(session_id);
            if (!session) return;
            _handleRunTransaction(session, request_id, transaction_requests);
        }
    );
}

void RS_WorldRemoteServer::answerHandleRequest(
    RBigIndex session_id,
    RBigIndex request_id,
    const std::string &error
) {
    RS_WorldRemoteHandleResponse response;
    response.is_ok = error.empty();
    response.error = error;
    response.fail_reason = RIndex(RSE_WORLD_TASK_FAIL_EXECUTION);
    _handleQueueResponse(session_id, request_id, response);
}

void RS_WorldRemoteServer::answerHandleRequestAbsent(
    RBigIndex session_id,
    RBigIndex request_id,
    const RS_WorldRemoteHandleParsedRequest &request
) {
    RS_WorldRemoteHandleResponse response;
    response.is_ok = false;
    response.error = format("Name [{}] is not there", getHandleRequestRSCName(request));
    response.fail_reason = RIndex(RSE_WORLD_TASK_FAIL_NOT_FOUND);
    _handleQueueResponse(session_id, request_id, response);
}

void RS_WorldRemoteServer::notifySendPackReady(RBigIndex session_id) {
    _ioPostToSession(session_id, [this](const std::shared_ptr<IOConnection> &connection) {
        _ioWriteOneFrame(connection);
    });
}

bool RS_WorldRemoteServer::isHandleRequestWorldChangingCommand(const std::string &method) {
    return method == "removeWithDependents" || method == "setSimulation" ||
           method == "addResource" || method == "removeResource" || method == "addEssence" ||
           method == "updateEssence" || method == "removeEssence" || method == "addEntity" ||
           method == "removeEntity" || method == "freezeEntity" || method == "unfreezeEntity" ||
           method == "addRecord" || method == "removeRecord" || method == "addSignal" ||
           method == "removeSignal" || method == "addRecorder" || method == "removeRecorder" ||
           method == "addController" || method == "removeController";
}

std::string RS_WorldRemoteServer::getHandleRequestRSCName(
    const RS_WorldRemoteHandleParsedRequest &request
) {
    const std::string &method = request.method;
    if (!request.argument) return {};

    if (method == "addResource")
        return _getRSCName(request.argument->as<rsc::RSC_ResourceVariant>());
    if (method == "addEssence") return _getRSCName(request.argument->as<rsc::RSC_EssenceVariant>());
    if (method == "addEntity") return _getRSCName(request.argument->as<rsc::RSC_EntityVariant>());
    if (method == "addRecord") return _getRSCName(request.argument->as<rsc::RSC_RecordVariant>());
    if (method == "addSignal") return _getRSCName(request.argument->as<rsc::RSC_SignalVariant>());
    if (method == "addRecorder")
        return _getRSCName(request.argument->as<rsc::RSC_RecorderVariant>());
    if (method == "addController")
        return _getRSCName(request.argument->as<rsc::RSC_ControllerVariant>());
    if (method == "updateEssence")
        return request.argument->as<std::pair<std::string, rsc::RSC_EssenceVariant>>().first;

    if (request.argument->is<RS_WorldCharacterizationName>())
        return request.argument->as<RS_WorldCharacterizationName>().name;

    // What is left either names a characterization or names none, and getInfo names a piece of
    // information rather than a characterization.
    if (method == "getInfo" || !request.argument->is<std::string>()) return {};
    return request.argument->as<std::string>();
}

void RS_WorldRemoteServer::reportControllers(
    RBigFloat time,
    std::vector<RS_WorldController> controllers,
    RS_WorldModuleWeakReference<RS_WorldWorker> worker
) {
    std::vector<std::shared_ptr<RS_WorldRemoteServerSession>> sessions;
    // Note: the snapshot holds every session alive for the whole step. One of them going while the
    // step runs costs nothing, since every call below on the session class refuses a session that
    // is no longer connected.
    {
        std::lock_guard lock(_session_mutex);
        for (SessionEntry &entry : _sessions) {
            if (entry.session->isConnected()) sessions.push_back(entry.session);
        }
    }
    if (sessions.empty()) return;

    // Note: A client is sent the controllers its account holds and no others, an administrator
    // included, so two clients never read or write the same controller and their control never
    // crosses.
    //
    // Note: the controllers a user owns are read once per client. A transaction that finishes
    // while this loop reads only changes the step in which its controller is first sent.
    std::vector<std::vector<RS_WorldController>> owned_controllers(sessions.size());
    for (RSize i = 0; i < sessions.size(); i++) {
        RS_WorldCharacterizationNames owned_names = sessions[i]->getOwnedCharacterizationNames();
        std::unordered_set<std::string> owned_controller_names(
            owned_names.controllers.begin(), owned_names.controllers.end()
        );
        for (const RS_WorldController &controller : controllers) {
            if (owned_controller_names.count(controller.name) > 0) {
                owned_controllers[i].push_back(controller);
            }
        }
    }

    // Note: Every client packs its own step at once, and the step waits for all of them after, so
    // it costs the slowest pack rather than the sum of them.
    std::vector<std::future<RSE_RemoteServerSessionSendControlState>> send_states;
    send_states.reserve(sessions.size());
    for (RSize i = 0; i < sessions.size(); i++) {
        send_states.push_back(
            sessions[i]->sendControl(time, owned_controllers[i], !_config.is_synchronous)
        );
    }

    // Note: Every answer is waited for, whatever the one before it said, since a task still
    // running holds the controllers this call was given and they live only until it returns.
    std::vector<bool> is_sent(sessions.size(), false);
    for (RSize i = 0; i < sessions.size(); i++) {
        RSE_RemoteServerSessionSendControlState state =
            RSE_REMOTE_SERVER_SESSION_SEND_CONTROL_FAILED;
        try {
            state = send_states[i].get();
        } catch (const std::exception &error) {
            RS_LOG(
                _logger,
                warn,
                "Client {} could not pack this step: {}.",
                sessions[i]->getId(),
                error.what()
            );
        }
        if (state == RSE_REMOTE_SERVER_SESSION_SEND_CONTROL_SUCCESS) is_sent[i] = true;
        if (state == RSE_REMOTE_SERVER_SESSION_SEND_CONTROL_FAILED) {
            _sessionStop(sessions[i]->getId());
        }
    }

    if (_config.is_synchronous) {
        // One deadline for the whole step, so waiting on each client in turn costs no more than
        // waiting on the slowest.
        auto deadline = std::chrono::steady_clock::now() +
                        std::chrono::duration<RFloat>(_config.control_timeout_seconds);
        for (RSize i = 0; i < sessions.size(); i++) {
            if (!is_sent[i]) continue;
            std::chrono::duration<RFloat> remaining = deadline - std::chrono::steady_clock::now();
            if (sessions[i]->waitControl(RS_MAX(remaining.count(), RFloat(0)))) continue;

            // A client that left during the step is already stopped, skip it.
            if (!sessions[i]->isConnected()) continue;

            // Stopping a client only closes its connection, and leaves freeing to cleanup queue.
            RS_LOG(_logger, warn, "Client {} did not answer in time.", sessions[i]->getId());
            _sessionStop(sessions[i]->getId());
        }
    }

    std::vector<std::future<bool>> read_states;
    read_states.reserve(sessions.size());
    for (RSize i = 0; i < sessions.size(); i++) {
        read_states.push_back(sessions[i]->recvControl(owned_controllers[i]));
    }
    for (std::future<bool> &state : read_states) {
        try {
            state.get();
        } catch (const std::exception &error) {
            RS_LOG(_logger, warn, "A client could not read its control: {}.", error.what());
        }
    }

    std::vector<RS_WorldControllerSignals> signals;
    signals.reserve(controllers.size());
    for (RS_WorldController &controller : controllers) {
        RS_WorldControllerSignals controller_signals;
        controller_signals.name = controller.name;
        controller_signals.signals = std::move(controller.signals);
        signals.push_back(std::move(controller_signals));
    }
    try {
        RS_MODULE_SYNC(worker, deliverControllerSignals, time, signals);
    } catch (const RS_CommunicationException &) {
    }
}

void RS_WorldRemoteServer::deliverMessages(const std::vector<RS_WorldMessage> &messages) {
    if (messages.empty()) return;

    for (const RS_WorldMessage &message : messages) _message_log.postMessage(message);

    std::vector<SessionEntry> sessions;
    {
        std::lock_guard lock(_session_mutex);
        sessions = _sessions;
    }
    for (SessionEntry &entry : sessions) {
        if (!entry.session->isConnected()) continue;
        entry.session->deliverMessages(messages);
        _ioPostToSession(
            entry.session->getId(), [this](const std::shared_ptr<IOConnection> &connection) {
                _ioQueueMessages(connection);
            }
        );
    }
}

void RS_WorldRemoteServer::deliverWorldStatus(
    RSE_WorldStatus status,
    const std::string &status_info
) {
    RS_LOG(_logger, info, "World reached status {}.", enumToString(status));

    RS_WorldRemoteStatus data;
    data.status = RIndex(status);
    RS_Bytes payload;
    RS_FastSerializer serializer{RS_FastSerializationContainer(payload)};
    serializer("status", data);

    std::vector<SessionEntry> sessions;
    {
        std::lock_guard lock(_session_mutex);
        sessions = _sessions;
    }
    for (SessionEntry &entry : sessions) {
        if (!entry.session->isConnected()) continue;
        entry.session->deliverWorldStatus(status, status_info);
        _ioPostToSession(
            entry.session->getId(),
            [this, payload](const std::shared_ptr<IOConnection> &connection) {
                _ioQueueFrame(connection, RSE_WORLD_REMOTE_MESSAGE_TYPE_STATUS, 0, payload);
            }
        );
    }
}

void RS_WorldRemoteServer::deliverWorldInfo(
    const std::unordered_map<std::string, std::string> &info
) {
    RS_Bytes payload = _getInfoBytes(info);

    std::vector<SessionEntry> sessions;
    {
        std::lock_guard lock(_session_mutex);
        sessions = _sessions;
    }
    for (SessionEntry &entry : sessions) {
        if (!entry.session->isConnected()) continue;
        entry.session->deliverWorldInfo(info);
        _ioPostToSession(
            entry.session->getId(),
            [this, payload](const std::shared_ptr<IOConnection> &connection) {
                _ioQueueFrame(connection, RSE_WORLD_REMOTE_MESSAGE_TYPE_INFO, 0, payload);
            }
        );
    }
}

void RS_WorldRemoteServer::deliverTransactionResult(
    const std::string &user_name,
    const RS_WorldTransactionResult &result
) {
    std::shared_ptr<RS_WorldRemoteServerSession> session;
    {
        std::lock_guard lock(_session_mutex);
        for (SessionEntry &entry : _sessions) {
            if (entry.session->isConnected() && entry.session->getUserName() == user_name) {
                session = entry.session;
                break;
            }
        }
    }
    if (session) session->deliverTransactionResult(result);
}

void RS_WorldRemoteServer::_ioLoopThreadFunc(RIndex io_index) {
    IOLoop &loop = *_io_loops[io_index];

    // The guard is one piece of work that never finishes, so the loop sleeps in the poll rather
    // than returning whenever it happens to have nothing to do. Stopping the context is what ends
    // it, and that is what stop() posts.
    auto work = boost::asio::make_work_guard(loop.context);
    loop.context.run();
}

void RS_WorldRemoteServer::_ioAcceptOneClient() {
    if (!_is_running || !_io_acceptor) return;

    // The connection is built on the loop that will own it, so every later read and write of it
    // runs on that one thread.
    RIndex io_index = RIndex(_session_next_id % RBigIndex(_io_loops.size()));
    auto connection = std::make_shared<IOConnection>();
    connection->io_index = io_index;
    connection->socket =
        std::make_unique<boost::asio::ip::tcp::socket>(_io_loops[io_index]->context);
    connection->reading.payload = RS_Bytes(0, _host_provider);

    _io_acceptor->async_accept(
        *connection->socket, [this, io_index, connection](const boost::system::error_code &error) {
            if (!_is_running) return;
            _ioAcceptOneClient();
            if (error) return;

            // A client that vanished without closing says nothing at all, so the kernel is asked to
            // probe for it and the reader is told by the failing read rather than waiting for ever.
            boost::system::error_code keep_alive_error;
            connection->socket->set_option(
                boost::asio::socket_base::keep_alive(true), keep_alive_error
            );
            connection->last_alive_time = _getNowTime();
            connection->last_send_time = connection->last_alive_time;

            boost::asio::post(_io_loops[io_index]->context, [this, connection] {
                _ioStartConnection(connection);
            });
        }
    );
}

void RS_WorldRemoteServer::_ioStartConnection(const std::shared_ptr<IOConnection> &connection) {
    _io_loops[connection->io_index]->connections.push_back(connection);
    if (_io_tls_context == nullptr) {
        _ioReadOneFrame(connection);
        return;
    }
    _ioStartTls(connection);
}

void RS_WorldRemoteServer::_ioStartTls(const std::shared_ptr<IOConnection> &connection) {
    connection->tls_stream =
        std::make_unique<boost::asio::ssl::stream<boost::asio::ip::tcp::socket &>>(
            *connection->socket, *_io_tls_context
        );
    connection->tls_stream->async_handshake(
        boost::asio::ssl::stream_base::server,
        [this, connection](const boost::system::error_code &error) {
            if (error) {
                RS_LOG(_logger, warn, "Cannot secure a connection: {}.", error.message());
                _ioDropConnection(connection);
                return;
            }
            _ioReadOneFrame(connection);
        }
    );
}

void RS_WorldRemoteServer::_ioCheckConnections(RIndex io_index) {
    auto timeout_time = RBigIndex(RBigFloat(_config.heartbeat_timeout_seconds) * 1e9);
    auto interval_time = RBigIndex(RBigFloat(_config.heartbeat_interval_seconds) * 1e9);
    RBigIndex now_time = _getNowTime();

    // Dropping one takes it out of the list, so the walk steps past it first.
    std::list<std::shared_ptr<IOConnection>> &connections = _io_loops[io_index]->connections;
    for (auto it = connections.begin(); it != connections.end();) {
        std::shared_ptr<IOConnection> connection = *it;
        ++it;

        if (now_time - connection->last_alive_time > timeout_time) {
            RS_LOG(
                _logger,
                warn,
                "A client has said nothing for {} seconds.",
                _config.heartbeat_timeout_seconds
            );
            _ioDropConnection(connection);
            continue;
        }

        // This endpoint gave up on a stopped session, so its connection is dropped rather than
        // held open by the heartbeats below.
        if (connection->session && !connection->session->isConnected()) {
            RS_LOG(
                _logger,
                info,
                "Client {} was stopped, so its connection is dropped.",
                connection->session->getId()
            );
            _ioDropConnection(connection);
            continue;
        }

        // A heartbeat goes out only after the client is admitted, and only when the connection has
        // been quiet.
        if (!connection->session) continue;
        if (now_time - connection->last_send_time < interval_time) continue;
        _ioQueueFrame(connection, RSE_WORLD_REMOTE_MESSAGE_TYPE_HEARTBEAT, 0, RS_Bytes());
    }
}

void RS_WorldRemoteServer::_ioReadOneFrame(const std::shared_ptr<IOConnection> &connection) {
    if (connection->is_closed) return;

    auto on_payload = [this, connection](const boost::system::error_code &error, size_t) {
        if (error) {
            _ioDropConnection(connection);
            return;
        }
        _ioDispatchFrame(connection);
        if (!connection->is_closed && !connection->is_admitting) _ioReadOneFrame(connection);
    };

    auto on_header =
        [this, connection, on_payload](const boost::system::error_code &error, size_t) {
            if (error) {
                _ioDropConnection(connection);
                return;
            }

            RSE_WorldRemoteMessageType type = connection->reading.header.type;
            RBigSize max_size = 0;
            bool is_expected = false;
            if (type == RSE_WORLD_REMOTE_MESSAGE_TYPE_HANDSHAKE) {
                is_expected = connection->session == nullptr;
                max_size = RS_WORLD_REMOTE_MAX_HELLO_SIZE;
            } else if (type == RSE_WORLD_REMOTE_MESSAGE_TYPE_HANDLE_REQUEST ||
                       type == RSE_WORLD_REMOTE_MESSAGE_TYPE_CONTROL_RESPONSE) {
                is_expected = connection->session != nullptr;
                max_size = RS_WORLD_REMOTE_MAX_FRAME_SIZE;
            } else if (type == RSE_WORLD_REMOTE_MESSAGE_TYPE_HEARTBEAT) {
                is_expected = connection->session != nullptr;
                max_size = 0;
            }

            if (!is_expected) {
                RS_LOG(
                    _logger,
                    error,
                    "A client sent a {} frame it cannot send here.",
                    enumToString(connection->reading.header.type)
                );
                _ioDropConnection(connection);
                return;
            }
            if (connection->reading.header.size > max_size) {
                RS_LOG(
                    _logger,
                    error,
                    "A client sent a {} frame of {} bytes, over the {} threshold.",
                    enumToString(connection->reading.header.type),
                    connection->reading.header.size,
                    max_size
                );
                _ioDropConnection(connection);
                return;
            }

            // Protect from memory resize exception.
            try {
                connection->reading.payload.resize(connection->reading.header.size, false);
            } catch (const std::exception &failure) {
                RS_LOG(_logger, error, "Failed to read payload: {}.", failure.what());
                _ioDropConnection(connection);
                return;
            }

            if (connection->reading.header.size == 0) {
                _ioDispatchFrame(connection);
                if (!connection->is_closed && !connection->is_admitting)
                    _ioReadOneFrame(connection);
                return;
            }

            boost::asio::mutable_buffer buffer(
                connection->reading.payload.ptr(), connection->reading.header.size
            );
            if (connection->tls_stream != nullptr) {
                boost::asio::async_read(*connection->tls_stream, buffer, on_payload);
            } else {
                boost::asio::async_read(*connection->socket, buffer, on_payload);
            }
        };

    boost::asio::mutable_buffer buffer(
        &connection->reading.header, sizeof(connection->reading.header)
    );
    if (connection->tls_stream != nullptr) {
        boost::asio::async_read(*connection->tls_stream, buffer, on_header);
    } else {
        boost::asio::async_read(*connection->socket, buffer, on_header);
    }
}

void RS_WorldRemoteServer::_ioWriteOneFrame(const std::shared_ptr<IOConnection> &connection) {
    if (connection->is_closed || connection->is_writing) return;

    // A queued frame is owed to somebody, so those go out first, and the step's pack is taken only
    // when none is waiting. The pack is never queued, which is what lets a newer one replace it.
    if (!connection->frames.empty()) {
        connection->sending = std::move(connection->frames.front());
        connection->frames.pop_front();
    } else if (connection->session) {
        RS_NdMemory<RByte> pack;
        RIndex pack_index = connection->session->takeSendPack(pack);
        if (pack_index == RS_NULL_INDEX) return;

        connection->sending = IOFrame();
        connection->sending.header.type = RSE_WORLD_REMOTE_MESSAGE_TYPE_CONTROL_REQUEST;
        connection->sending.header.size = pack.size();
        connection->sending.pack = pack;
        connection->sending.pack_index = pack_index;
    } else {
        return;
    }

    connection->is_writing = true;
    connection->last_send_time = _getNowTime();

    // The frame is held whole until the write is done, since the buffers below are read long after
    // this call has returned.
    RS_BytesView bytes = connection->sending.toView();
    std::array<boost::asio::const_buffer, 2> buffer = {
        boost::asio::buffer(&connection->sending.header, sizeof(connection->sending.header)),
        boost::asio::buffer(bytes.data, bytes.elem_num)
    };

    auto on_written = [this, connection](const boost::system::error_code &error, size_t) {
        if (connection->sending.pack_index != RS_NULL_INDEX && connection->session) {
            connection->session->freeSendPack(connection->sending.pack_index);
        }
        connection->sending = IOFrame();
        connection->is_writing = false;

        if (error) {
            RS_LOG(_logger, warn, "The connection ended while sending: {}.", error.message());
            _ioDropConnection(connection);
            return;
        }
        _ioWriteOneFrame(connection);
    };

    if (connection->tls_stream != nullptr) {
        boost::asio::async_write(*connection->tls_stream, buffer, on_written);
    } else {
        boost::asio::async_write(*connection->socket, buffer, on_written);
    }
}

void RS_WorldRemoteServer::_ioDispatchFrame(const std::shared_ptr<IOConnection> &connection) {
    // A whole frame arrived, so this client is there. A client dribbling the payload of one frame
    // never gets here, and the sweep drops it.
    connection->last_alive_time = _getNowTime();

    RSE_WorldRemoteMessageType type = connection->reading.header.type;
    RS_BytesView payload = connection->reading.payload.toView();

    // A stopped session may already be freed, so its frames are passed over until the sweep drops
    // the connection.
    if (connection->session && !connection->session->isConnected()) return;

    try {
        if (type == RSE_WORLD_REMOTE_MESSAGE_TYPE_HANDSHAKE) {
            if (connection->session) {
                RS_LOG(_logger, warn, "A client said hello twice.");
                _ioDropConnection(connection);
                return;
            }

            RS_WorldRemoteClientHello hello;
            RS_FastDeserializer deserializer;
            deserializer.setData(payload);
            deserializer("hello", hello);

            // Reading pauses until the client is admitted, so nothing it sends is served on a
            // connection that has no session yet.
            connection->is_admitting = true;
            RIndex io_index = connection->io_index;
            _session_admit_queue->detachTask([this, io_index, connection, hello] {
                _sessionAdmit(io_index, connection, hello);
            });

        } else if (type == RSE_WORLD_REMOTE_MESSAGE_TYPE_CONTROL_RESPONSE) {
            if (!connection->session) return;
            connection->session->putRecvPack(
                connection->reading.payload.ptr(), connection->reading.header.size
            );

        } else if (type == RSE_WORLD_REMOTE_MESSAGE_TYPE_HANDLE_REQUEST) {
            if (!connection->session) return;
            RS_WorldRemoteHandleRequest request;
            RS_FastDeserializer deserializer;
            deserializer.setData(payload);
            deserializer("request", request);

            // An argument that does not match its method is that one call failing, not the client
            // being wrong about the frame, so the connection stays.
            RBigIndex request_id = connection->reading.header.request_id;
            try {
                connection->session->putHandleRequest(request_id, _handleParseRequest(request));
            } catch (const std::exception &failure) {
                RS_LOG(_logger, warn, "Cannot read a handle call: {}.", failure.what());
                answerHandleRequest(connection->session->getId(), request_id, failure.what());
            }
        }
    } catch (const std::exception &error) {
        RS_LOG(_logger, warn, "Cannot read a frame: {}.", error.what());
        _ioDropConnection(connection);
    }
}

void RS_WorldRemoteServer::_ioQueueFrame(
    const std::shared_ptr<IOConnection> &connection,
    RSE_WorldRemoteMessageType type,
    RBigIndex request_id,
    RS_Bytes payload
) {
    if (connection->is_closed) return;

    if (connection->frames.size() >= RS_WORLD_REMOTE_MAX_WAITING_FRAME_NUM) {
        RS_LOG(
            _logger,
            warn,
            "A client has {} frames waiting to go out, so it is disconnected.",
            connection->frames.size()
        );
        _ioDropConnection(connection);
        return;
    }

    IOFrame frame;
    frame.header.type = type;
    frame.header.request_id = request_id;
    frame.header.size = payload.size();
    frame.payload = std::move(payload);
    connection->frames.push_back(std::move(frame));
    _ioWriteOneFrame(connection);
}

void RS_WorldRemoteServer::_ioQueueMessages(const std::shared_ptr<IOConnection> &connection) {
    std::vector<RS_WorldMessage> messages = _message_log.getMessagesMatching(
        RS_MAX_SIZE, connection->next_message_index, RS_NULL_BIG_INDEX, RSE_WORLD_MESSAGE_INFO
    );
    if (messages.empty()) return;
    connection->next_message_index = messages.back().index + 1;

    RS_WorldRemoteHandleMessageResult data;
    for (const RS_WorldMessage &message : messages) {
        data.message.push_back(_getMessageData(message));
    }
    RS_Bytes payload;
    RS_FastSerializer serializer{RS_FastSerializationContainer(payload)};
    serializer("message", data);
    _ioQueueFrame(connection, RSE_WORLD_REMOTE_MESSAGE_TYPE_MESSAGE, 0, std::move(payload));
}

void RS_WorldRemoteServer::_ioDropConnection(const std::shared_ptr<IOConnection> &connection) {
    if (connection->is_closed) return;
    connection->is_closed = true;

    boost::system::error_code error;
    connection->socket->shutdown(boost::asio::ip::tcp::socket::shutdown_both, error);
    connection->socket->close(error);

    if (connection->session) {
        RS_LOG(_logger, info, "Client {} disconnected.", connection->session->getId());
        _sessionStop(connection->session->getId());
    }

    std::list<std::shared_ptr<IOConnection>> &connections =
        _io_loops[connection->io_index]->connections;
    for (auto it = connections.begin(); it != connections.end(); ++it) {
        if (*it != connection) continue;
        connections.erase(it);
        break;
    }
}

void RS_WorldRemoteServer::_ioPostToSession(
    RBigIndex session_id,
    std::function<void(const std::shared_ptr<IOConnection> &)> body
) {
    RIndex io_index = RS_NULL_INDEX;
    {
        std::lock_guard lock(_session_mutex);
        for (const SessionEntry &entry : _sessions) {
            if (entry.session->getId() != session_id) continue;
            io_index = entry.io_index;
            break;
        }
    }
    // A client that has gone is the ordinary reason for both misses below, so they are written down
    // for whoever is chasing a frame that never went out, and no louder than that.
    if (io_index == RS_NULL_INDEX) {
        RS_LOG(_logger, debug, "Client {} has gone, so nothing is sent to it.", session_id);
        return;
    }

    // The connection is found on its own thread rather than named by pointer here, so one dropped
    // in the meantime is simply not found.
    IOLoop &loop = *_io_loops[io_index];
    boost::asio::post(loop.context, [this, &loop, session_id, body = std::move(body)] {
        for (const std::shared_ptr<IOConnection> &connection : loop.connections) {
            if (!connection->session || connection->session->getId() != session_id) continue;
            body(connection);
            return;
        }
        RS_LOG(_logger, debug, "Connection of client {} has gone, so nothing is sent.", session_id);
    });
}

void RS_WorldRemoteServer::_ioMakeSelfSignedCertificate() {
    std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)> key(EVP_RSA_gen(2048), EVP_PKEY_free);
    if (!key) RS_THROW(RS_ExecutionException("Cannot make the key of the endpoint's certificate"));

    std::unique_ptr<X509, decltype(&X509_free)> certificate(X509_new(), X509_free);
    if (!certificate) RS_THROW(RS_ExecutionException("Cannot make the endpoint's certificate"));

    X509_set_version(certificate.get(), 2);
    ASN1_INTEGER_set(X509_get_serialNumber(certificate.get()), 1);
    X509_gmtime_adj(X509_getm_notBefore(certificate.get()), 0);
    X509_gmtime_adj(X509_getm_notAfter(certificate.get()), 60 * 60 * 24 * 365);
    X509_set_pubkey(certificate.get(), key.get());

    // The certificate names itself, since it is its own issuer.
    X509_NAME *name = X509_get_subject_name(certificate.get());
    X509_NAME_add_entry_by_txt(
        name, "CN", MBSTRING_ASC, reinterpret_cast<const unsigned char *>("rise-origin"), -1, -1, 0
    );
    X509_set_issuer_name(certificate.get(), name);

    if (X509_sign(certificate.get(), key.get(), EVP_sha256()) == 0) {
        RS_THROW(RS_ExecutionException("Cannot sign the endpoint's certificate"));
    }

    std::unique_ptr<BIO, decltype(&BIO_free)> certificate_bytes(BIO_new(BIO_s_mem()), BIO_free);
    std::unique_ptr<BIO, decltype(&BIO_free)> key_bytes(BIO_new(BIO_s_mem()), BIO_free);
    if (PEM_write_bio_X509(certificate_bytes.get(), certificate.get()) == 0 ||
        PEM_write_bio_PrivateKey(
            key_bytes.get(), key.get(), nullptr, nullptr, 0, nullptr, nullptr
        ) == 0) {
        RS_THROW(RS_ExecutionException("Cannot read out the endpoint's certificate"));
    }

    char *certificate_text = nullptr;
    char *key_text = nullptr;
    long certificate_size = BIO_get_mem_data(certificate_bytes.get(), &certificate_text);
    long key_size = BIO_get_mem_data(key_bytes.get(), &key_text);

    boost::system::error_code error;
    _io_tls_context->use_certificate(
        boost::asio::const_buffer(certificate_text, size_t(certificate_size)),
        boost::asio::ssl::context::pem,
        error
    );
    if (error) {
        RS_THROW(
            RS_ExecutionException("Cannot take the endpoint's certificate: {}", error.message())
        );
    }
    _io_tls_context->use_private_key(
        boost::asio::const_buffer(key_text, size_t(key_size)), boost::asio::ssl::context::pem, error
    );
    if (error) {
        RS_THROW(RS_ExecutionException("Cannot take the endpoint's key: {}", error.message()));
    }
}

void RS_WorldRemoteServer::_handleRunRequest(
    const std::shared_ptr<RS_WorldRemoteServerSession> &session,
    RBigIndex request_id,
    const RS_WorldRemoteHandleParsedRequest &request
) {
    const std::string &method = request.method;

    RS_WorldRemoteHandleResponse response;
    response.is_ok = true;
    try {
        // State.
        if (method == "pause") {
            session->pause();
        } else if (method == "resume") {
            session->resume();
        } else if (method == "terminate") {
            session->terminate();

            // Whole world.
        } else if (method == "getWorld") {
            RS_WorldRemoteHandleRSCResult result;
            result.rsc = rsc::RS_RSCArchive::toBytesAny(session->getWorld());
            response.result = _getResultBytes(result);
        } else if (method == "getWorldCharacterizationNames") {
            RS_WorldCharacterizationNames result = session->getWorldCharacterizationNames();
            response.result = _getResultBytes(result);
        } else if (method == "getModifiableCharacterizationNames") {
            RS_WorldCharacterizationNames result = session->getModifiableCharacterizationNames();
            response.result = _getResultBytes(result);
        } else if (method == "getOwnedCharacterizationNames") {
            RS_WorldCharacterizationNames result = session->getOwnedCharacterizationNames();
            response.result = _getResultBytes(result);
        } else if (method == "findDirectDependencies") {
            RS_WorldRemoteHandleCharacterizationNameListResult result;
            result.names = session->findDirectDependencies(
                request.argument->as<RS_WorldCharacterizationName>()
            );
            response.result = _getResultBytes(result);
        } else if (method == "findDirectDependents") {
            RS_WorldRemoteHandleCharacterizationNameListResult result;
            result.names =
                session->findDirectDependents(request.argument->as<RS_WorldCharacterizationName>());
            response.result = _getResultBytes(result);
        } else if (method == "removeWithDependents") {
            _handleQueueWorldTask(
                session,
                request_id,
                session->removeWithDependents(request.argument->as<RS_WorldCharacterizationName>())
            );
            return;
        } else if (method == "setSimulation") {
            _handleQueueWorldTask(
                session,
                request_id,
                session->setSimulation(request.argument->as<rsc::RSC_Simulation>())
            );
            return;

            // Resource.
        } else if (method == "addResource") {
            const auto &value = request.argument->as<rsc::RSC_ResourceVariant>();
            _handleQueueWorldTask(session, request_id, session->addResource(value));
            return;
        } else if (method == "removeResource") {
            std::string name = request.argument->as<std::string>();
            _handleQueueWorldTask(session, request_id, session->removeResource(name));
            return;
        } else if (method == "findResource") {
            RS_WorldRemoteHandleRSCResult result;
            result.rsc = rsc::RS_RSCArchive::toBytesVariant(
                session->findResource(request.argument->as<std::string>())
            );
            response.result = _getResultBytes(result);
        } else if (method == "findResourceGID") {
            RS_WorldRemoteHandleIndexResult result;
            result.value = session->findResourceGID(request.argument->as<std::string>());
            if (result.value == RS_NULL_GID) {
                RS_THROW(
                    RS_NotFoundException("Name [{}] not found", request.argument->as<std::string>())
                );
            }
            response.result = _getResultBytes(result);
        } else if (method == "findResourceName") {
            RS_WorldRemoteHandleStringResult result;
            result.value = session->findResourceName(request.argument->as<RGid>());
            if (result.value.empty()) {
                RS_THROW(RS_NotFoundException("Gid [{}] not found", request.argument->as<RGid>()));
            }
            response.result = _getResultBytes(result);

            // Essence.
        } else if (method == "addEssence") {
            const auto &value = request.argument->as<rsc::RSC_EssenceVariant>();
            _handleQueueWorldTask(session, request_id, session->addEssence(value));
            return;
        } else if (method == "updateEssence") {
            const auto &argument =
                request.argument->as<std::pair<std::string, rsc::RSC_EssenceVariant>>();
            _handleQueueWorldTask(
                session, request_id, session->updateEssence(argument.first, argument.second)
            );
            return;
        } else if (method == "removeEssence") {
            std::string name = request.argument->as<std::string>();
            _handleQueueWorldTask(session, request_id, session->removeEssence(name));
            return;
        } else if (method == "findEssence") {
            RS_WorldRemoteHandleRSCResult result;
            result.rsc = rsc::RS_RSCArchive::toBytesVariant(
                session->findEssence(request.argument->as<std::string>())
            );
            response.result = _getResultBytes(result);
        } else if (method == "findEssenceGID") {
            RS_WorldRemoteHandleIndexResult result;
            result.value = session->findEssenceGID(request.argument->as<std::string>());
            if (result.value == RS_NULL_GID) {
                RS_THROW(
                    RS_NotFoundException("Name [{}] not found", request.argument->as<std::string>())
                );
            }
            response.result = _getResultBytes(result);
        } else if (method == "findEssenceName") {
            RS_WorldRemoteHandleStringResult result;
            result.value = session->findEssenceName(request.argument->as<RGid>());
            if (result.value.empty()) {
                RS_THROW(RS_NotFoundException("Gid [{}] not found", request.argument->as<RGid>()));
            }
            response.result = _getResultBytes(result);

            // Entity.
        } else if (method == "addEntity") {
            const auto &value = request.argument->as<rsc::RSC_EntityVariant>();
            _handleQueueWorldTask(session, request_id, session->addEntity(value));
            return;
        } else if (method == "removeEntity") {
            std::string name = request.argument->as<std::string>();
            _handleQueueWorldTask(session, request_id, session->removeEntity(name));
            return;
        } else if (method == "freezeEntity") {
            std::string name = request.argument->as<std::string>();
            _handleQueueWorldTask(session, request_id, session->freezeEntity(name));
            return;
        } else if (method == "unfreezeEntity") {
            std::string name = request.argument->as<std::string>();
            _handleQueueWorldTask(session, request_id, session->unfreezeEntity(name));
            return;
        } else if (method == "findEntity") {
            RS_WorldRemoteHandleRSCResult result;
            result.rsc = rsc::RS_RSCArchive::toBytesVariant(
                session->findEntity(request.argument->as<std::string>())
            );
            response.result = _getResultBytes(result);
        } else if (method == "isEntityFrozen") {
            const std::string &name = request.argument->as<std::string>();
            if (session->findEntityGID(name) == RS_NULL_GID) {
                RS_THROW(RS_NotFoundException("Name [{}] not found", name));
            }
            RS_WorldRemoteHandleBoolResult result;
            result.value = session->isEntityFrozen(name);
            response.result = _getResultBytes(result);
        } else if (method == "findEntityGID") {
            RS_WorldRemoteHandleIndexResult result;
            result.value = session->findEntityGID(request.argument->as<std::string>());
            if (result.value == RS_NULL_GID) {
                RS_THROW(
                    RS_NotFoundException("Name [{}] not found", request.argument->as<std::string>())
                );
            }
            response.result = _getResultBytes(result);
        } else if (method == "findEntityName") {
            RS_WorldRemoteHandleStringResult result;
            result.value = session->findEntityName(request.argument->as<RGid>());
            if (result.value.empty()) {
                RS_THROW(RS_NotFoundException("Gid [{}] not found", request.argument->as<RGid>()));
            }
            response.result = _getResultBytes(result);

            // Record.
        } else if (method == "addRecord") {
            const auto &value = request.argument->as<rsc::RSC_RecordVariant>();
            _handleQueueWorldTask(session, request_id, session->addRecord(value));
            return;
        } else if (method == "removeRecord") {
            std::string name = request.argument->as<std::string>();
            _handleQueueWorldTask(session, request_id, session->removeRecord(name));
            return;
        } else if (method == "findRecord") {
            RS_WorldRemoteHandleRSCResult result;
            result.rsc = rsc::RS_RSCArchive::toBytesVariant(
                session->findRecord(request.argument->as<std::string>())
            );
            response.result = _getResultBytes(result);
        } else if (method == "findRecordGID") {
            RS_WorldRemoteHandleIndexResult result;
            result.value = session->findRecordGID(request.argument->as<std::string>());
            if (result.value == RS_NULL_GID) {
                RS_THROW(
                    RS_NotFoundException("Name [{}] not found", request.argument->as<std::string>())
                );
            }
            response.result = _getResultBytes(result);
        } else if (method == "findRecordName") {
            RS_WorldRemoteHandleStringResult result;
            result.value = session->findRecordName(request.argument->as<RGid>());
            if (result.value.empty()) {
                RS_THROW(RS_NotFoundException("Gid [{}] not found", request.argument->as<RGid>()));
            }
            response.result = _getResultBytes(result);

            // Signal.
        } else if (method == "addSignal") {
            const auto &value = request.argument->as<rsc::RSC_SignalVariant>();
            _handleQueueWorldTask(session, request_id, session->addSignal(value));
            return;
        } else if (method == "removeSignal") {
            std::string name = request.argument->as<std::string>();
            _handleQueueWorldTask(session, request_id, session->removeSignal(name));
            return;
        } else if (method == "findSignal") {
            RS_WorldRemoteHandleRSCResult result;
            result.rsc = rsc::RS_RSCArchive::toBytesVariant(
                session->findSignal(request.argument->as<std::string>())
            );
            response.result = _getResultBytes(result);
        } else if (method == "findSignalGID") {
            RS_WorldRemoteHandleIndexResult result;
            result.value = session->findSignalGID(request.argument->as<std::string>());
            if (result.value == RS_NULL_GID) {
                RS_THROW(
                    RS_NotFoundException("Name [{}] not found", request.argument->as<std::string>())
                );
            }
            response.result = _getResultBytes(result);
        } else if (method == "findSignalName") {
            RS_WorldRemoteHandleStringResult result;
            result.value = session->findSignalName(request.argument->as<RGid>());
            if (result.value.empty()) {
                RS_THROW(RS_NotFoundException("Gid [{}] not found", request.argument->as<RGid>()));
            }
            response.result = _getResultBytes(result);

            // Recorder.
        } else if (method == "addRecorder") {
            const auto &value = request.argument->as<rsc::RSC_RecorderVariant>();
            _handleQueueWorldTask(session, request_id, session->addRecorder(value));
            return;
        } else if (method == "removeRecorder") {
            std::string name = request.argument->as<std::string>();
            _handleQueueWorldTask(session, request_id, session->removeRecorder(name));
            return;
        } else if (method == "findRecorder") {
            RS_WorldRemoteHandleRSCResult result;
            result.rsc = rsc::RS_RSCArchive::toBytesVariant(
                session->findRecorder(request.argument->as<std::string>())
            );
            response.result = _getResultBytes(result);
        } else if (method == "findRecorderGID") {
            RS_WorldRemoteHandleIndexResult result;
            result.value = session->findRecorderGID(request.argument->as<std::string>());
            if (result.value == RS_NULL_GID) {
                RS_THROW(
                    RS_NotFoundException("Name [{}] not found", request.argument->as<std::string>())
                );
            }
            response.result = _getResultBytes(result);
        } else if (method == "findRecorderName") {
            RS_WorldRemoteHandleStringResult result;
            result.value = session->findRecorderName(request.argument->as<RGid>());
            if (result.value.empty()) {
                RS_THROW(RS_NotFoundException("Gid [{}] not found", request.argument->as<RGid>()));
            }
            response.result = _getResultBytes(result);

            // Controller.
        } else if (method == "addController") {
            const auto &value = request.argument->as<rsc::RSC_ControllerVariant>();
            _handleQueueWorldTask(session, request_id, session->addController(value));
            return;
        } else if (method == "removeController") {
            std::string name = request.argument->as<std::string>();
            _handleQueueWorldTask(session, request_id, session->removeController(name));
            return;
        } else if (method == "findController") {
            RS_WorldRemoteHandleRSCResult result;
            result.rsc = rsc::RS_RSCArchive::toBytesVariant(
                session->findController(request.argument->as<std::string>())
            );
            response.result = _getResultBytes(result);
        } else if (method == "findControllerGID") {
            RS_WorldRemoteHandleIndexResult result;
            result.value = session->findControllerGID(request.argument->as<std::string>());
            if (result.value == RS_NULL_GID) {
                RS_THROW(
                    RS_NotFoundException("Name [{}] not found", request.argument->as<std::string>())
                );
            }
            response.result = _getResultBytes(result);
        } else if (method == "findControllerName") {
            RS_WorldRemoteHandleStringResult result;
            result.value = session->findControllerName(request.argument->as<RGid>());
            if (result.value.empty()) {
                RS_THROW(RS_NotFoundException("Gid [{}] not found", request.argument->as<RGid>()));
            }
            response.result = _getResultBytes(result);
        } else {
            RS_THROW(RS_InvalidArgumentException("Handle method [{}] is unknown", method));
        }
    } catch (const RS_NotFoundException &error) {
        response.is_ok = false;
        response.result = RS_Bytes();
        response.error = error.what();
        response.fail_reason = RIndex(RSE_WORLD_TASK_FAIL_NOT_FOUND);
    } catch (const RS_InvalidAccessException &error) {
        const bool is_administration = method == "pause" || method == "resume" ||
                                       method == "terminate" || method == "getWorld";
        response.is_ok = false;
        response.result = RS_Bytes();
        response.error = error.what();
        response.fail_reason = RIndex(
            is_administration ? RSE_WORLD_TASK_FAIL_NOT_PERMITTED : RSE_WORLD_TASK_FAIL_NOT_HELD
        );
    } catch (const RS_CommunicationException &) {
        // The supervisor is gone. The end status the client hears answers the call.
        return;
    } catch (const std::exception &error) {
        RS_LOG(_logger, warn, "Handle call [{}] failed: {}.", method, error.what());
        response.is_ok = false;
        response.result = RS_Bytes();
        response.error = error.what();
        response.fail_reason = RIndex(RSE_WORLD_TASK_FAIL_EXECUTION);
    }
    _handleQueueResponse(session->getId(), request_id, response);
}

void RS_WorldRemoteServer::_handleRunTransaction(
    const std::shared_ptr<RS_WorldRemoteServerSession> &session,
    RBigIndex request_id,
    const std::deque<std::pair<RBigIndex, RS_WorldRemoteHandleParsedRequest>> &transaction_requests
) {
    RS_WorldRemoteHandleResponse response;
    response.is_ok = true;

    if (!transaction_requests.empty()) {
        // The world's api lock is taken here and given up at the end of this call, so it is held
        // for the dispatch and never for as long as a client takes to send its next word.
        try {
            session->beginModificationTransaction();
            for (const auto &[held_request_id, request] : transaction_requests) {
                _handleRunRequest(session, held_request_id, request);
            }
            session->endModificationTransaction();
        } catch (const RS_CommunicationException &) {
            // The supervisor is gone. The end status the client hears answers the call.
            return;
        } catch (const std::exception &error) {
            RS_LOG(
                _logger,
                warn,
                "Transaction of '{}' failed: {}.",
                session->getUserName(),
                error.what()
            );
            response.is_ok = false;
            response.error = error.what();
            response.fail_reason = RIndex(RSE_WORLD_TASK_FAIL_EXECUTION);
        }
    }
    _handleQueueResponse(session->getId(), request_id, response);
}

void RS_WorldRemoteServer::_handleQueueWorldTask(
    const std::shared_ptr<RS_WorldRemoteServerSession> &session,
    RBigIndex request_id,
    std::shared_future<RS_WorldTaskData> future
) {
    if (!_handle_world_task_queue) return;

    HandleWorldTask world_task;
    world_task.session = session;
    world_task.request_id = request_id;
    world_task.future = std::move(future);

    // Note: The task runs on the world's own thread, so waiting here is what keeps the queue that
    // serves handle calls free to take the next one.

    _handle_world_task_queue->detachTask([this, world_task = std::move(world_task)]() mutable {
        RS_WorldTaskData data;
        try {
            data = world_task.future.get();
        } catch (const RS_ClosedException &) {
            // The world ended. The end status the client hears answers the call.
            return;
        }

        RS_WorldRemoteHandleResponse response;
        response.is_ok = data.is<RS_WorldTaskDataSuccess>();
        if (data.is<RS_WorldTaskDataFailed>()) {
            response.error = data.as<RS_WorldTaskDataFailed>().error;
            response.fail_reason = RIndex(data.as<RS_WorldTaskDataFailed>().reason);
        } else if (data.as<RS_WorldTaskDataSuccess>().value.is<RGid>()) {
            response.created_gid = data.as<RS_WorldTaskDataSuccess>().value.as<RGid>();
        }
        _handleQueueResponse(world_task.session->getId(), world_task.request_id, response);
    });
}

void RS_WorldRemoteServer::_handleQueueResponse(
    RBigIndex session_id,
    RBigIndex request_id,
    RS_WorldRemoteHandleResponse &response
) {
    RS_Bytes payload;
    RS_FastSerializer serializer{RS_FastSerializationContainer(payload)};
    serializer("response", response);

    _ioPostToSession(
        session_id,
        [this,
         request_id,
         payload = std::move(payload)](const std::shared_ptr<IOConnection> &connection) {
            _ioQueueFrame(
                connection, RSE_WORLD_REMOTE_MESSAGE_TYPE_HANDLE_RESPONSE, request_id, payload
            );
        }
    );
}

RS_WorldRemoteHandleParsedRequest RS_WorldRemoteServer::_handleParseRequest(
    const RS_WorldRemoteHandleRequest &request
) {
    const std::string &method = request.method;
    const RS_Bytes &bytes = request.argument;

    RS_WorldRemoteHandleParsedRequest parsed;
    parsed.method = method;

    if (method == "addResource") {
        parsed.argument =
            std::make_shared<RS_Any>(_getRSCArgument<rsc::RSC_ResourceVariant>(bytes));
    } else if (method == "addEssence") {
        parsed.argument = std::make_shared<RS_Any>(_getRSCArgument<rsc::RSC_EssenceVariant>(bytes));
    } else if (method == "addEntity") {
        parsed.argument = std::make_shared<RS_Any>(_getRSCArgument<rsc::RSC_EntityVariant>(bytes));
    } else if (method == "addRecord") {
        parsed.argument = std::make_shared<RS_Any>(_getRSCArgument<rsc::RSC_RecordVariant>(bytes));
    } else if (method == "addSignal") {
        parsed.argument = std::make_shared<RS_Any>(_getRSCArgument<rsc::RSC_SignalVariant>(bytes));
    } else if (method == "addRecorder") {
        parsed.argument =
            std::make_shared<RS_Any>(_getRSCArgument<rsc::RSC_RecorderVariant>(bytes));
    } else if (method == "addController") {
        parsed.argument =
            std::make_shared<RS_Any>(_getRSCArgument<rsc::RSC_ControllerVariant>(bytes));
    } else if (method == "setSimulation") {
        parsed.argument =
            std::make_shared<RS_Any>(rsc::RS_RSCArchive::fromBytes<rsc::RSC_Simulation>(
                _getArgument<RS_WorldRemoteHandleRSCArgument>(bytes).rsc.toView()
            ));
    } else if (method == "updateEssence") {
        // The target name travels beside the characterization, so the world can still refuse a
        // pair that does not agree.
        auto argument = _getArgument<RS_WorldRemoteHandleNameAndRSCArgument>(bytes);
        rsc::RSC_EssenceVariant essence;
        rsc::RS_RSCArchive::fromBytesVariant(argument.rsc.toView(), essence);
        parsed.argument =
            std::make_shared<RS_Any>(std::make_pair(std::move(argument.name), std::move(essence)));
    } else if (method == "findResourceName" || method == "findEssenceName" ||
               method == "findEntityName" || method == "findRecordName" ||
               method == "findSignalName" || method == "findRecorderName" ||
               method == "findControllerName") {
        parsed.argument =
            std::make_shared<RS_Any>(_getArgument<RS_WorldRemoteHandleGidArgument>(bytes).gid);
    } else if (method == "findDirectDependencies" || method == "findDirectDependents" ||
               method == "removeWithDependents") {
        parsed.argument = std::make_shared<RS_Any>(
            _getArgument<RS_WorldRemoteHandleCharacterizationNameArgument>(bytes).name
        );
    } else if (!bytes.empty()) {
        parsed.argument =
            std::make_shared<RS_Any>(_getArgument<RS_WorldRemoteHandleNameArgument>(bytes).name);
    }
    return parsed;
}

void RS_WorldRemoteServer::_sessionCheckThreadFunc() {
    while (_is_running) {
        std::this_thread::sleep_for(std::chrono::milliseconds(RS_WORLD_REMOTE_CHECK_INTERVAL_MS));
        if (!_is_running) break;

        // Liveness is counted per connection rather than per session, so one rule covers a client
        // from the moment it is accepted, and the sweep needs no lock at all.
        for (RIndex i = 0; i < RIndex(_io_loops.size()); i++) {
            boost::asio::post(_io_loops[i]->context, [this, i] { _ioCheckConnections(i); });
        }
    }
}

void RS_WorldRemoteServer::_sessionAdmit(
    RIndex io_index,
    const std::shared_ptr<IOConnection> &connection,
    RS_WorldRemoteClientHello hello
) {
    RS_Version client_version;
    RS_Version server_version;
    client_version.fromString(hello.engine_version);
    server_version.fromString(RS_ENGINE_VERSION);
    if (client_version.major != server_version.major ||
        client_version.minor != server_version.minor) {
        _sessionRefuse(
            connection,
            format(
                "Client engine version [{}] cannot be served by [{}]",
                hello.engine_version,
                RS_ENGINE_VERSION
            )
        );
        return;
    }

    RBigIndex session_id = 0;
    {
        std::lock_guard lock(_session_mutex);
        session_id = _session_next_id++;
    }

    auto session =
        std::make_shared<RS_WorldRemoteServerSession>(session_id, _config, _host_provider, this);
    session->init();
    RS_WorldRemoteServerHello answer;
    try {
        session->start(hello.username, hello.password, _supervisor);
        answer.world_name = session->name();
    } catch (const std::exception &error) {
        _sessionRefuse(connection, error.what());
        return;
    }

    answer.is_admitted = true;
    answer.session_id = session_id;
    answer.engine_version = RS_ENGINE_VERSION;
    answer.is_encoding_enabled = _config.codec.is_encoding_enabled;
    answer.video_encode_min_pixel_num = _config.codec.video_encode_min_pixel_num;
    answer.video_encode_thread_num =
        _config.codec.video_encoder.as<rsc::RSC_SimulationRemoteVideoEncoderSoftwareAv1>()
            .thread_num;
    answer.heartbeat_interval_seconds = _config.heartbeat_interval_seconds;
    answer.heartbeat_timeout_seconds = _config.heartbeat_timeout_seconds;
    answer.status = RIndex(session->getStatus());

    RS_Bytes payload;
    RS_FastSerializer serializer{RS_FastSerializationContainer(payload)};
    serializer("hello", answer);

    {
        std::lock_guard lock(_session_mutex);
        _sessions.push_back(SessionEntry{session, io_index});
    }
    RS_LOG(_logger, info, "Client {} was admitted as '{}'.", session_id, hello.username);

    // The session is attached and future connection reading is delegated to the same IO loop
    // that owns the socket.
    boost::asio::post(
        _io_loops[io_index]->context, [this, connection, session, payload = std::move(payload)] {
            if (connection->is_closed) {
                _sessionStop(session->getId());
                return;
            }
            connection->session = session;
            connection->is_admitting = false;
            _ioQueueFrame(connection, RSE_WORLD_REMOTE_MESSAGE_TYPE_HANDSHAKE, 0, payload);

            // The hello goes first. The world's info and the messages it logged so far follow it.
            _ioQueueFrame(
                connection,
                RSE_WORLD_REMOTE_MESSAGE_TYPE_INFO,
                0,
                _getInfoBytes(session->getWorldInfo())
            );
            _ioQueueMessages(connection);
            _ioReadOneFrame(connection);
        }
    );
}

void RS_WorldRemoteServer::_sessionRefuse(
    const std::shared_ptr<IOConnection> &connection,
    const std::string &error
) {
    RS_LOG(_logger, warn, "A client was refused: {}.", error);

    RS_WorldRemoteServerHello answer;
    answer.is_admitted = false;
    answer.error = error;
    answer.engine_version = RS_ENGINE_VERSION;

    RS_Bytes payload;
    RS_FastSerializer serializer{RS_FastSerializationContainer(payload)};
    serializer("hello", answer);

    // The reason goes out before the connection does, so the caller knows whether coming back
    // later is worth it.
    boost::asio::post(
        _io_loops[connection->io_index]->context, [this, connection, payload = std::move(payload)] {
            _ioQueueFrame(connection, RSE_WORLD_REMOTE_MESSAGE_TYPE_HANDSHAKE, 0, payload);
            _ioDropConnection(connection);
        }
    );
}

void RS_WorldRemoteServer::_sessionStop(RBigIndex session_id) {
    std::shared_ptr<RS_WorldRemoteServerSession> stopped;
    {
        std::lock_guard lock(_session_mutex);
        for (const SessionEntry &entry : _sessions) {
            if (entry.session->getId() == session_id && entry.session->isConnected()) {
                stopped = entry.session;
                break;
            }
        }
    }
    if (!stopped) return;

    stopped->stop();
    if (!_session_cleanup_queue) return;
    _session_cleanup_queue->detachTask([this, stopped] { _sessionFree(stopped); });
}

void RS_WorldRemoteServer::_sessionFree(
    const std::shared_ptr<RS_WorldRemoteServerSession> &session
) {
    // The session releases its user in free, so the account can reconnect once it is gone from
    // the list.
    session->free();

    std::lock_guard lock(_session_mutex);
    for (auto it = _sessions.begin(); it != _sessions.end(); ++it) {
        if (it->session->getId() == session->getId()) {
            _sessions.erase(it);
            break;
        }
    }
}

std::shared_ptr<RS_WorldRemoteServerSession> RS_WorldRemoteServer::_sessionFind(
    RBigIndex session_id
) const {
    std::lock_guard lock(_session_mutex);
    for (const SessionEntry &entry : _sessions) {
        if (entry.session->getId() == session_id) return entry.session;
    }
    return {};
}

RS_WorldRemoteHandleMessage RS_WorldRemoteServer::_getMessageData(const RS_WorldMessage &message) {
    RS_WorldRemoteHandleMessage data;
    data.index = message.index;
    data.time =
        std::chrono::duration_cast<std::chrono::nanoseconds>(message.time.time_since_epoch())
            .count();
    data.level = RIndex(message.level);
    data.text = message.text;
    return data;
}

RS_Bytes RS_WorldRemoteServer::_getInfoBytes(
    const std::unordered_map<std::string, std::string> &info
) {
    RS_WorldRemoteInfo data;
    for (const auto &[name, value] : info) {
        data.names.push_back(name);
        data.values.push_back(value);
    }
    RS_Bytes payload;
    RS_FastSerializer serializer{RS_FastSerializationContainer(payload)};
    serializer("info", data);
    return payload;
}

RBigIndex RS_WorldRemoteServer::_getNowTime() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch()
    )
        .count();
}

}  // namespace rise
