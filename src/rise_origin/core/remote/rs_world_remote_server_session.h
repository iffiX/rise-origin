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
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "rise_origin/core/common/rs_world_message_log.h"
#include "rise_origin/core/common/rs_world_module.h"
#include "rise_origin/core/common/rs_world_object_group_copy.h"
#include "rise_origin/core/common/rs_world_record_metadata.h"
#include "rise_origin/core/common/rs_world_signal_metadata.h"
#include "rise_origin/core/common/rs_world_transaction.h"
#include "rise_origin/core/rs_world_controller.h"
#include "rise_origin/core/rs_world_def.h"
#include "rise_origin/core/rs_world_handle.h"
#include "rise_origin/core/supervisor/rs_world_supervisor.h"
#include "rise_origin/rsc/rsc_simulation.h"
#include "rise_origin/rsc/rsc_world.h"
#include "rise_origin/utils/data/rs_any.h"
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
     * Life methods
     *****************************************************************/
    /**
     * @brief Takes the logger and the buffers the session holds for its whole life.
     */
    void init();

    /**
     * @brief Takes the supervisor and has the user this client connected as admitted.
     * @throws RS_InvalidAccessException when the supervisor refuses the user.
     * @throws RS_CommunicationException when the supervisor is gone.
     */
    void start(
        const std::string &user_name,
        const std::string &password,
        RS_WorldModuleWeakReference<RS_WorldSupervisor> supervisor
    );

    /**
     * @brief Closes the log, marks the session gone and wakes the step waiting on it.
     */
    void stop();

    /**
     * @brief Waits for the tasks still running, frees the buffers, fails the pending tasks and
     *        releases the user.
     */
    void free();

    /*****************************************************************
     * Identity methods
     *****************************************************************/
    /**
     * @brief Returns whether the session is still live.
     */
    [[nodiscard]] bool isConnected() const;

    /**
     * @brief Returns the session id.
     */
    [[nodiscard]] RBigIndex getId() const;

    /**
     * @brief Returns the user this client connected as, empty until it is admitted.
     */
    [[nodiscard]] const std::string &getUserName() const;

    /**
     * @brief Returns what kind of user this client connected as.
     */
    [[nodiscard]] RSE_WorldUserType getUserType() const;

    /**
     * @brief Returns the world's name.
     * @throws RS_CommunicationException when the supervisor is gone.
     */
    std::string name();

    /*****************************************************************
     * World methods
     *****************************************************************/
    /**
     * @brief The status of the world as last delivered.
     */
    RSE_WorldStatus getStatus();

    /**
     * @brief The info of the world as last delivered, keyed by info name.
     */
    std::unordered_map<std::string, std::string> getWorldInfo();

    /**
     * @brief Pauses the world.
     * @throws RS_InvalidAccessException when the user is not an administrator.
     * @throws RS_CommunicationException when the supervisor is gone.
     */
    void pause();

    /**
     * @brief Resumes the world.
     * @throws RS_InvalidAccessException when the user is not an administrator.
     * @throws RS_CommunicationException when the supervisor is gone.
     */
    void resume();

    /**
     * @brief Terminates the world.
     * @throws RS_InvalidAccessException when the user is not an administrator.
     * @throws RS_CommunicationException when the supervisor is gone.
     */
    void terminate();

    /**
     * @brief Snapshot the world as a characterization, its recorders and controllers among them.
     * @throws RS_InvalidAccessException when the user is not an administrator.
     * @throws RS_CommunicationException when the supervisor is gone.
     */
    rsc::RSC_World getWorld();

    /**
     * @brief Every name standing in the world.
     * @throws RS_CommunicationException when the supervisor is gone.
     */
    RS_WorldCharacterizationNames getWorldCharacterizationNames();

    /**
     * @brief Every name this user may modify.
     * @throws RS_CommunicationException when the supervisor is gone.
     */
    RS_WorldCharacterizationNames getModifiableCharacterizationNames();

    /**
     * @brief Every name this user holds.
     * @throws RS_CommunicationException when the supervisor is gone.
     */
    RS_WorldCharacterizationNames getOwnedCharacterizationNames();

    /**
     * @brief What the named characterization is built on, one level.
     * @throws RS_NotFoundException when no characterization carries the name.
     * @throws RS_InvalidAccessException when the user neither holds the name nor administers.
     * @throws RS_CommunicationException when the supervisor is gone.
     */
    std::vector<RS_WorldCharacterizationName> findDirectDependencies(
        const RS_WorldCharacterizationName &name
    );

    /**
     * @brief What is built on the named characterization, one level.
     * @throws RS_NotFoundException when no characterization carries the name.
     * @throws RS_InvalidAccessException when the user neither holds the name nor administers.
     * @throws RS_CommunicationException when the supervisor is gone.
     */
    std::vector<RS_WorldCharacterizationName> findDirectDependents(
        const RS_WorldCharacterizationName &name
    );

    /**
     * @brief Whether the entity is frozen, false when no entity carries the name.
     * @throws RS_CommunicationException when the supervisor is gone.
     */
    bool isEntityFrozen(const std::string &name);

    /**
     * @brief Returns the resource of the name.
     * @throws RS_NotFoundException when no resource carries the name.
     * @throws RS_CommunicationException when the supervisor is gone.
     */
    rsc::RSC_ResourceVariant findResource(const std::string &name);

    /**
     * @brief Returns the essence of the name.
     * @throws RS_NotFoundException when no essence carries the name.
     * @throws RS_CommunicationException when the supervisor is gone.
     */
    rsc::RSC_EssenceVariant findEssence(const std::string &name);

    /**
     * @brief Returns the entity of the name.
     * @throws RS_NotFoundException when no entity carries the name.
     * @throws RS_CommunicationException when the supervisor is gone.
     */
    rsc::RSC_EntityVariant findEntity(const std::string &name);

    /**
     * @brief Returns the record of the name.
     * @throws RS_NotFoundException when no record carries the name.
     * @throws RS_CommunicationException when the supervisor is gone.
     */
    rsc::RSC_RecordVariant findRecord(const std::string &name);

    /**
     * @brief Returns the signal of the name.
     * @throws RS_NotFoundException when no signal carries the name.
     * @throws RS_CommunicationException when the supervisor is gone.
     */
    rsc::RSC_SignalVariant findSignal(const std::string &name);

    /**
     * @brief Returns the recorder of the name.
     * @throws RS_NotFoundException when no recorder carries the name.
     * @throws RS_CommunicationException when the supervisor is gone.
     */
    rsc::RSC_RecorderVariant findRecorder(const std::string &name);

    /**
     * @brief Returns the controller of the name.
     * @throws RS_NotFoundException when no controller carries the name.
     * @throws RS_CommunicationException when the supervisor is gone.
     */
    rsc::RSC_ControllerVariant findController(const std::string &name);

    /**
     * @brief Returns the global id of the resource, RS_NULL_INDEX when absent.
     * @throws RS_CommunicationException when the supervisor is gone.
     */
    RGid findResourceGID(const std::string &name);

    /**
     * @brief Returns the global id of the essence, RS_NULL_INDEX when absent.
     * @throws RS_CommunicationException when the supervisor is gone.
     */
    RGid findEssenceGID(const std::string &name);

    /**
     * @brief Returns the global id of the entity, RS_NULL_INDEX when absent.
     * @throws RS_CommunicationException when the supervisor is gone.
     */
    RGid findEntityGID(const std::string &name);

    /**
     * @brief Returns the global id of the record, RS_NULL_INDEX when absent.
     * @throws RS_CommunicationException when the supervisor is gone.
     */
    RGid findRecordGID(const std::string &name);

    /**
     * @brief Returns the global id of the signal, RS_NULL_INDEX when absent.
     * @throws RS_CommunicationException when the supervisor is gone.
     */
    RGid findSignalGID(const std::string &name);

    /**
     * @brief Returns the global id of the recorder, RS_NULL_INDEX when absent.
     * @throws RS_CommunicationException when the supervisor is gone.
     */
    RGid findRecorderGID(const std::string &name);

    /**
     * @brief Returns the global id of the controller, RS_NULL_INDEX when absent.
     * @throws RS_CommunicationException when the supervisor is gone.
     */
    RGid findControllerGID(const std::string &name);

    /**
     * @brief Returns the name of the resource with the global id, empty when absent.
     * @throws RS_CommunicationException when the supervisor is gone.
     */
    std::string findResourceName(RGid gid);

    /**
     * @brief Returns the name of the essence with the global id, empty when absent.
     * @throws RS_CommunicationException when the supervisor is gone.
     */
    std::string findEssenceName(RGid gid);

    /**
     * @brief Returns the name of the entity with the global id, empty when absent.
     * @throws RS_CommunicationException when the supervisor is gone.
     */
    std::string findEntityName(RGid gid);

    /**
     * @brief Returns the name of the record with the global id, empty when absent.
     * @throws RS_CommunicationException when the supervisor is gone.
     */
    std::string findRecordName(RGid gid);

    /**
     * @brief Returns the name of the signal with the global id, empty when absent.
     * @throws RS_CommunicationException when the supervisor is gone.
     */
    std::string findSignalName(RGid gid);

    /**
     * @brief Returns the name of the recorder with the global id, empty when absent.
     * @throws RS_CommunicationException when the supervisor is gone.
     */
    std::string findRecorderName(RGid gid);

    /**
     * @brief Returns the name of the controller with the global id, empty when absent.
     * @throws RS_CommunicationException when the supervisor is gone.
     */
    std::string findControllerName(RGid gid);

    /*****************************************************************
     * Transaction methods
     *****************************************************************/
    /**
     * @brief Opens a transaction that every command queued until the end joins. Held by the
     *        calling thread until the end.
     */
    void beginModificationTransaction();

    /**
     * @brief Hands the open transaction to the supervisor and releases it.
     */
    void endModificationTransaction();

    /**
     * @brief Removes the named characterization and everything built on it, dependents first, in
     *        one transaction.
     * @throws RS_NotFoundException when no characterization carries the name.
     * @throws RS_InvalidAccessException when the user neither holds the name nor administers.
     * @throws RS_CommunicationException when the supervisor is gone.
     */
    std::shared_future<RS_WorldTaskData> removeWithDependents(
        const RS_WorldCharacterizationName &name
    );

    /**
     * @brief Queues a change of the simulation settings and returns the future of its result.
     */
    std::shared_future<RS_WorldTaskData> setSimulation(const rsc::RSC_Simulation &simulation);

    /**
     * @brief Queues the addition of the resource and returns the future of its result.
     */
    std::shared_future<RS_WorldTaskData> addResource(const rsc::RSC_ResourceVariant &resource);

    /**
     * @brief Queues the removal of the named resource and returns the future of its result.
     */
    std::shared_future<RS_WorldTaskData> removeResource(const std::string &name);

    /**
     * @brief Queues the addition of the essence and returns the future of its result.
     */
    std::shared_future<RS_WorldTaskData> addEssence(const rsc::RSC_EssenceVariant &essence);

    /**
     * @brief Queues the update of the named essence and returns the future of its result.
     */
    std::shared_future<RS_WorldTaskData>
    updateEssence(const std::string &name, const rsc::RSC_EssenceVariant &essence);

    /**
     * @brief Queues the removal of the named essence and returns the future of its result.
     */
    std::shared_future<RS_WorldTaskData> removeEssence(const std::string &name);

    /**
     * @brief Queues the addition of the entity and returns the future of its result.
     */
    std::shared_future<RS_WorldTaskData> addEntity(const rsc::RSC_EntityVariant &entity);

    /**
     * @brief Queues the removal of the named entity and returns the future of its result.
     */
    std::shared_future<RS_WorldTaskData> removeEntity(const std::string &name);

    /**
     * @brief Queues the freeze of the named entity and returns the future of its result.
     */
    std::shared_future<RS_WorldTaskData> freezeEntity(const std::string &name);

    /**
     * @brief Queues the unfreeze of the named entity and returns the future of its result.
     */
    std::shared_future<RS_WorldTaskData> unfreezeEntity(const std::string &name);

    /**
     * @brief Queues the addition of the record and returns the future of its result.
     */
    std::shared_future<RS_WorldTaskData> addRecord(const rsc::RSC_RecordVariant &record);

    /**
     * @brief Queues the removal of the named record and returns the future of its result.
     */
    std::shared_future<RS_WorldTaskData> removeRecord(const std::string &name);

    /**
     * @brief Queues the addition of the signal and returns the future of its result.
     */
    std::shared_future<RS_WorldTaskData> addSignal(const rsc::RSC_SignalVariant &signal);

    /**
     * @brief Queues the removal of the named signal and returns the future of its result.
     */
    std::shared_future<RS_WorldTaskData> removeSignal(const std::string &name);

    /**
     * @brief Queues the addition of the recorder and returns the future of its result.
     */
    std::shared_future<RS_WorldTaskData> addRecorder(const rsc::RSC_RecorderVariant &recorder);

    /**
     * @brief Queues the removal of the named recorder and returns the future of its result.
     */
    std::shared_future<RS_WorldTaskData> removeRecorder(const std::string &name);

    /**
     * @brief Queues the addition of the controller and returns the future of its result.
     */
    std::shared_future<RS_WorldTaskData> addController(
        const rsc::RSC_ControllerVariant &controller
    );

    /**
     * @brief Queues the removal of the named controller and returns the future of its result.
     */
    std::shared_future<RS_WorldTaskData> removeController(const std::string &name);

    /*****************************************************************
     * Message methods
     *****************************************************************/
    /**
     * @brief Returns up to max_count messages in [oldest_index, newest_index) at severity >=
     *        level, oldest to newest.
     */
    std::vector<RS_WorldMessage> getMessagesMatching(
        RSize max_count,
        RBigIndex oldest_index,
        RBigIndex newest_index,
        RSE_WorldMessageLevel level
    );

    /*****************************************************************
     * Delivery methods
     *****************************************************************/
    /**
     * @brief Answers every task of the transaction the result names. A result for a transaction
     *        this user never submitted is dropped.
     */
    void deliverTransactionResult(const RS_WorldTransactionResult &result);

    /**
     * @brief Appends the messages to this user's message log.
     */
    void deliverMessages(const std::vector<RS_WorldMessage> &messages);

    /**
     * @brief Sets the status this user sees. An end status also closes the message log and
     *        finishes the tasks still pending as never answered.
     */
    void deliverWorldStatus(RSE_WorldStatus status, const std::string &status_info);

    /**
     * @brief Sets the world's info this user sees.
     */
    void deliverWorldInfo(const std::unordered_map<std::string, std::string> &info);

    /*****************************************************************
     * Control exchange methods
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
     * Control pack methods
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
     * Handle request methods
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

    /// Whether the session is still live.
    std::atomic<bool> _is_connected{false};

    //----------------------------------------------------------------
    // User
    //----------------------------------------------------------------
    /// Admits the user and runs every call under its name.
    RS_WorldModuleWeakReference<RS_WorldSupervisor> _supervisor;

    /// User this client connected as, and what kind it is.
    std::string _user_name;
    RSE_WorldUserType _user_type = RSE_WORLD_USER_TYPE_REGULAR;

    /// This user's copy of the world's messages.
    RS_WorldMessageLog _message_log;

    /// The status of the world as last delivered, and its info.
    RSE_WorldStatus _world_status = RSE_WORLD_PENDING;
    std::string _world_status_info;
    std::unordered_map<std::string, std::string> _world_info;
    std::mutex _world_status_mutex;

    /// Next transaction id handed out.
    RBigIndex _next_transaction_id = 0;

    /// The promises of every transaction created and not yet answered, keyed by transaction id,
    /// one promise per command in command order.
    std::unordered_map<RBigIndex, std::vector<std::promise<RS_WorldTaskData>>> _pending_promises;
    std::mutex _pending_promise_mutex;

    /// Transaction between beginModificationTransaction() and endModificationTransaction().
    std::unique_ptr<RS_WorldTransaction> _open_transaction;

    /// Held from begin to end, and by every modification, so a transaction is one thread's.
    std::recursive_mutex _open_transaction_mutex;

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

    /*****************************************************************
     * User
     *****************************************************************/
    /**
     * @brief A new empty transaction under an id of this user's own.
     */
    RS_WorldTransaction _createTransaction();

    /**
     * @brief Appends a command to the transaction and returns the future of its result.
     */
    std::shared_future<RS_WorldTaskData>
    _addCommand(RS_WorldTransaction &transaction, RS_WorldCommand command);

    /**
     * @brief Hands the transaction to the supervisor as this user. Every task it owes is answered
     *        once the result is delivered, or finished as never answered when the world has
     *        ended.
     */
    void _submitTransaction(RS_WorldTransaction transaction);

    /**
     * @brief Finishes every task still pending with RS_ClosedException.
     */
    void _closePendingPromises();

    /**
     * @brief Appends the command to the open transaction, or submits it as a transaction of its
     *        own, and returns the future of its result.
     */
    std::shared_future<RS_WorldTaskData> _queueCommand(RSE_WorldCommandType type, RS_Any argument);

    /**
     * @brief Takes the promises of a transaction out of the table, empty when it has none.
     */
    std::vector<std::promise<RS_WorldTaskData>> _takePendingPromises(RBigIndex transaction_id);

    /**
     * @brief Returns the characterization variant of the name's kind, empty when the world is not
     *        live.
     */
    RS_Any _findCharacterization(RSE_WorldRSCType rsc_type, const std::string &name);

    /**
     * @brief Returns the global id of the name, RS_NULL_INDEX when absent.
     */
    RGid _findCharacterizationGID(RSE_WorldRSCType rsc_type, const std::string &name);

    /**
     * @brief Returns the name of a global id of the kind, empty when absent.
     */
    std::string _findCharacterizationName(RSE_WorldRSCType rsc_type, RGid gid);
};

}  // namespace rise

#endif  // RS_WORLD_REMOTE_SERVER_SESSION_H
