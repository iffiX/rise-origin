// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_REMOTE_SERVER_SESSION_H
#define RS_WORLD_REMOTE_SERVER_SESSION_H

#include <atomic>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/ssl.hpp>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_set>
#include <utility>
#include <vector>

#include "core/user/rs_world_user_database.h"
#include "rise_origin/core/rs_world_controller.h"
#include "rise_origin/core/rs_world_session.h"
#include "rise_origin/rsc/rs_rsc_archive.h"
#include "rise_origin/rsc/rsc_simulation.h"
#include "rise_origin/utils/concurrency/rs_thread_queue.h"
#include "rise_origin/utils/data/rs_bytes.h"
#include "rise_origin/utils/memory/rs_nd_memory.h"
#include "rise_origin/utils/rs_def.h"
#include "rise_origin/utils/rs_logging.h"
#include "rise_origin/utils/serialization/rs_fast_serialization.h"
#include "rs_remote_control_codec.h"
#include "rs_world_remote_data.h"

namespace rise {

class RS_MemoryProvider;

/**
 * @brief Serves one connected client, its own codec, and its own scoped view of the world.
 */
class RS_WorldRemoteServerSession {
   public:
    RS_WorldRemoteServerSession(
        RBigIndex id,
        boost::asio::ip::tcp::socket socket,
        boost::asio::ssl::context *tls_context,
        const rsc::RSC_SimulationRemote &config,
        RS_MemoryProvider *host_provider,
        RS_WorldUserDatabase *user_database
    );

    RS_WorldRemoteServerSession(const RS_WorldRemoteServerSession &) = delete;
    RS_WorldRemoteServerSession &operator=(const RS_WorldRemoteServerSession &) = delete;

    /**
     * @brief Takes the logger, the codec, the buffers and the queues, and secures the connection.
     * @throws RS_CommunicationException when the encrypted connection cannot be established.
     */
    void init();

    /**
     * @brief Takes the client in, gives it a handle carrying its account's authority, replies, and
     *        starts reading.
     * @throws RS_CommunicationException when the answering hello cannot be sent.
     */
    void start(
        const std::shared_ptr<RS_WorldHandle> &handle,
        const std::string &user_name,
        RSE_WorldSessionScope scope,
        std::function<void()> on_disconnect
    );

    /**
     * @brief Closes the connection, leaving every thread to leave on its own.
     * @note It joins nothing, so the world's own thread may end a client that stopped answering.
     * @throws Nothing.
     */
    void stop();

    /**
     * @brief Joins the reader, drains the queues, and freezes what this account holds.
     * @throws Nothing.
     */
    void free();

    /**
     * @brief Returns whether the client is still connected.
     */
    [[nodiscard]] bool isConnected() const;

    /**
     * @brief Returns the session id.
     */
    [[nodiscard]] RBigIndex getId() const;

    /**
     * @brief Returns the account this client connected under, empty until it is admitted.
     */
    [[nodiscard]] const std::string &getUserName() const;

    /**
     * @brief Returns why the last step did not work, empty when one has not failed.
     */
    [[nodiscard]] std::string getError() const;

    /**
     * @brief Reads the client's hello and checks the engine version it was built from.
     * @throws RS_CommunicationException when the hello cannot be read, and when the client was
     * built from a version this world cannot serve.
     */
    RS_WorldRemoteClientHello readHello();

    /**
     * @brief Sends the status the world reached.
     */
    void sendStatus(RSE_WorldStatus status);

    /**
     * @brief Sends the messages the world logged.
     */
    void sendMessages(const std::vector<RS_WorldMessage> &messages);

    /**
     * @brief Packs this step for the client, and answers whether the session is still worth waiting
     *        for.
     * @details A session is sent a step whether or not it owns a controller, so a client is in
     * lockstep with the world from the moment it is admitted. The controllers are read while the
     * caller waits on the returned future, and only until then.
     */
    std::future<bool>
    sendControl(RBigFloat time, const std::vector<RS_WorldController> &controllers);

