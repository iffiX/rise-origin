// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_REMOTE_CLIENT_H
#define RS_WORLD_REMOTE_CLIENT_H

#include <atomic>
#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/ssl.hpp>
#include <boost/asio/steady_timer.hpp>
#include <condition_variable>
#include <deque>
#include <future>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "rise_origin/core/common/rs_world_status_receiver.h"
#include "rise_origin/core/rs_world_controller.h"
#include "rise_origin/core/rs_world_handle.h"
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

    /*****************************************************************
     * Life and identity
     *****************************************************************/
    /**
     * @brief Takes the logger and the buffers the client holds for its whole life.
     */
    void init();

    /**
     * @brief Dials the server, runs the handshake, and starts reading.
     * @throws RS_InvalidArgumentException when the url is not rise_origin://address:port.
     * @throws RS_CommunicationException when the client is already connected, when the server
     * cannot be reached, when the handshake fails, when the account is refused, and when the server
     * runs a version this client cannot talk to. The connection is closed again on every one of
     * them.
     */
    void connect(const std::string &url, const std::string &username, const std::string &password);

    /**
     * @brief Closes the connection, leaving the io thread to leave on its own.
     */
    void disconnect();

    /**
     * @brief Joins the io thread, then gives every buffer back to the provider.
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
     * @brief Returns the name of the world, as the server gave it in the handshake.
     */
    [[nodiscard]] const std::string &getWorldName() const;

    /**
     * @brief Returns the receiver of the world's status and info, which also tells whether the
     *        handle over this client is still valid.
     */
    [[nodiscard]] const std::shared_ptr<RS_WorldStatusReceiver> &getStatusReceiver() const;

    /*****************************************************************
     * Control, called by the callback thread
     *****************************************************************/
    /**
     * @brief Sends the signals now in the controllers, then takes the next step into them, and
     *        returns whether a step arrived.
     */
    bool exchange(RBigFloat &time, std::vector<RS_WorldController> &controllers);

    /*****************************************************************
     * Handle calls, called by whoever holds the handle
     *****************************************************************/
    /**
     * @brief Calls one method on the world handle and waits for its answer.
     * @throws RS_ClosedException when the answer can never arrive because the world ended or the
     *         client was disconnected.
     * @throws RS_CommunicationException when the answer can never arrive because the connection
     *         failed.
     */
    void
    callHandle(const RS_WorldRemoteHandleRequest &request, RS_WorldRemoteHandleResponse &response);

    /**
     * @brief Calls one method on the world handle and returns the future of its result, read out
     *        of the answer by the method's name.
     */
    std::shared_future<RS_WorldTaskData> callHandleTask(const RS_WorldRemoteHandleRequest &request);

    /*****************************************************************
     * World messages, mirrored from the server
     *****************************************************************/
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
     * @brief Blocks until a message at severity level or above arrives, and returns it. Returns a
     *        message with index RS_NULL_BIG_INDEX when the handle stopped being valid first.
     */
    RS_WorldMessage waitForWorldMessage(RSE_WorldMessageLevel level);

   private:
    /*****************************************************************
     * State
     *****************************************************************/
    /**
     * @brief One handle call still waiting for its answer.
     */
    struct PendingTask {
        /// Handle method that was called, which says how the answer is read.
        std::string method;

        /// Promise of the call's result.
        std::promise<RS_WorldTaskData> promise;
    };

    /**
     * @brief What one pack is doing.
     */
    enum class PackState { FREE, FILLING, READY, TAKEN };

    /**
     * @brief One pack of bytes and what it is doing.
     */
    struct Pack {
        /// The bytes.
        RS_NdMemory<RByte> memory;

        /// What the pack is doing.
        PackState state = PackState::FREE;

        /// When the pack last became ready, so the two can be told apart by age.
        RBigIndex ready_order = 0;
    };

    /**
     * @brief One frame going out, and the bytes it holds until it has gone.
     */
    struct IOFrame {
        /// Head sent before the payload.
        RS_WorldRemoteMessageHeader header;

        /// Bytes of the frame.
        RS_Bytes payload;

        /// Place of the pack a step is read into, RS_NULL_INDEX for every other frame.
        RIndex pack_index = RS_NULL_INDEX;
    };

    //----------------------------------------------------------------
    // Life and identity
    //----------------------------------------------------------------
    /// Logger, only made when a root logger exists.
    std::shared_ptr<logging::logger> _logger;

    /// Memory provider every buffer draws from.
    RS_MemoryProvider *_host_provider = nullptr;

    /// Session id the server gave.
    RBigIndex _session_id = 0;

    /// Name of the world, from the handshake.
    std::string _world_name;

    /// The world's status and info as the server last sent them, shared with the handle.
    std::shared_ptr<RS_WorldStatusReceiver> _status_receiver;

    /// Whether the server is still connected.
    std::atomic<bool> _is_connected{false};

    /// Whether the connection has already been closed, so it is closed once.
    std::atomic<bool> _is_disconnected{false};

    //----------------------------------------------------------------
    // io, touched by the io thread alone
    //----------------------------------------------------------------
    /// Runs the connection, and every read, write and timer on it.
    boost::asio::io_context _io_context;

    /// The one thread inside _io_context.run().
    std::thread _io_thread;

    /// Plain connection, used when the server runs no tls.
    boost::asio::ip::tcp::socket _socket;

    /// Encryption settings, only made when the server runs tls.
    std::unique_ptr<boost::asio::ssl::context> _tls_context;

    /// Encrypted connection, used when the server runs tls.
    std::unique_ptr<boost::asio::ssl::stream<boost::asio::ip::tcp::socket &>> _tls_stream;

    /// Ticks on the heartbeat interval to send one and to check the server is still there.
    boost::asio::steady_timer _heartbeat_timer;

    /// How long a quiet connection waits before it sends a heartbeat, from the handshake.
    RFloat _heartbeat_interval_seconds = 0;

    /// How long without a frame before the server is declared gone, from the handshake.
    RFloat _heartbeat_timeout_seconds = 0;

    /// When a frame last arrived, in nanoseconds.
    RBigIndex _last_alive_time = 0;

    /// When a frame last went out, so a heartbeat is only sent when quiet, in nanoseconds.
    RBigIndex _last_send_time = 0;

    /// Frame being read, its payload grown and reused.
    IOFrame _reading;

    /// Frames waiting to go out, in the order they were queued.
    std::deque<IOFrame> _frames;

    /// Frame being written, kept whole until the write it belongs to is done.
    IOFrame _sending;

    /// Whether a write is running, so the connection only ever has one.
    bool _is_writing = false;

    //----------------------------------------------------------------
    // Buffer management
    //----------------------------------------------------------------
    /// Codec built from the settings the handshake delivered.
    std::unique_ptr<RS_RemoteControlCodec> _codec;

    /// Steps that came in, waiting to be decoded.
    Pack _recv_packs[2];

    /// Guards every pack state and the stamp below.
    mutable std::mutex _buffer_mutex;

    /// Wakes the step waiting for a step pack.
    std::condition_variable _buffer_ready_cv;

    /// Stamp the next pack that becomes ready takes.
    RBigIndex _next_ready_order = 1;

    //----------------------------------------------------------------
    // Handle calls
    //----------------------------------------------------------------
    /// Answers of the handle calls still waiting, keyed by their request id.
    std::unordered_map<RBigIndex, RS_WorldRemoteHandleResponse> _pending_response;

    /// Calls made through callHandleTask still waiting for their answer, keyed by their request
    /// id.
    std::unordered_map<RBigIndex, PendingTask> _pending_task;

    /// Guards the waiting handle calls.
    std::mutex _pending_mutex;

    /// Wakes a handle call when its answer arrives.
    std::condition_variable _pending_ready_cv;

    /// Id of the next handle call.
    std::atomic<RBigIndex> _next_request_id{1};

    //----------------------------------------------------------------
    // World messages
    //----------------------------------------------------------------
    /// Mirror of the world's log, oldest first, bounded by the capacity below.
    std::deque<RS_WorldMessage> _message;

    /// Entries the mirrored log retains.
    RSize _message_capacity = RS_WORLD_MESSAGE_BUFFER_DEFAULT_SIZE;

    /// Guards the mirrored log.
    mutable std::mutex _message_mutex;

    /// Wakes a message waiter when the world logs a new one.
    std::condition_variable _message_ready_cv;

    /*****************************************************************
     * io
     *****************************************************************/
    /**
     * @brief Runs the io context until the connection ends.
     */
    void _ioThreadFunc();

    /**
     * @brief Reads a header, then its payload under the size cap, and reads the next one after.
     */
    void _ioReadOneFrame();

    /**
     * @brief Writes the next waiting frame, and the one after it when that is done.
     */
    void _ioWriteOneFrame();

    /**
     * @brief Refreshes liveness, then acts on the frame just read by its kind.
     */
    void _ioDispatchFrame();

    /**
     * @brief Puts one frame in the outgoing list, and starts the write chain when it is idle.
     */
    void _ioQueueFrame(RSE_WorldRemoteMessageType type, RBigIndex request_id, RS_Bytes payload);

    /**
     * @brief Sends the heartbeat that is due and ends the connection when the server went silent.
     */
    void _ioCheckConnection();

    /**
     * @brief Closes the connection and says why, doing nothing when it is already closed.
     */
    void _ioCloseConnection(const std::string &reason);

    /*****************************************************************
     * Handshake
     *****************************************************************/
    /**
     * @brief Dials the address and secures the connection when the url asks for it.
     * @throws RS_CommunicationException when the server cannot be reached or tls cannot be set up.
     */
    void _handshakeOpenConnection(
        const std::string &url,
        const std::string &address,
        const std::string &port,
        bool is_tls_enabled
    );

    /**
     * @brief Sends the hello, reads the answer, and takes what the server settled.
     * @throws RS_CommunicationException when the account is refused, when the versions cannot talk,
     * and when the answer cannot be read.
     */
    void _handshakeExchangeHello(
        const std::string &url,
        const std::string &username,
        const std::string &password
    );

    /**
     * @brief Reads one frame with a blocking read, only used before the io thread starts.
     */
    bool _handshakeReadFrame(RS_WorldRemoteMessageHeader &header, RS_NdMemory<RByte> &payload);

    /**
     * @brief Writes one frame with a blocking write, only used before the io thread starts.
     */
    bool _handshakeWriteFrame(RSE_WorldRemoteMessageType type, const RS_Bytes &payload);

    /*****************************************************************
     * Buffer management
     *****************************************************************/
    /**
     * @brief Returns the place of the pack that became ready last, or RS_NULL_INDEX.
     */
    static RIndex _findNewestReadyPackIndex(Pack (&packs)[2]);

    /**
     * @brief Takes the pack that became ready last and frees the rest, so a reader is given the
     *        newest of what arrived and never the ones it passed over.
     */
    static RIndex _takeNewestReadyPackIndex(Pack (&packs)[2]);

    /**
     * @brief Takes a free pack, or the one that became ready first, and marks it filling, so what
     *        is overwritten is the oldest of what nobody read yet.
     */
    static RIndex _takeWritablePackIndex(Pack (&packs)[2]);

    /*****************************************************************
     * Plain
     *****************************************************************/
    /**
     * @brief Wakes everything waiting on the server, so nothing waits on a connection that ended.
     */
    void _wakeEveryWaiter();

    /**
     * @brief Finishes a task that can never be answered with what a call on the handle throws.
     */
    void _failPendingTask(std::promise<RS_WorldTaskData> &promise);

    /**
     * @brief Reads the result of a handle call out of its answer, by the method that was called.
     */
    static RS_WorldTaskData
    _getTaskData(const std::string &method, const RS_WorldRemoteHandleResponse &response);

    /**
     * @brief Returns the steady clock reading frames are timed against, in nanoseconds.
     */
    static RBigIndex _getNowTime();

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
