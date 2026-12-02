// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_REMOTE_SERVER_H
#define RS_WORLD_REMOTE_SERVER_H

#include <atomic>
#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/ssl.hpp>
#include <deque>
#include <functional>
#include <list>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#include "rise_origin/core/common/rs_world_message_log.h"
#include "rise_origin/core/common/rs_world_module.h"
#include "rise_origin/core/rs_world_controller.h"
#include "rise_origin/core/rs_world_handle.h"
#include "rise_origin/core/supervisor/rs_world_supervisor.h"
#include "rise_origin/rsc/rs_rsc_archive.h"
#include "rise_origin/rsc/rsc_simulation.h"
#include "rise_origin/utils/concurrency/rs_thread_pool.h"
#include "rise_origin/utils/concurrency/rs_thread_queue.h"
#include "rise_origin/utils/data/rs_bytes.h"
#include "rise_origin/utils/rs_def.h"
#include "rise_origin/utils/rs_logging.h"
#include "rise_origin/utils/serialization/rs_fast_serialization.h"
#include "rs_world_remote_data.h"
#include "rs_world_remote_server_session.h"

namespace rise {

class RS_MemoryProvider;
class RS_WorldWorker;

/**
 * @brief Serves every connected client the controllers it owns, and reads their control back.
 * @note The server owns every thread of the endpoint. A session owns none, so each member below
 * says which thread runs it.
 */
class RS_WorldRemoteServer : public RS_WorldModule<RS_WorldRemoteServer> {
   public:
    RS_WorldRemoteServer() = default;

    RS_WorldRemoteServer(const RS_WorldRemoteServer &) = delete;
    RS_WorldRemoteServer &operator=(const RS_WorldRemoteServer &) = delete;

    /*****************************************************************
     * Life methods
     *****************************************************************/
    /**
     * @brief Takes the settings, the provider, the logger, the encryption, the io loops, the pool
     *        and the queues.
     * @throws RS_InvalidArgumentException when the certificate or the key cannot be read.
     */
    void init(const rsc::RSC_SimulationRemote &config, RS_MemoryProvider *host_provider);

    /**
     * @brief Binds the endpoint, takes the supervisor, registers with it for the world's status
     *        and messages, and starts every thread.
     * @param supervisor Admits each client as a user.
     * @throws RS_InvalidArgumentException when the bind address or the port cannot be taken.
     */
    void start(RS_WorldModuleWeakReference<RS_WorldSupervisor> supervisor);

    /**
     * @brief Stops accepting, closes every connection, stops every session, and resets the
     *        supervisor reference.
     */
    void stop();

    /**
     * @brief Joins every thread, stops the queues, and frees the sessions.
     */
    void free();

    /*****************************************************************
     * Identity methods
     *****************************************************************/
    /**
     * @brief Returns how many clients are connected.
     */
    [[nodiscard]] RSize getClientNum() const;

    /**
     * @brief Returns the id the supervisor knows this server by, once registered.
     */
    [[nodiscard]] RIndex getServerId() const;

    /*****************************************************************
     * Session methods
     *****************************************************************/
    /**
     * @brief Runs one task on the control pool.
     */
    void submitControlTask(std::function<void()> task);

    /**
     * @brief Runs one handle call on the handle execution queue.
     */
    void submitHandleRequest(
        RBigIndex session_id,
        RBigIndex request_id,
        const RS_WorldRemoteHandleParsedRequest &request
    );

    /**
     * @brief Runs one transaction on the handle execution queue, and answers its end with it.
     */
    void submitHandleTransaction(
        RBigIndex session_id,
        RBigIndex request_id,
        std::deque<std::pair<RBigIndex, RS_WorldRemoteHandleParsedRequest>> transaction_requests
    );

    /**
     * @brief Answers one handle call the session settled itself, an empty error meaning it went
     *        through. An error is sent as a refusal with RSE_WORLD_TASK_FAIL_EXECUTION.
     */
    void answerHandleRequest(RBigIndex session_id, RBigIndex request_id, const std::string &error);

    /**
     * @brief Answers one read with a refusal for a name that is not there, the way a staged name
     *        reads.
     */
    void answerHandleRequestAbsent(
        RBigIndex session_id,
        RBigIndex request_id,
        const RS_WorldRemoteHandleParsedRequest &request
    );

    /**
     * @brief Tells the io thread of one client that a pack can go out.
     */
    void notifySendPackReady(RBigIndex session_id);

    /**
     * @brief Returns whether a call changes the world, so an open transaction holds it.
     */
    static bool isHandleRequestWorldChangingCommand(const std::string &method);

    /**
     * @brief Returns the characterization a call names, empty when it names none.
     */
    static std::string getHandleRequestRSCName(const RS_WorldRemoteHandleParsedRequest &request);

