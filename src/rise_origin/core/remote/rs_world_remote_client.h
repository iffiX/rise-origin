// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_REMOTE_CLIENT_H
#define RS_WORLD_REMOTE_CLIENT_H

#include <atomic>
#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/ssl.hpp>
#include <condition_variable>
#include <deque>
#include <future>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "rise_origin/core/rs_world_controller.h"
#include "rise_origin/core/rs_world_handle.h"
#include "rise_origin/utils/concurrency/rs_thread_queue.h"
#include "rise_origin/utils/data/rs_bytes.h"
#include "rise_origin/utils/memory/rs_nd_memory.h"
#include "rise_origin/utils/rs_def.h"
#include "rise_origin/utils/rs_logging.h"
#include "rs_remote_control_codec.h"
#include "rs_world_remote_data.h"

namespace rise {

class RS_MemoryProvider;

/**
 * @brief Takes one world's controllers from a remote server, and sends their control back.
 */
class RS_WorldRemoteClient {
   public:
    explicit RS_WorldRemoteClient(RS_MemoryProvider *host_provider);

    RS_WorldRemoteClient(const RS_WorldRemoteClient &) = delete;
    RS_WorldRemoteClient &operator=(const RS_WorldRemoteClient &) = delete;

    /**
     * @brief Takes the logger and the buffers the client holds for its whole life.
     * @throws Nothing.
     */
    void init();

    /**
     * @brief Dials the server, runs the handshake, and starts reading.
     * @throws RS_InvalidArgumentException when the url is not rise_origin://address:port.
     * @throws RS_CommunicationException when the client is already connected, when the server
     * cannot be reached, when the handshake fails, and when the server runs a version this client
     *         cannot talk to. The connection is closed again on every one of them.
     */
    void connect(
        const std::string &url,
        const std::string &username,
        const std::string &password,
        RFloat server_timeout_seconds
    );

    /**
     * @brief Closes the connection, leaving the reader and the writer to leave on their own.
     * @throws Nothing.
     */
    void disconnect();

    /**
     * @brief Joins the reader and the writer, then gives every buffer back to the provider.
     * @throws Nothing.
     */
    void free();

    /**
     * @brief Returns whether the server is still connected.
     */
    [[nodiscard]] bool isConnected() const;

    /**
     * @brief Returns the session id the server gave.
     */
    [[nodiscard]] RBigIndex getSessionId() const;

    /**
     * @brief Returns why the last step or handle call did not work, empty when one has not failed.
     */
    [[nodiscard]] std::string getError() const;

    /**
     * @brief Returns the status the world last reported.
     */
    [[nodiscard]] RSE_WorldStatus getWorldStatus() const;

    /**
     * @brief Blocks until the world reports a status other than last_status, and returns it.
     */
    RSE_WorldStatus waitForWorldStatusChange(RSE_WorldStatus last_status);

    /**
     * @brief Returns the messages the world logged, in the shape the handle asks for.
     */
    [[nodiscard]] std::vector<RS_WorldMessage> getWorldMessages(
        RSize max_count,
        RBigIndex oldest_index,
        RBigIndex newest_index,
        RSE_WorldMessageLevel level
    ) const;

    /**
     * @brief Returns the place of the newest message, or RS_NULL_BIG_INDEX when none arrived.
     */
    [[nodiscard]] RBigIndex getNewestWorldMessageIndex() const;

    /**
     * @brief Returns the place of the oldest message held, or RS_NULL_BIG_INDEX when none arrived.
     */
    [[nodiscard]] RBigIndex getOldestWorldMessageIndex() const;

    /**
     * @brief Returns the entries the mirrored log retains.
     */
    [[nodiscard]] RSize getWorldMessageBufferSize() const;

    /**
     * @brief Sets the entries the mirrored log retains.
     */
    void setWorldMessageBufferSize(RSize max_messages);

    /**
     * @brief Blocks until a message at severity level or above arrives, and returns it.
     */
    RS_WorldMessage waitForWorldMessage(RSE_WorldMessageLevel level);

    /**
     * @brief Sends the signals now in the controllers, then takes the next step into them, and
     *        returns whether a step arrived.
     */
    bool exchange(RBigFloat &time, std::vector<RS_WorldController> &controllers);

    /**
     * @brief Calls one method on the world handle and waits for its answer.
     */
    void
    callHandle(const RS_WorldRemoteHandleRequest &request, RS_WorldRemoteHandleResponse &response);

    /**
     * @brief Calls one command on the world handle and returns the task that finishes with it.
     */
    RS_WorldTask callHandleTask(const RS_WorldRemoteHandleRequest &request);