    /**
     * @brief Returns whether a control pack has arrived.
     */
    [[nodiscard]] bool hasControl() const;

    /**
     * @brief Waits for a control pack, and returns whether one arrived before the timeout.
     */
    bool waitControl(RFloat timeout_seconds);

    /**
     * @brief Unpacks the control pack into the signals of the controllers this session owns, and
     *        returns whether it could be read.
     */
    bool recvControl(std::vector<RS_WorldController> &controllers);

   private:
    /// Logger, only made when a root logger exists.
    std::shared_ptr<logging::logger> _logger;

    /// Session id.
    RBigIndex _id = 0;

    /// Memory provider every frame buffer draws from.
    RS_MemoryProvider *_host_provider = nullptr;

    /// Whether the client is still connected.
    std::atomic<bool> _is_connected{false};

    /// Whether the session has already been torn down, so it is torn down once.
    std::atomic<bool> _is_stopped{false};

    /// When the reader last took bytes from this client, as steady clock nanoseconds.
    std::atomic<RBigIndex> _last_read_time{0};

    /// Plain connection, used when the endpoint runs no TLS.
    boost::asio::ip::tcp::socket _socket;

    /// Encryption the endpoint holds, null when it runs no TLS.
    boost::asio::ssl::context *_tls_context = nullptr;

    /// Encrypted connection, used when the endpoint runs TLS.
    std::unique_ptr<boost::asio::ssl::stream<boost::asio::ip::tcp::socket &>> _tls_stream;

    /// This client's codec.
    RS_RemoteControlCodec _codec;

    /// Whether this session's codec compresses fields and video encodes camera rgb.
    bool _is_encoding_enabled = false;

    /// Cameras whose width times height is at or below this carry rgb as a field, not video.
    RSize _video_encode_min_pixel_num = 0;

    /// Threads this session gives one camera rgb stream.
    RSize _video_encode_thread_num = 0;

    /// Seconds a synchronous step waits for this client before treating it as dead.
    RFloat _client_timeout_seconds = 0;

    /// Account this client connected under.
    std::string _user_name;

    /// Client disconnect callback.
    std::function<void()> _on_disconnect;

    /// Why the last step did not work.
    std::string _error;

    /// Guards the reason.
    mutable std::mutex _error_mutex;

    /// Who may connect and what each of them holds, owned by the world.
    RS_WorldUserDatabase *_user_database = nullptr;

    /// This client's view of the world, built when it is admitted.
    std::shared_ptr<RS_WorldSessionHandle> _handle;

    /// Guards the owned controllers.
    mutable std::mutex _owned_controller_mutex;

    /// Controllers this session owns, refilled every step.
    std::vector<RS_WorldController> _owned_controller;

    /// Reads frames from the client.
    std::thread _read_thread;

    /// Writes frames to the client, one task per frame.
    std::unique_ptr<RS_ThreadQueue> _write_queue;

    /// Packs the steps, so every session encodes its own at once.
    std::unique_ptr<RS_ThreadQueue> _encode_queue;

    /// Serves the handle calls the client makes, so neither reading nor the step waits on one.
    std::unique_ptr<RS_ThreadQueue> _handle_queue;

    /// Waits for the commands the client issued, so neither other thread blocks on one.
    std::unique_ptr<RS_ThreadQueue> _task_queue;

    /// Waits for the commands that change what this account holds, and settles the record.
    std::unique_ptr<RS_ThreadQueue> _ownership_queue;

    /// Guards the held calls and whether the client has a transaction open.
    std::mutex _transaction_mutex;

    /// Whether the client opened a transaction and has not closed it.
    bool _is_transaction_open = false;

    /// When the client last said anything about its transaction, so a stalled one is dropped.
    std::chrono::steady_clock::time_point _transaction_time;