    /*****************************************************************
     * Control actions
     *****************************************************************/
    /**
     * @brief Sends this step to every client, reads their control back and delivers the signals
     *        to the worker.
     * @details This is the only member a worker reaches, and it touches control alone. No handle
     * call, no answer and no admission runs here.
     */
    void reportControllers(
        RBigFloat time,
        std::vector<RS_WorldController> controllers,
        RS_WorldModuleWeakReference<RS_WorldWorker> worker
    );

    /*****************************************************************
     * Delivery actions
     *****************************************************************/
    /**
     * @brief Appends the messages to this server's log, then sends every client the messages of
     *        the log it has not been sent yet.
     */
    void deliverMessages(const std::vector<RS_WorldMessage> &messages);

    /**
     * @brief Sends the status to every client.
     */
    void deliverWorldStatus(RSE_WorldStatus status, const std::string &status_info);

    /**
     * @brief Sends the world's info to every client.
     */
    void deliverWorldInfo(const std::unordered_map<std::string, std::string> &info);

    /**
     * @brief Answers the tasks of the named user's transaction through its session.
     */
    void
    deliverTransactionResult(const std::string &user_name, const RS_WorldTransactionResult &result);

   private:
    /*****************************************************************
     * State
     *****************************************************************/
    /**
     * @brief One frame going out, and whatever holds its bytes until it has gone.
     * @note A small frame owns its payload, while a step's pack is shared with the session that
     * packed it rather than copied out of it, so exactly one of the two is set.
     */
    struct IOFrame {
        /// Head sent before the payload.
        RS_WorldRemoteMessageHeader header;

        /// Bytes of a small frame.
        RS_Bytes payload;

        /// Bytes of a step's pack, shared with the session that packed it.
        RS_NdMemory<RByte> pack;

        /// Place of the pack in its session, RS_NULL_INDEX when this is a small frame.
        RIndex pack_index = RS_NULL_INDEX;

        /**
         * @brief Returns the bytes to write, from whichever of the two holds them.
         */
        [[nodiscard]] RS_BytesView toView() const {
            if (pack_index == RS_NULL_INDEX) return payload.toView();
            return RS_BytesView(pack.toMemoryPtr().as<RByte>(), pack.size());
        }
    };

    /**
     * @brief One socket and everything read or written over it.
     * @note Only the io thread of its own loop touches this, so it holds no lock.
     */
    struct IOConnection {
        /// Place of the io loop that owns it.
        RIndex io_index = RS_NULL_INDEX;

        /// Plain connection, used when the endpoint runs no tls.
        std::unique_ptr<boost::asio::ip::tcp::socket> socket;

        /// Encrypted connection, used when the endpoint runs tls.
        std::unique_ptr<boost::asio::ssl::stream<boost::asio::ip::tcp::socket &>> tls_stream;

        /// Session this connection serves, empty until the client is admitted.
        std::shared_ptr<RS_WorldRemoteServerSession> session;

        /// Index in the server's message log of the next message to send.
        RBigIndex next_message_index = 0;

        /// Frame being read, its payload grown and reused. It carries no pack.
        IOFrame reading;

        /// Frames waiting to go out, in the order they were queued.
        std::deque<IOFrame> frames;

        /// Frame being written, kept whole until the write it belongs to is done.
        IOFrame sending;

        /// Whether a write is running, so a connection only ever has one.
        bool is_writing = false;

        /// Whether the connection is closed, so it is closed once.
        bool is_closed = false;

        /// Whether the hello is with the admit queue, which is when reading pauses.
        bool is_admitting = false;

        /// When a frame last arrived, counted from the accept. It covers two clients: one that is
        /// accepted and never says hello, and one that has a session and stops answering.
        RBigIndex last_alive_time = 0;

        /// When a frame last went out, so a heartbeat is only sent over a quiet connection.
        RBigIndex last_send_time = 0;
    };

    /**
     * @brief One io thread and everything that thread alone owns.
     */
    struct IOLoop {
        /// Asio io context, its epoll set and its handler queue.
        boost::asio::io_context context;

        /// The one thread inside context.run().
        std::thread thread;

        /// Connections this thread serves, held by pointer so a handler outlives a drop.
        std::list<std::shared_ptr<IOConnection>> connections;
    };

    /**
     * @brief One admitted client, and the io thread its bytes travel on.
     */
    struct SessionEntry {
        /// The session itself.
        std::shared_ptr<RS_WorldRemoteServerSession> session;

        /// Place of the io loop that carries its bytes.
        RIndex io_index = RS_NULL_INDEX;
    };

    /**
     * @brief One world task still running, and the call it answers.
     */
    struct HandleWorldTask {
        /// Session that made the call.
        std::shared_ptr<RS_WorldRemoteServerSession> session;

        /// Call this world task answers.
        RBigIndex request_id = 0;