   private:
    /// Logger, only made when a root logger exists.
    std::shared_ptr<logging::logger> _logger;

    /// Memory provider the codec draws from.
    RS_MemoryProvider *_host_provider = nullptr;

    /// Server timeout in seconds.
    RFloat _server_timeout_seconds = 0;

    /// Session id the server gave.
    RBigIndex _session_id = 0;

    /// Status the world last reported, mirrored so the state calls need no round trip.
    RSE_WorldStatus _world_status = RSE_WORLD_UNINITIALIZED;

    /// Guards the mirrored status.
    mutable std::mutex _status_mutex;

    /// Wakes a status waiter when the world reports a new one.
    std::condition_variable _status_ready;

    /// Mirror of the world's log, oldest first, bounded by the capacity below.
    std::deque<RS_WorldMessage> _message;

    /// Entries the mirrored log retains.
    RSize _message_capacity = 0;

    /// Guards the mirrored log.
    mutable std::mutex _message_mutex;

    /// Wakes a message waiter when the world logs a new one.
    std::condition_variable _message_ready;

    /// Whether the server is still connected.
    std::atomic<bool> _is_connected{false};

    /// Why the last step or handle call did not work.
    std::string _error;

    /// Guards the reason.
    mutable std::mutex _error_mutex;

    /// Runs the connection.
    boost::asio::io_context _io_context;

    /// Plain connection, used when the server runs no TLS.
    boost::asio::ip::tcp::socket _socket;

    /// Encrypted connection, used when the server runs TLS.
    std::unique_ptr<boost::asio::ssl::context> _tls_context;

    /// Encrypted stream over the connection.
    std::unique_ptr<boost::asio::ssl::stream<boost::asio::ip::tcp::socket &>> _tls_stream;

    /// Codec built from the settings the handshake delivered.
    std::unique_ptr<RS_RemoteControlCodec> _codec;

    /// Reads frames from the server.
    std::thread _read_thread;

    /// Writes frames to the server, one task per frame.
    std::unique_ptr<RS_ThreadQueue> _write_queue;

    /// Latest step pack from the server.
    RS_NdMemory<RByte> _recv_pack;

    /// Whether the step pack has arrived and not been read yet.
    bool _has_recv_pack = false;

    /// Guards the step pack.
    mutable std::mutex _recv_mutex;

    /// Wakes the step when the pack arrives.
    std::condition_variable _recv_ready;

    /// Answers of the handle calls still waiting, keyed by their request id.
    std::unordered_map<RBigIndex, RS_WorldRemoteHandleResponse> _pending_response;

    /// Commands still waiting for their answer, keyed by their request id.
    std::unordered_map<RBigIndex, std::promise<RS_WorldTaskData>> _pending_task;

    /// Guards the waiting handle calls.
    std::mutex _pending_mutex;

    /// Wakes a handle call when its answer arrives.
    std::condition_variable _pending_ready;

    /// Whether this client opened a modification transaction.
    bool _is_transaction_open = false;

    /// Id of the next handle call.
    std::atomic<RBigIndex> _next_request_id{1};

    /**
     * @brief Reads one frame and acts on it, a step pack into the slot and a handle answer into
     *        the waiting calls.
     */
    void _readThreadFunc();

    /**
     * @brief Closes the connection, whatever state it is in.
     */
    void _closeSocket();

    /**
     * @brief Writes down why the last step or handle call did not work.
     */
    void _setError(const std::string &error);

    /**
     * @brief Reads one frame, blocking until it arrives, and returns whether it did.
     */
    bool _readMessage(RS_WorldRemoteMessageHeader &header, RS_NdMemory<RByte> &payload);

    /**
     * @brief Writes one frame, blocking until it is sent, and returns whether it was.
     */
    bool
    _writeMessage(RSE_WorldRemoteMessageType type, RBigIndex request_id, const RS_Bytes &payload);

    /**
     * @brief Gives one frame to the writer, which ends the connection when it cannot be sent.
     */
    void
    _queueWriteMessage(RSE_WorldRemoteMessageType type, RBigIndex request_id, RS_Bytes payload);

    /**
     * @brief Reads the address, the port and whether to secure the connection out of a url.
     * @details A "rise_origin://address:port" url is a plain connection, and a
     * "rise_origin_tls://address:port" one is secured.
     */
    static void
    _readUrl(const std::string &url, std::string &address, std::string &port, bool &is_tls_enabled);

    /**
     * @brief Reads one message of the world's log as the handle returns it.
     */
    static RS_WorldMessage _getWorldMessage(const RS_WorldRemoteHandleMessage &data);
};

}  // namespace rise

#endif  // RS_WORLD_REMOTE_CLIENT_H
