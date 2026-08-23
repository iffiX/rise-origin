// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_REMOTE_SERVER_SESSION_H
#define RS_WORLD_REMOTE_SERVER_SESSION_H

#include <atomic>
#include <condition_variable>
#include <deque>
#include <future>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "core/user/rs_world_user_data.h"
#include "rise_origin/core/common/rs_world_record_metadata.h"
#include "rise_origin/core/common/rs_world_signal_metadata.h"
#include "rise_origin/core/rs_world_controller.h"
#include "rise_origin/rsc/rsc_simulation.h"
#include "rise_origin/utils/memory/rs_nd_memory.h"
#include "rise_origin/utils/rs_def.h"
#include "rise_origin/utils/rs_logging.h"
#include "rs_remote_control_codec.h"
#include "rs_world_remote_data.h"

namespace rise {

class RS_MemoryProvider;
class RS_WorldRemoteServer;

/**
 * @brief What became of one step a session was asked to send.
 * @details DROPPED is the endpoint keeping up with itself and says nothing about the client, so a
 * step is simply skipped and the session goes on. FAILED is the session's own end: the caller stops
 * it and closes the connection.
 */
RS_ENUM(
    RSE_RemoteServerSessionSendControlState,
    uint8_t,
    (RSE_REMOTE_SERVER_SESSION_SEND_CONTROL_SUCCESS, 0),
    (RSE_REMOTE_SERVER_SESSION_SEND_CONTROL_DROPPED, 1),
    (RSE_REMOTE_SERVER_SESSION_SEND_CONTROL_FAILED, 2)
);

/**
 * @brief Holds one client's codec, its buffers, and the calls it makes inside a transaction.
 * @note The session owns no thread and reaches neither a socket nor the world. Every thread that
 * touches it belongs to the server, so each method says which one calls it.
 */
class RS_WorldRemoteServerSession {
   public:
    RS_WorldRemoteServerSession(
        RBigIndex id,
        const rsc::RSC_SimulationRemote &config,
        RS_MemoryProvider *host_provider,
        RS_WorldRemoteServer *server
    );

    RS_WorldRemoteServerSession(const RS_WorldRemoteServerSession &) = delete;
    RS_WorldRemoteServerSession &operator=(const RS_WorldRemoteServerSession &) = delete;

    /*****************************************************************
     * Life and identity
     *****************************************************************/
    /**
     * @brief Takes the logger and the buffers the session holds for its whole life.
     */
    void init();

    /**
     * @brief Takes the account this client connected under and what kind of account it is.
     */
    void start(const std::string &user_name, RSE_WorldUserType user_type);

    /**
     * @brief Marks the session gone and wakes the step waiting on it.
     */
    void stop();

    /**
     * @brief Waits for the tasks still running, then gives up the buffers.
     */
    void free();

    /**
     * @brief Returns whether the session is still live.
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
     * @brief Returns what kind of account this client connected under.
     */
    [[nodiscard]] RSE_WorldUserType getUserType() const;

    /*****************************************************************
     * Control, called by the world thread
     *****************************************************************/
    /**
     * @brief Packs this step, and answers when the engine's memory is free again.
     * @details The controllers point into the engine's own buffers, which live only until the
     * caller stops waiting on the answer. When is_snapshot_needed is false the codec reads those
     * buffers, so the answer comes when the encode is done. When it is true the step is copied out
     * of them first and the answer comes after that copy, so the encode which follows is nobody's
     * wait. An asynchronous endpoint sets it, since its step must not wait for the codec.
     */
    std::future<RSE_RemoteServerSessionSendControlState> sendControl(
        RBigFloat time,
        const std::vector<RS_WorldController> &controllers,
        bool is_snapshot_needed
    );

    /**
     * @brief Waits for a control pack, and returns whether one arrived before the timeout.
     */
    bool waitControl(RFloat timeout_seconds);

    /**
     * @brief Unpacks the control pack into the signals of the given controllers.
     */
    std::future<bool> recvControl(std::vector<RS_WorldController> &controllers);

    /*****************************************************************
     * Control, called by the io thread
     *****************************************************************/
    /**
     * @brief Hands the pack waiting to go out over, and returns its place or RS_NULL_INDEX.
     */
    RIndex takeSendPack(RS_NdMemory<RByte> &pack);

    /**
     * @brief Gives the pack at the given place back.
     */
    void freeSendPack(RIndex index);

    /**
     * @brief Takes a control frame, and wakes the step waiting for it.
     */
    void putRecvPack(const RByte *data, RBigSize size);

    /*****************************************************************
     * Handle calls, called by the io thread
     *****************************************************************/
    /**
     * @brief Submits one call to the server, or holds it until the client closes its transaction.
     * @details A transaction waits here rather than on the world, so the world's command
     * execution is never left open by a client that goes quiet.
     */
    void putHandleRequest(RBigIndex request_id, const RS_WorldRemoteHandleParsedRequest &request);