        /// Future of the world task's result.
        std::shared_future<RS_WorldTaskData> future;
    };

    /// Logger, only made when a root logger exists.
    std::shared_ptr<logging::logger> _logger;

    /// Endpoint settings.
    rsc::RSC_SimulationRemote _config;

    /// Memory provider every session draws from.
    RS_MemoryProvider *_host_provider = nullptr;

    /// Admits each client as a user and runs every call a session makes under the user's name.
    RS_WorldModuleWeakReference<RS_WorldSupervisor> _supervisor;

    /// Id the supervisor gave this server when it registered.
    RIndex _server_id = RS_NULL_INDEX;

    /// Whether the endpoint is serving.
    std::atomic<bool> _is_running{false};

    /// Io loops, one per io thread.
    std::vector<std::unique_ptr<IOLoop>> _io_loops;

    /// Listens for clients, on the first io loop.
    std::unique_ptr<boost::asio::ip::tcp::acceptor> _io_acceptor;

    /// Encrypts every connection, only built when the endpoint runs tls.
    std::unique_ptr<boost::asio::ssl::context> _io_tls_context;

    /// Encodes and decodes the packs of a step, one task per session per step.
    std::unique_ptr<RS_ThreadPool> _control_pool;

    /// Runs the handle calls of every client, in the order they arrived.
    std::unique_ptr<RS_ThreadQueue> _handle_execution_queue;

    /// Waits for the world tasks the clients started, records the names, and answers them.
    std::unique_ptr<RS_ThreadQueue> _handle_world_task_queue;

    /// The world's messages as delivered to this server, which every connection is sent from.
    RS_WorldMessageLog _message_log;

    /// Connected clients, and the io loop each of them is served by.
    std::vector<SessionEntry> _sessions;

    /// Guards the connected clients.
    mutable std::mutex _session_mutex;

    /// Id of the next client to connect.
    RBigIndex _session_next_id = 0;

    /// Admits the clients the io threads read a hello from.
    std::unique_ptr<RS_ThreadQueue> _session_admit_queue;

    /// Frees the sessions that were stopped, so no free ever runs on the world's own thread.
    std::unique_ptr<RS_ThreadQueue> _session_cleanup_queue;

    /// Sends the heartbeats that are due and stops the clients that went silent.
    std::thread _session_check_thread;

    /*****************************************************************
     * IO
     *****************************************************************/
    /**
     * @brief Runs one io loop until the endpoint stops.
     */
    void _ioLoopThreadFunc(RIndex io_index);

    /**
     * @brief Takes one client into the io loop that will own it, and asks for the next.
     */
    void _ioAcceptOneClient();

    /**
     * @brief Lists one connection on its own io thread, and starts reading or securing it.
     */
    void _ioStartConnection(const std::shared_ptr<IOConnection> &io_connection);

    /**
     * @brief Secures one connection, and starts reading it once it is.
     */
    void _ioStartTls(const std::shared_ptr<IOConnection> &io_connection);

    /**
     * @brief Sends the heartbeats due on one io loop, and drops the connections that went silent.
     */
    void _ioCheckConnections(RIndex io_index);

    /**
     * @brief Reads one frame, its head and then its payload under the size cap.
     */
    void _ioReadOneFrame(const std::shared_ptr<IOConnection> &io_connection);

    /**
     * @brief Writes the next frame waiting, or the session's pack when none is.
     */
    void _ioWriteOneFrame(const std::shared_ptr<IOConnection> &io_connection);

    /**
     * @brief Writes down that the client was heard from, then acts on the frame by its kind.
     */
    void _ioDispatchFrame(const std::shared_ptr<IOConnection> &io_connection);

    /**
     * @brief Puts one frame in a connection's outgoing list, and starts the writing when it is
     *        idle.
     */
    void _ioQueueFrame(
        const std::shared_ptr<IOConnection> &io_connection,
        RSE_WorldRemoteMessageType type,
        RBigIndex request_id,
        RS_Bytes payload
    );

    /**
     * @brief Queues every message of the server's log that the connection has not sent yet.
     */
    void _ioQueueMessages(const std::shared_ptr<IOConnection> &io_connection);

    /**
     * @brief Closes the socket and stops the session it served.
     */
    void _ioDropConnection(const std::shared_ptr<IOConnection> &io_connection);

    /**
     * @brief Runs the body on the io thread of one client, once it has found its connection.
     * @note Everything outside that thread reaches a connection this way, so a connection dropped
     * in the meantime is simply not found.
     */
    void _ioPostToSession(
        RBigIndex session_id,
        std::function<void(const std::shared_ptr<IOConnection> &)> body
    );

    /**
     * @brief Generate an in memory self-signed certificate when no certificate is supplied.
     * @note It only adds in encryption but no protection against man-in-middle attack.
     * @throws RS_ExecutionException when the key or the certificate cannot be made.
     */
    void _ioMakeSelfSignedCertificate();

