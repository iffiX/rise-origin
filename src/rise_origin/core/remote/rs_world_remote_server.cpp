// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rs_world_remote_server.h"

#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/x509.h>

#include <boost/asio/ip/address.hpp>
#include <chrono>
#include <future>
#include <memory>
#include <utility>

#include "../handle/rs_world_raw_handle.h"
#include "rise_origin/utils/string/rs_format.h"
#include "rs_world_remote_data.h"

namespace rise {

RS_WorldRemoteServer::RS_WorldRemoteServer(
    const rsc::RSC_SimulationRemote &config,
    RS_MemoryProvider *host_provider
)
    : _config(config), _host_provider(host_provider), _acceptor(_io_context) {}

void RS_WorldRemoteServer::init() {
    if (logging::get("root")) {
        _logger = logging::get("root")->clone("world remote server");
    }

    if (_config.security.is_tls_enabled) {
        _tls_context =
            std::make_unique<boost::asio::ssl::context>(boost::asio::ssl::context::tlsv13_server);
        if (_config.security.is_self_signed) {
            _makeSelfSignedCertificate();
        } else {
            boost::system::error_code error;
            _tls_context->use_certificate_chain_file(_config.security.cert_path, error);
            if (error) {
                RS_THROW(RS_InvalidArgumentException(
                    "Cannot read the certificate [{}]: {}",
                    _config.security.cert_path,
                    error.message()
                ));
            }
            _tls_context->use_private_key_file(
                _config.security.key_path, boost::asio::ssl::context::pem, error
            );
            if (error) {
                RS_THROW(RS_InvalidArgumentException(
                    "Cannot read the key [{}]: {}", _config.security.key_path, error.message()
                ));
            }
        }
    }

    _cleanup_queue = std::make_unique<RS_ThreadQueue>();
}

void RS_WorldRemoteServer::start(std::shared_ptr<RS_World> world) {
    _world = std::move(world);
    _handle = std::make_shared<RS_WorldRawHandle>(_world);

    boost::system::error_code error;
    boost::asio::ip::address address = boost::asio::ip::make_address(_config.bind_address, error);
    if (error) {
        RS_THROW(RS_InvalidArgumentException(
            "Cannot serve on address [{}]: {}", _config.bind_address, error.message()
        ));
    }

    boost::asio::ip::tcp::endpoint endpoint(address, uint16_t(_config.port));
    _acceptor.open(endpoint.protocol(), error);
    if (!error) _acceptor.set_option(boost::asio::ip::tcp::acceptor::reuse_address(true), error);
    if (!error) _acceptor.bind(endpoint, error);
    if (!error) _acceptor.listen(boost::asio::socket_base::max_listen_connections, error);
    if (error) {
        RS_THROW(RS_InvalidArgumentException(
            "Cannot serve on {}:{}: {}", _config.bind_address, RIndex(_config.port), error.message()
        ));
    }

    _is_running = true;
    _accept_thread = std::thread(&RS_WorldRemoteServer::_acceptThreadFunc, this);
    _status_thread = std::thread(&RS_WorldRemoteServer::_statusThreadFunc, this);
    _message_thread = std::thread(&RS_WorldRemoteServer::_messageThreadFunc, this);
    RS_LOG(_logger, info, "Serving on {}:{}.", _config.bind_address, RIndex(_config.port));
}

void RS_WorldRemoteServer::stop() {
    _is_running = false;

    // The acceptor waits inside the io context rather than inside a read of its own, so stopping
    // that context is what ends the wait.
    _io_context.stop();

    // Both watchers wait on the world, so they are woken through the world they wait on.
    if (_world) {
        _world->status_cv.notify_all();
        _world->message_cv.notify_all();
    }

    std::lock_guard lock(_session_mutex);
    for (auto &s : _sessions) s->stop();
}

void RS_WorldRemoteServer::free() {
    if (_accept_thread.joinable()) _accept_thread.join();
    if (_status_thread.joinable()) _status_thread.join();
    if (_message_thread.joinable()) _message_thread.join();

    boost::system::error_code error;
    _acceptor.close(error);

    std::vector<std::shared_ptr<RS_WorldRemoteServerSession>> sessions;
    {
        std::lock_guard lock(_session_mutex);
        sessions.swap(_sessions);
    }
    for (auto &s : sessions) {
        s->stop();
        s->free();
    }
    sessions.clear();

    // Whatever the step handed over is finished here, and the lock is not held while it is, since a
    // client being freed still reaches into the world.
    _cleanup_queue.reset();

    _tls_context.reset();
    _handle.reset();
    _world.reset();
}

void RS_WorldRemoteServer::exchange(RBigFloat time, std::vector<RS_WorldController> &controllers) {
    std::vector<std::shared_ptr<RS_WorldRemoteServerSession>> sessions;
    {
        std::lock_guard lock(_session_mutex);
        for (auto &s : _sessions) {
            if (s->isConnected()) sessions.push_back(s);
        }
    }
    if (sessions.empty()) return;

    // Every client packs its own step at once, and the step waits for all of them after, so it
    // costs the slowest encode rather than the sum of them.
    std::vector<std::future<bool>> packed;
    packed.reserve(sessions.size());
    for (auto &s : sessions) packed.push_back(s->sendControl(time, controllers));

    std::vector<std::shared_ptr<RS_WorldRemoteServerSession>> sent_sessions;
    for (RSize i = 0; i < sessions.size(); i++) {
        if (packed[i].get()) sent_sessions.push_back(sessions[i]);
    }

    if (_config.is_synchronous) {
        // One deadline for the whole step, so waiting on each client in turn costs no more than
        // waiting on the slowest.
        auto deadline = std::chrono::steady_clock::now() +
                        std::chrono::duration<RFloat>(_config.client_timeout_seconds);
        for (auto &s : sent_sessions) {
            std::chrono::duration<RFloat> remaining = deadline - std::chrono::steady_clock::now();
            if (s->waitControl(RS_MAX(remaining.count(), RFloat(0)))) continue;

            // Ending a client only closes its connection, and the freeing is left to the cleanup
            // queue, so this thread never waits on a thread that is waiting on this thread.
            RS_LOG(_logger, warn, "Client {} did not answer in time.", s->getId());
            s->stop();
        }
    }

    for (auto &s : sent_sessions) {
        if (s->isConnected()) s->recvControl(controllers);
    }
}

RSize RS_WorldRemoteServer::getClientNum() const {
    std::lock_guard lock(_session_mutex);
    return RSize(_sessions.size());
}

void RS_WorldRemoteServer::_acceptThreadFunc() {
    _acceptOneClient();
    _io_context.run();
}

void RS_WorldRemoteServer::_statusThreadFunc() {
    // The wait is written here rather than taken from the world, so that the endpoint stopping is
    // part of what it waits for and the thread leaves on its own.
    RSE_WorldStatus status = _world->getStatusAndStatusInfo().first;
    while (_is_running) {
        {
            std::unique_lock lock(_world->status_mutex);
            _world->status_cv.wait(lock, [this, status] {
                return _world->status != status || !_is_running;
            });
            if (!_is_running) break;
            status = _world->status;
        }

        RS_LOG(_logger, info, "World reached status {}.", enumToString(status));
        {
            std::lock_guard lock(_session_mutex);
            for (auto &s : _sessions) {
                if (s->isConnected()) s->sendStatus(status);
            }
        }
        // An ended world reports nothing further, so waiting again would never return.
        if (isWorldEnd(status)) break;
    }
}

void RS_WorldRemoteServer::_messageThreadFunc() {
    RBigIndex next_index = 0;
    while (_is_running) {
        std::vector<RS_WorldMessage> messages;
        {
            std::unique_lock lock(_world->message_mutex);
            _world->message_cv.wait(lock, [this, next_index] {
                return !_is_running || _world->is_message_log_closed ||
                       (!_world->messages.empty() && _world->messages.back().index >= next_index);
            });
            if (!_is_running || _world->is_message_log_closed) break;
            for (const RS_WorldMessage &message : _world->messages) {
                if (message.index >= next_index) messages.push_back(message);
            }
        }
        if (messages.empty()) continue;

        next_index = messages.back().index + 1;
        {
            std::lock_guard lock(_session_mutex);
            for (auto &s : _sessions) {
                if (s->isConnected()) s->sendMessages(messages);
            }
        }
    }
}

void RS_WorldRemoteServer::_acceptOneClient() {
    auto socket = std::make_shared<boost::asio::ip::tcp::socket>(_io_context);
    _acceptor.async_accept(*socket, [this, socket](const boost::system::error_code &error) {
        if (!_is_running) return;
        if (!error) _admitClient(std::move(*socket));
        _acceptOneClient();
    });
}

void RS_WorldRemoteServer::_admitClient(boost::asio::ip::tcp::socket socket) {
    RBigIndex id = _next_session_id++;
    RS_WorldUserDatabase &database = *_world->user_database;
    auto session = std::make_shared<RS_WorldRemoteServerSession>(
        id, std::move(socket), _tls_context.get(), _config, _host_provider, &database
    );
    // A client whose connection, version or account does not check out is simply not admitted.
    try {
        session->init();
        RS_WorldRemoteClientHello hello = session->readHello();
        RSE_WorldSessionScope scope = database.authenticate(hello.username, hello.password) ==
                                              rsc::RSE_SIMULATION_USER_TYPE_ADMINISTRATOR
                                          ? RSE_WORLD_SESSION_SCOPE_FULL
                                          : RSE_WORLD_SESSION_SCOPE_OWNED;
        _waitForAccount(hello.username);
        session->start(_handle, hello.username, scope, [this, id] { _stopAndFreeSession(id); });

        bool is_gone = false;
        {
            std::lock_guard lock(_session_mutex);
            _sessions.push_back(std::move(session));
            is_gone = !_sessions.back()->isConnected();
        }
        RS_LOG(_logger, info, "Client {} was admitted as '{}'.", id, hello.username);

        // The reader may have found the client gone before the session was listed, so it is
        // stopped here instead.
        if (is_gone) _stopAndFreeSession(id);
    } catch (const std::exception &error) {
        RS_LOG(_logger, warn, "Client {} was refused: {}.", id, error.what());
        // Cleanup if an exception occured and session was not stopped.
        if (session) {
            session->stop();
            session->free();
        }
    }
}

void RS_WorldRemoteServer::_waitForAccount(const std::string &user_name) {
    std::unique_lock lock(_session_mutex);
    while (true) {
        // A client that has gone but is not reaped yet is waited for rather than refused, since the
        // step drops it and its cleanup then says the account is free.
        bool is_leaving = false;
        for (auto &s : _sessions) {
            if (s->getUserName() != user_name) continue;
            if (s->isConnected()) {
                RS_THROW(
                    RS_CommunicationException("Account '{}' already has a session", user_name)
                );
            }
            is_leaving = true;
        }
        if (!is_leaving && _closing_users.count(user_name) == 0) return;
        _closing_ready.wait(lock);
    }
}

void RS_WorldRemoteServer::_stopAndFreeSession(RBigIndex session_id) {
    std::shared_ptr<RS_WorldRemoteServerSession> dropped;
    std::string user_name;
    {
        std::lock_guard lock(_session_mutex);
        for (auto it = _sessions.begin(); it != _sessions.end(); ++it) {
            if ((*it)->getId() != session_id) continue;
            dropped = std::move(*it);
            _sessions.erase(it);
            break;
        }
        if (!dropped) return;

        // The account stays taken until its client is freed, so a client connecting under it waits
        // rather than racing the freeze the free runs.
        user_name = dropped->getUserName();
        _closing_users.insert(user_name);
    }

    dropped->stop();
    _cleanup_queue->detachTask([this, user_name, dropped] {
        dropped->free();
        {
            std::lock_guard lock(_session_mutex);
            _closing_users.erase(user_name);
        }
        _closing_ready.notify_all();
    });
}

void RS_WorldRemoteServer::_makeSelfSignedCertificate() {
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
    _tls_context->use_certificate(
        boost::asio::const_buffer(certificate_text, size_t(certificate_size)),
        boost::asio::ssl::context::pem,
        error
    );
    if (error) {
        RS_THROW(
            RS_ExecutionException("Cannot take the endpoint's certificate: {}", error.message())
        );
    }
    _tls_context->use_private_key(
        boost::asio::const_buffer(key_text, size_t(key_size)), boost::asio::ssl::context::pem, error
    );
    if (error) {
        RS_THROW(RS_ExecutionException("Cannot take the endpoint's key: {}", error.message()));
    }
}

}  // namespace rise
