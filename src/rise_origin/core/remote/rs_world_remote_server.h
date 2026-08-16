// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_REMOTE_SERVER_H
#define RS_WORLD_REMOTE_SERVER_H

#include <atomic>
#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/ssl.hpp>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

#include "../rs_world.h"
#include "rise_origin/core/rs_world_controller.h"
#include "rise_origin/core/rs_world_handle.h"
#include "rise_origin/rsc/rsc_simulation.h"
#include "rise_origin/utils/concurrency/rs_thread_queue.h"
#include "rise_origin/utils/data/rs_bytes.h"
#include "rise_origin/utils/rs_def.h"
#include "rise_origin/utils/rs_logging.h"
#include "rs_world_remote_server_session.h"

namespace rise {

class RS_MemoryProvider;

/**
 * @brief Serves every connected client the controllers it owns, and reads their control back.
 */
class RS_WorldRemoteServer {
   public:
    RS_WorldRemoteServer(const rsc::RSC_SimulationRemote &config, RS_MemoryProvider *host_provider);

    RS_WorldRemoteServer(const RS_WorldRemoteServer &) = delete;
    RS_WorldRemoteServer &operator=(const RS_WorldRemoteServer &) = delete;

    /**
     * @brief Takes the logger and the encryption the endpoint holds for its whole life.
     * @throws RS_InvalidArgumentException when the certificate or the key cannot be read.
     */
    void init();

    /**
     * @brief Binds the endpoint and starts accepting clients.
     * @throws RS_InvalidArgumentException when the bind address or the port cannot be taken.
     */
    void start(std::shared_ptr<RS_World> world);

    /**
     * @brief Closes the endpoint and every client connection, leaving the threads to leave.
     * @throws Nothing.
     */
    void stop();

    /**
     * @brief Joins the threads, then gives up the clients, the encryption and the world served.
     * @throws Nothing.
     */
    void free();

    /**
     * @brief Sends this step to every client, then reads their control back.
     */
    void exchange(RBigFloat time, std::vector<RS_WorldController> &controllers);

    /**
     * @brief Returns how many clients are connected.
     */
    [[nodiscard]] RSize getClientNum() const;

   private:
    /// Logger, only made when a root logger exists.
    std::shared_ptr<logging::logger> _logger;

    /// Endpoint settings.
    rsc::RSC_SimulationRemote _config;

    /// Memory provider every session draws from.
    RS_MemoryProvider *_host_provider = nullptr;

    /// The running world, read directly so a watcher can wait on what it holds.
    std::shared_ptr<RS_World> _world;

    /// The raw world ehandle very session takes its own scoped view of.
    std::shared_ptr<RS_WorldHandle> _handle;

    /// Whether the endpoint is accepting.
    std::atomic<bool> _is_running{false};

    /// Runs the acceptor.
    boost::asio::io_context _io_context;

    /// Listens for clients.
    boost::asio::ip::tcp::acceptor _acceptor;

    /// Encrypts every connection, only built when the endpoint runs TLS.
    std::unique_ptr<boost::asio::ssl::context> _tls_context;

    /// Accepts clients.
    std::thread _accept_thread;

    /// Watches the world status and tells every session what it reached.
    std::thread _status_thread;

    /// Watches the world log and tells every session what it recorded.
    std::thread _message_thread;

    /// Frees the clients that have gone, so no join ever runs on the world's own thread.
    std::unique_ptr<RS_ThreadQueue> _cleanup_queue;

    /// Connected clients.
    std::vector<std::shared_ptr<RS_WorldRemoteServerSession>> _sessions;

    /// Guards the connected clients and the accounts still being given up.
    mutable std::mutex _session_mutex;

    /// Accounts whose client has gone but is not freed yet, so the next one waits for it.
    std::unordered_set<std::string> _closing_users;

    /// Wakes a waiting client once the account it connects under is free.
    std::condition_variable _closing_ready;

    /// Id of the next client to connect.
    RBigIndex _next_session_id = 0;

    /**
     * @brief Runs the acceptor until the endpoint stops.
     */
    void _acceptThreadFunc();

    /**
     * @brief Sends every session each status the world reaches, until it ends.
     */
    void _statusThreadFunc();

    /**
     * @brief Sends every session each message the world logs, until it ends.
     */
    void _messageThreadFunc();

    /**
     * @brief Waits for one client, and asks for the next once it has it.
     */
    void _acceptOneClient();

    /**
     * @brief Runs the handshake of one client and admits it, or refuses it.
     */
    void _admitClient(boost::asio::ip::tcp::socket socket);

    /**
     * @brief Waits until the account is free to connect under.
     * @details An account holds one session at a time, and it holds it until its cleanup ends,
     * since a new client would otherwise unfreeze what the outgoing one is about to freeze.
     * @throws RS_CommunicationException when a client is connected under that account already.
     */
    void _waitForAccount(const std::string &user_name);

    /**
     * @brief Stops and frees one session.
     */
    void _stopAndFreeSession(RBigIndex session_id);

    /**
     * @brief Generate an in memory self-signed certificate when no certificate is supplied.
     * @note It only encrypts the connection, it does not protect against a man in the middle.
     * @throws RS_ExecutionException when the key or the certificate cannot be made.
     */
    void _makeSelfSignedCertificate();
};

}  // namespace rise

#endif  // RS_WORLD_REMOTE_SERVER_H