    /*****************************************************************
     * Handle
     *****************************************************************/
    /**
     * @brief Checks the scope, runs one call on the world handle, and answers it or starts a
     *        command.
     */
    void _handleRunRequest(
        const std::shared_ptr<RS_WorldRemoteServerSession> &session,
        RBigIndex request_id,
        const RS_WorldRemoteHandleParsedRequest &request
    );

    /**
     * @brief Runs every call a transaction holds between one begin and one end, then answers the
     *        end.
     */
    void _handleRunTransaction(
        const std::shared_ptr<RS_WorldRemoteServerSession> &session,
        RBigIndex request_id,
        const std::deque<std::pair<RBigIndex, RS_WorldRemoteHandleParsedRequest>>
            &transaction_requests
    );

    /**
     * @brief Waits for one world task and answers the call with its result.
     */
    void _handleQueueWorldTask(
        const std::shared_ptr<RS_WorldRemoteServerSession> &session,
        RBigIndex request_id,
        std::shared_future<RS_WorldTaskData> future
    );

    /**
     * @brief Sends one answer to the client that asked.
     */
    void _handleQueueResponse(
        RBigIndex session_id,
        RBigIndex request_id,
        RS_WorldRemoteHandleResponse &response
    );

    /**
     * @brief Reads one call's argument.
     * @throws RS_SerializationException when the bytes do not hold what the method takes.
     */
    static RS_WorldRemoteHandleParsedRequest _handleParseRequest(
        const RS_WorldRemoteHandleRequest &request
    );

    /*****************************************************************
     * Session
     *****************************************************************/
    /**
     * @brief Sends the heartbeats that are due and stops the clients that went silent.
     */
    void _sessionCheckThreadFunc();

    /**
     * @brief Checks the version and the account, builds the session, and answers the hello.
     */
    void _sessionAdmit(
        RIndex io_index,
        const std::shared_ptr<IOConnection> &io_connection,
        RS_WorldRemoteClientHello hello
    );

    /**
     * @brief Answers a hello that cannot be admitted, then drops the connection.
     */
    void
    _sessionRefuse(const std::shared_ptr<IOConnection> &io_connection, const std::string &error);

    /**
     * @brief Stops one session and gives it to the cleanup queue, doing nothing when it has
     *        already stopped.
     */
    void _sessionStop(RBigIndex session_id);

    /**
     * @brief Frees the session, then takes it out of the list. The session releases its user in
     *        free.
     */
    void _sessionFree(const std::shared_ptr<RS_WorldRemoteServerSession> &session);

    /**
     * @brief Returns the session of one client, or an empty pointer when it has gone.
     */
    [[nodiscard]] std::shared_ptr<RS_WorldRemoteServerSession> _sessionFind(
        RBigIndex session_id
    ) const;

    /*****************************************************************
     * Utilities
     *****************************************************************/
    /**
     * @brief Writes one message of the world's log as it travels.
     */
    static RS_WorldRemoteHandleMessage _getMessageData(const RS_WorldMessage &message);

    /**
     * @brief Writes the world's info as the payload of an info frame.
     */
    static RS_Bytes _getInfoBytes(const std::unordered_map<std::string, std::string> &info);

    /**
     * @brief Returns the steady clock reading frames are timed against, in nanoseconds.
     */
    static RBigIndex _getNowTime();

    /**
     * @brief Reads the name a variant of characterizations carries.
     */
    template <typename Variant>
    static std::string _getRSCName(const Variant &variant) {
        return variant.visit([](const auto &held) -> std::string { return held.name; });
    }

    /**
     * @brief Reads a variant of characterizations out of an argument's bytes.
     */
    template <typename Variant>
    static Variant _getRSCArgument(const RS_Bytes &bytes) {
        Variant variant;
        rsc::RS_RSCArchive::fromBytesVariant(
            _getArgument<RS_WorldRemoteHandleRSCArgument>(bytes).rsc.toView(), variant
        );
        return variant;
    }

    /**
     * @brief Reads an argument out of its bytes.
     */
    template <typename Argument>
    static Argument _getArgument(const RS_Bytes &bytes) {
        Argument argument;
        RS_FastDeserializer deserializer;
        deserializer.setData(bytes.toView());
        deserializer("argument", argument);
        return argument;
    }

    /**
     * @brief Writes a result to its bytes.
     */
    template <typename Result>
    static RS_Bytes _getResultBytes(Result &result) {
        RS_Bytes bytes;
        RS_FastSerializer serializer{RS_FastSerializationContainer(bytes)};
        serializer("result", result);
        return bytes;
    }
};

}  // namespace rise

#endif  // RS_WORLD_REMOTE_SERVER_H