    /// Calls held until the client closes its transaction, in the order they arrived.
    std::deque<std::pair<RBigIndex, RS_WorldRemoteHandleRequest>> _transaction_request;

    /// Outgoing packs, the writer holds one while the codec fills the other.
    RS_NdMemory<RByte> _send_pack[2];

    /// Pack the writer holds, or RS_NULL_INDEX when it holds neither.
    RIndex _send_pack_busy_index = RS_NULL_INDEX;

    /// Pack the codec filled and the writer has not taken yet, or RS_NULL_INDEX when there is none.
    RIndex _send_pack_ready_index = RS_NULL_INDEX;

    /// Guards the outgoing packs.
    std::mutex _send_mutex;

    /// Latest control pack from the client.
    RS_NdMemory<RByte> _recv_pack;

    /// Whether the control pack has arrived and not been read yet.
    bool _has_recv_pack = false;

    /// Guards the control pack.
    mutable std::mutex _recv_mutex;

    /// Wakes the step when the control pack arrives.
    std::condition_variable _recv_ready;

    /**
     * @brief Reads one frame and acts on it, a control pack into the slot and a handle call
     *        through the scoped handle.
     */
    void _readThreadFunc();

    /**
     * @brief Closes the connection, whatever state it is in.
     */
    void _closeSocket();

    /**
     * @brief Writes down why the last step did not work.
     */
    void _setError(const std::string &error);

    /**
     * @brief Writes down that the client was heard from just now.
     */
    void _setLastReadTime();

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
     * @brief Gives the pack the codec just filled to the writer, which sends whichever is ready
     *        when it runs, so a pack overtaken by a newer one is simply dropped.
     */
    void _queueWritePack();

    /**
     * @brief Serves one handle call, or holds it when the client has a transaction open.
     * @details A transaction opened by a client is held here rather than on the world, so the
     * world's api lock is taken for the dispatch and never across the wire.
     */
    void
    _serveOrHoldHandleRequest(RBigIndex request_id, const RS_WorldRemoteHandleRequest &request);

    /**
     * @brief Runs one handle call on the scoped handle, and queues its response or its command.
     */
    void _serveHandleRequest(RBigIndex request_id, const RS_WorldRemoteHandleRequest &request);

    /**
     * @brief Runs everything the client held, in the order it arrived, as one transaction.
     */
    void _dispatchTransaction(
        const std::deque<std::pair<RBigIndex, RS_WorldRemoteHandleRequest>> &held
    );

    /**
     * @brief Drops a transaction the client stopped feeding, failing every call it held.
     */
    void _dropStaleTransaction();

    /**
     * @brief Queues one running command, so the waiter answers it once it finishes.
     */
    void _queueTask(RBigIndex request_id, RS_WorldTask task);

    /**
     * @brief Queues one response to go out.
     */
    void _queueResponse(RBigIndex request_id, RS_WorldRemoteHandleResponse &response);

    /**
     * @brief Refuses a name another account holds, which the world would refuse anyway.
     */
    void _checkOwnership(RSE_WorldUserObjectType type, const std::string &name);

    /**
     * @brief Waits for the command and writes to the record only what actually happened, so a name
     *        is never held by an account whose object was never made.
     */
    void _queueResolveOwnership(
        RSE_WorldUserObjectType type,
        const std::string &name,
        const RS_WorldTask &task,
        bool is_added
    );

    /**
     * @brief Fills the owned controllers from the given ones.
     */
    void _getOwnedControllers(const std::vector<RS_WorldController> &controllers);

    /**
     * @brief Freezes everything this client made, so it stands untouched until the client is back.
     */
    void _freezeOwnedEntities();

    /**
     * @brief Writes one message of the world's log as it travels.
     */
    static RS_WorldRemoteHandleMessage _getMessageData(const RS_WorldMessage &message);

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

#endif  // RS_WORLD_REMOTE_SERVER_SESSION_H