   private:
    /*****************************************************************
     * State
     *****************************************************************/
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
     * @brief One operation running on this session's buffers, which a free waits for.
     */
    struct BufferOperation {
        /// Session the operation runs on.
        RS_WorldRemoteServerSession *session = nullptr;

        /// Whether the operation has ended.
        bool is_finished = false;

        /** @note Construction require caller to already hold buffer mutex. */
        explicit BufferOperation(RS_WorldRemoteServerSession *session);

        ~BufferOperation();

        void finish();

        void finishWithoutLock();
    };

    /**
     * @brief One step taken out of the engine's memory, waiting to be encoded.
     */
    struct StagingControllers {
        /// Memory every record and signal of the step was copied into.
        RS_NdMemory<RByte> memory;

        /// The step's controllers, stored in the memory above.
        std::vector<RS_WorldController> controllers;

        /// World time of the step.
        RBigFloat time = 0;
    };

    /// Logger, only made when a root logger exists.
    std::shared_ptr<logging::logger> _logger;

    /// Session id.
    RBigIndex _id = 0;

    /// Memory provider every buffer draws from.
    RS_MemoryProvider *_host_provider = nullptr;

    /// Endpoint this session submits its work to.
    RS_WorldRemoteServer *_server = nullptr;

    /// This client's codec.
    RS_RemoteControlCodec _codec;

    /// Account this client connected under.
    std::string _user_name;

    /// What kind of account this client connected under.
    RSE_WorldUserType _user_type = RSE_WORLD_USER_TYPE_REGULAR;

    /// Whether the session is still live.
    std::atomic<bool> _is_connected{false};

    //----------------------------------------------------------------
    // Buffer management
    //----------------------------------------------------------------
    /// Guards every pack state and the counts below.
    mutable std::mutex _buffer_mutex;

    /// Wakes the step waiting for a control frame, and a free waiting for the tasks.
    std::condition_variable _buffer_ready_cv;

    /// Encoded steps, waiting to go out.
    Pack _send_packs[2];

    /// Control frames that came in, waiting to be decoded.
    Pack _recv_packs[2];

    /// Whether an encode task is running, so this session only ever has one.
    bool _is_encoding = false;

    /// Whether an encode failed, which ends the session on the step that follows.
    bool _has_encoding_failure = false;

    /// Operations running on this session's buffers.
    RSize _running_buffer_operation_num = 0;

    /// Stamp the next pack that becomes ready takes.
    RBigIndex _next_ready_order = 1;

    //----------------------------------------------------------------
    // Transaction management
    //----------------------------------------------------------------
    /// Guards the transaction and the calls it holds.
    std::mutex _transaction_mutex;

    /// Whether the client opened a transaction and has not closed it.
    bool _is_transaction_open = false;

    /// Calls waiting for the client to close its transaction, in the order they arrived.
    std::deque<std::pair<RBigIndex, RS_WorldRemoteHandleParsedRequest>> _transaction_requests;

    /// RSCs the open transaction names, which a read of its own must not see.
    std::unordered_set<std::string> _transaction_rsc_names;

    /*****************************************************************
     * Control
     *****************************************************************/
    /**
     * @brief Takes this step out of the engine's memory into memory of its own.
     */
    bool _copyControl(
        RBigFloat time,
        const std::vector<RS_WorldController> &controllers,
        StagingControllers &staging
    );

    /**
     * @brief Encodes one step into a send pack, and says the pack is ready.
     */
    RSE_RemoteServerSessionSendControlState
    _encodeControl(RBigFloat time, const std::vector<RS_WorldController> &controllers);

    /**
     * @brief Reads one control pack into the signals of the given controllers.
     */
    bool _decodeControl(std::vector<RS_WorldController> &controllers);

    /**
     * @brief Returns the place of the first pack in the given state, or RS_NULL_INDEX.
     */
    static RIndex _findFirstPackIndexWithState(Pack (&packs)[2], PackState state);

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

    /**
     * @brief Returns the bytes one record or signal takes, rounded up to its alignment.
     */
    template <typename Variant>
    static RBigSize _getGroupSize(const Variant &group, RBigSize align_size);

    /**
     * @brief Lays one record or signal over the given memory and copies every byte into it.
     * @details A record is not always one block, since its objects can come from different buffers,
     * so the root head and each object are copied one at a time.
     */
    template <typename Variant>
    static void _copyGroup(const Variant &source, Variant &target, const RS_MemoryPtr &memory);
};

}  // namespace rise

#endif  // RS_WORLD_REMOTE_SERVER_SESSION_H
