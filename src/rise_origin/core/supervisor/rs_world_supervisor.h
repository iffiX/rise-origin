// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_SUPERVISOR_H
#define RS_WORLD_SUPERVISOR_H

#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "rise_origin/core/common/rs_world_message_log.h"
#include "rise_origin/core/common/rs_world_module.h"
#include "rise_origin/core/common/rs_world_route.h"
#include "rise_origin/core/common/rs_world_transaction.h"
#include "rise_origin/core/rs_world_def.h"
#include "rise_origin/core/rs_world_handle.h"
#include "rise_origin/rsc/rs_rsc_validator.h"
#include "rise_origin/rsc/rsc_simulation.h"
#include "rise_origin/rsc/rsc_world.h"
#include "rise_origin/utils/rs_def.h"
#include "rise_origin/utils/rs_logging.h"
#include "rs_world_supervisor_database.h"
#include "rs_world_supervisor_lock_table.h"

namespace rise {

class RS_WorldLocalServer;
class RS_WorldRemoteServer;
class RS_WorldServiceCharacterizationStore;
class RS_WorldServiceIdGenerator;
class RS_WorldWorker;
struct RS_WorldWorkerConfig;

/**
 * @brief What a user may do to the world as a whole.
 */
RS_ENUM(
    RSE_WorldSupervisorControlType,
    RIndex,
    (RSE_WORLD_SUPERVISOR_CONTROL_PAUSE, 0),
    (RSE_WORLD_SUPERVISOR_CONTROL_RESUME, 1),
    (RSE_WORLD_SUPERVISOR_CONTROL_TERMINATE, 2)
)

/**
 * @brief Which kind of server a user is served by.
 */
RS_ENUM(RSE_WorldServerType, RIndex, (RSE_WORLD_SERVER_LOCAL, 0), (RSE_WORLD_SERVER_REMOTE, 1))

/**
 * @brief The supervisor's answer to a server asking for a user to be admitted.
 */
struct RS_WorldUserAdmission {
    /// Whether the user is admitted.
    bool is_admitted = false;

    /// What kind of user it is, once admitted.
    RSE_WorldUserType user_type = RSE_WORLD_USER_TYPE_REGULAR;

    /// Why it is refused, empty once admitted.
    std::string reason;

    /// The world's status at admission, and its info.
    RSE_WorldStatus world_status = RSE_WORLD_PENDING;
    std::string status_info;

    /// The messages the world logged before the admission.
    std::vector<RS_WorldMessage> messages;

    /// The world's info at admission, keyed by info name.
    std::unordered_map<std::string, std::string> info;

    template <typename Serializer>
    void serialize(Serializer &s) {
        s("is_admitted", is_admitted);
        s("user_type", user_type);
        s("reason", reason);
        s("world_status", world_status);
        s("status_info", status_info);
        s("messages", messages);
        s("info", info);
    }
};

/**
 * @brief Where a worker stands, as the supervisor sees it.
 */
RS_ENUM(
    RSE_WorldWorkerState,
    RIndex,
    (RSE_WORLD_WORKER_UNSYNCED, 0),
    (RSE_WORLD_WORKER_SYNCED, 1),
    (RSE_WORLD_WORKER_INTERRUPTED, 2),
    (RSE_WORLD_WORKER_ENDED, 3)
)

/**
 * @brief Admits users, and runs every operation a user makes on the world under the user's name:
 *        the reads go to the worker holding the answer, and a transaction takes the row
 *        locks, is checked under them, is handed to every participant it touches, and is
 *        committed on all of them or rolled back on all of them from the votes that come back.
 * @details A transaction takes every row it touches or none, is checked only under those rows,
 * and releases them only after the database is written, so whoever takes the rows next reads a
 * database that already holds the transaction before it. A transaction that cannot take its rows
 * is suspended and retried oldest first whenever rows are released. No task is answered before
 * its transaction is finished. The supervisor has no thread of its own: a worker pushes its
 * votes, messages and status up, a user pushes its transactions in, and every answer is pushed
 * back to the user that owes it. The sentinel interrupts the workers it names and purges through
 * the same door. An interrupt takes every transaction touching those workers back.
 */
class RS_WorldSupervisor : public RS_WorldModule<RS_WorldSupervisor> {
   public:
    RS_WorldSupervisor() = default;

    RS_WorldSupervisor(const RS_WorldSupervisor &) = delete;
    RS_WorldSupervisor &operator=(const RS_WorldSupervisor &) = delete;

    /*****************************************************************
     * Life methods
     *****************************************************************/
    /**
     * @brief Take the logger and the authentication, and build the database, the message log and
     *        the validator.
     */
    void init(const rsc::RSC_SimulationUserAuthenticationConstant &authentication);

    /**
     * @brief Take the id generator every add draws its gid from and the store every committed
     *        characterization is written to, and let submits and reports through.
     */
    void start(
        RS_WorldModuleWeakReference<RS_WorldServiceIdGenerator> id_generator,
        RS_WorldModuleWeakReference<RS_WorldServiceCharacterizationStore> characterization_store
    );

    /**
     * @brief Drop every transaction still waiting, and close every message log so no reader
     *        blocks on a stopped supervisor.
     */
    void stop();

    /**
     * @brief Give up the workers, the servers, the users, the database, the lock table and the
     *        message log.
     */
    void free();

    /**
     * @brief Take the world to load into the first worker that registers.
     */
    void loadWorld(const rsc::RSC_World &world);

    /*****************************************************************
     * Registration actions
     *****************************************************************/
    /**
     * @brief Record a worker that started, load it with the world and let it step.
     * @details The worker gets the whole loaded world. A load it refuses ends it with the reason.
     */
    void registerWorker(
        RIndex worker_id,
        RS_WorldModuleWeakReference<RS_WorldWorker> worker,
        const RS_WorldWorkerConfig &config
    );

    /**
     * @brief Record the local server that started, so the world's messages and status reach it.
     */
    void registerLocalServer(RS_WorldModuleWeakReference<RS_WorldLocalServer> server);

    /**
     * @brief Record a remote server that started, so the world's messages and status reach it.
     * @return The id the server names itself by when it admits a user.
     */
    RIndex registerRemoteServer(RS_WorldModuleWeakReference<RS_WorldRemoteServer> server);

    /*****************************************************************
     * Admission actions
     *****************************************************************/
    /**
     * @brief Admit a user by password, the local user by its name alone, and record which server
     *        serves it.
     * @return Whether the user is admitted, what kind it is and what the world is at, or why it is
     *         refused.
     */
    RS_WorldUserAdmission admitUser(
        const std::string &user_name,
        const std::string &password,
        RSE_WorldServerType server_type,
        RIndex server_id
    );

    /**
     * @brief Forget an admitted user and remove everything it holds, dependents first. The root
     *        user is only forgotten.
     */
    void releaseUser(const std::string &user_name);

    /**
     * @brief Whether a user of this name is admitted.
     */
    bool isUserAdmitted(const std::string &user_name);

    /*****************************************************************
     * User actions
     *****************************************************************/
    std::string getWorldName(const std::string &user_name);

    /**
     * @brief Pause, resume or terminate the world.
     * @throws RS_InvalidAccessException when the user is not an administrator.
     */
    void controlWorld(const std::string &user_name, RSE_WorldSupervisorControlType control_type);

    /**
     * @brief Take a user's transaction: lock its rows, check it, hand each part to its
     *        participant. Called by the user, never by a handle.
     * @details Blocks until the supervisor is started. The result the transaction owes is
     * delivered to the user once it is finished. A transaction still waiting when the world ends
     * is dropped with no result: the world's end status tells every server.
     * @throws RS_ClosedException when the world has ended.
     */
    void submitTransaction(const std::string &user_name, RS_WorldTransaction transaction);

    /**
     * @brief Snapshot the world as a characterization, its recorders and controllers among them.
     * @throws RS_InvalidAccessException when the user is not an administrator.
     */
    rsc::RSC_World getWorldRSC(const std::string &user_name);

    /**
     * @brief Every name standing in the world.
     */
    RS_WorldCharacterizationNames getWorldCharacterizationNames(const std::string &user_name);

    /**
     * @brief Every name the user may modify: the whole world for an administrator, else its own.
     */
    RS_WorldCharacterizationNames getModifiableCharacterizationNames(const std::string &user_name);

    /**
     * @brief Every name the user holds.
     */
    RS_WorldCharacterizationNames getOwnedCharacterizationNames(const std::string &user_name);

    /**
     * @brief What the named characterization is built on, one level.
     * @throws RS_NotFoundException when no characterization carries the name.
     * @throws RS_InvalidAccessException when the user neither holds the name nor administers.
     */
    std::vector<RS_WorldCharacterizationName> findDirectDependencies(
        const std::string &user_name,
        const RS_WorldCharacterizationName &characterization_name
    );

    /**
     * @brief What is built on the named characterization, one level.
     * @throws RS_NotFoundException when no characterization carries the name.
     * @throws RS_InvalidAccessException when the user neither holds the name nor administers.
     */
    std::vector<RS_WorldCharacterizationName> findDirectDependents(
        const std::string &user_name,
        const RS_WorldCharacterizationName &characterization_name
    );

    /**
     * @brief The named characterization and everything built on it, dependents first, so
     *        removing in that order breaks nothing.
     * @throws RS_NotFoundException when no characterization carries the name.
     * @throws RS_InvalidAccessException when the user neither holds the name nor administers.
     */
    std::vector<RS_WorldCharacterizationName> findRemovalOrder(
        const std::string &user_name,
        const RS_WorldCharacterizationName &characterization_name
    );

    /**
     * @brief Returns the characterization variant of the name's kind.
     * @throws RS_NotFoundException when no characterization carries the name.
     */
    RS_Any findCharacterization(
        const std::string &user_name,
        const RS_WorldCharacterizationName &characterization_name
    );

    /**
     * @brief Returns the global id of the name, RS_NULL_INDEX when absent.
     */
    RGid findCharacterizationGID(
        const std::string &user_name,
        const RS_WorldCharacterizationName &characterization_name
    );

    /**
     * @brief Returns the name of a global id of the kind, empty when absent.
     */
    std::string
    findCharacterizationName(const std::string &user_name, RSE_WorldRSCType rsc_type, RGid gid);

    /**
     * @brief Whether the entity is frozen, false when no entity carries the name.
     */
    bool isEntityFrozen(const std::string &user_name, const std::string &name);

    /*****************************************************************
     * Sentinel actions
     *****************************************************************/
    /**
     * @brief Take back every transaction in flight that touches one of the workers, and
     *        hold every new one touching them until they are resumed.
     * @details Returns once every participant of those transactions has let them go. The tasks
     * they owed fail naming the reason.
     */
    void interruptWorkers(const std::vector<RIndex> &worker_ids, const std::string &reason);

    /**
     * @brief Remove the names and everything built on them from the worker, on the kernel first
     *        and then on the io manager, and forget them in the database.
     * @return Every name removed.
     */
    std::vector<RS_WorldCharacterizationName> purge(
        RIndex worker_id,
        const std::vector<RS_WorldCharacterizationName> &names,
        const std::string &reason
    );

    /**
     * @brief Log the reason, mark every worker ended and terminate it with the end status.
     */
    void terminateWorld(RSE_WorldStatus end_status, const std::string &reason);

    /**
     * @brief Let transactions touching the workers through again, retrying the held ones.
     */
    void resumeWorkers(const std::vector<RIndex> &worker_ids);

    /*****************************************************************
     * Worker actions
     *****************************************************************/
    /**
     * @brief Take one participant's vote on its part of a transaction, and decide the transaction
     *        once every part has voted. A vote on a transaction no longer in flight is dropped.
     */
    void reportTransactionPart(
        RIndex worker_id,
        RSE_WorldTransactionParticipantType participant_type,
        RS_WorldTransactionReport report
    );

    /**
     * @brief Take notice that a participant closed. The kernel manager closing ends its worker,
     *        so everything still waiting on it is refused as terminated.
     */
    void
    reportParticipantClosed(RIndex worker_id, RSE_WorldTransactionParticipantType participant_type);

    /**
     * @brief Take notice that a worker ran to its end, and permit it to exit once every worker
     *        has.
     */
    void requestExit(RIndex worker_id);

    /**
     * @brief Append the messages a worker logged to the world's log and deliver them to
     *        every user.
     */
    void reportMessages(RIndex worker_id, const std::vector<RS_WorldMessage> &messages);

    /**
     * @brief Record the status a worker's world reached and deliver it to every user and server.
     *        An end status marks the worker ended and closes every message log.
     */
    void
    reportWorldStatus(RIndex worker_id, RSE_WorldStatus status, const std::string &status_info);

    /**
     * @brief Take a worker's runtime numbers, memory and counts, as it reports them once a second,
     *        and deliver them to every server.
     */
    void
    reportWorldInfo(RIndex worker_id, const std::unordered_map<std::string, std::string> &info);

   private:
    /// One command of a submitted transaction, with what the checks and the verdict need.
    struct SubmittedCommand {
        RS_WorldCommand command;

        /// Name the command creates, changes or removes; empty for a simulation change.
        RS_WorldCharacterizationName name;

        /// Names the command's characterization is built on, read off the characterization.
        std::vector<RS_WorldCharacterizationName> dependencies;

        /// What the task is answered with, set when the transaction is finished.
        RS_WorldTaskData result;
    };

    /// The part of a transaction one participant runs, and its vote on it.
    struct TransactionPart {
        /// The worker the participant belongs to.
        RIndex worker_id = RS_NULL_INDEX;

        /// Which participant of that worker.
        RSE_WorldTransactionParticipantType participant_type =
            RSE_WORLD_TRANSACTION_PARTICIPANT_KERNEL_MANAGER;

        /// Places of the part's commands in the transaction, in the order they go.
        std::vector<RIndex> command_indices;

        /// Whether the participant has voted.
        bool has_reported = false;

        /// The vote, once the participant has reported.
        RS_WorldTransactionReport report;
    };

    /// One transaction from submit to finish.
    struct SubmittedTransaction {
        /// Id of this supervisor's own, also the age in the lock table.
        RBigIndex id = RS_NULL_BIG_INDEX;

        /// Id the user knows the transaction by. Its result carries it back.
        RBigIndex user_transaction_id = RS_NULL_BIG_INDEX;

        std::string user_name;
        std::vector<SubmittedCommand> commands;

        /// Every name the transaction touches, the union over its commands.
        std::vector<RS_WorldCharacterizationName> rows;

        /// One part per participant the transaction touches, in participant order.
        std::vector<TransactionPart> parts;

        /// The decision, once every part has voted.
        bool is_committed = false;
    };

    /// A registered worker: where it stands, and the last status its world reported.
    struct Worker {
        RS_WorldModuleWeakReference<RS_WorldWorker> worker;
        std::string name;
        RSE_WorldWorkerState state = RSE_WORLD_WORKER_UNSYNCED;
        RSE_WorldStatus status = RSE_WORLD_PENDING;
        std::string status_info;
        bool has_requested_exit = false;

        /// The worker's runtime numbers as last reported, keyed by info name.
        std::unordered_map<std::string, std::string> info;
    };

    /// One admitted user: what kind it is and which server serves it.
    struct AdmittedUser {
        RSE_WorldUserType user_type = RSE_WORLD_USER_TYPE_REGULAR;
        RSE_WorldServerType server_type = RSE_WORLD_SERVER_LOCAL;
        RIndex server_id = RS_NULL_INDEX;
    };

    /// The servers to deliver to.
    struct Servers {
        RS_WorldModuleWeakReference<RS_WorldLocalServer> local;
        std::vector<RS_WorldModuleWeakReference<RS_WorldRemoteServer>> remotes;
    };

    std::shared_ptr<logging::logger> _logger;
    std::unique_ptr<RS_RSCValidator> _validator;
    std::unique_ptr<RS_WorldSupervisorDatabase> _database;
    RS_WorldSupervisorLockTable _lock_table;

    /// Hands out every gid. Taken in start, given up in free.
    RS_WorldModuleWeakReference<RS_WorldServiceIdGenerator> _id_generator;

    /// Holds every committed characterization. Taken in start, given up in free.
    RS_WorldModuleWeakReference<RS_WorldServiceCharacterizationStore> _characterization_store;

    /// The world's message log, every worker's messages and the supervisor's own in order.
    std::unique_ptr<RS_WorldMessageLog> _message_log;

    /// The loaded world no worker has been given yet.
    std::unique_ptr<rsc::RSC_World> _unassigned_world;

    /// Every registered worker, keyed by id.
    std::unordered_map<RIndex, Worker> _workers;

    /// Guards the workers and the unassigned world.
    std::mutex _worker_mutex;

    /// The local server, once registered.
    RS_WorldModuleWeakReference<RS_WorldLocalServer> _local_server;

    /// Every registered remote server, at the id it was given.
    std::vector<RS_WorldModuleWeakReference<RS_WorldRemoteServer>> _remote_servers;

    /// Guards the servers.
    std::mutex _server_mutex;

    /// Every admitted user, keyed by name.
    std::unordered_map<std::string, AdmittedUser> _admitted_users;

    /// Guards the admitted users.
    std::mutex _admitted_user_mutex;

    /// Transactions that could not take their rows or wait for a worker to be ready, oldest first.
    std::deque<SubmittedTransaction> _suspended_transactions;

    /// Transactions the participants hold prepared or are preparing, keyed by id.
    std::unordered_map<RBigIndex, SubmittedTransaction> _in_flight_transactions;

    /// Next id handed out; ids double as age for the lock table.
    RBigIndex _next_transaction_id = 0;

    bool _is_started = false;

    /// Whether the supervisor stopped, so a submit fails at once.
    bool _is_stopped = false;

    /// Guards every transaction container, the lock table and the two flags.
    std::mutex _transaction_mutex;

    /// Notified when the supervisor starts or stops.
    std::condition_variable _transaction_cv;

    /**
     * @brief Throws unless the user is an administrator.
     * @throws RS_InvalidAccessException when it is not.
     */
    void _requireAdministrator(const std::string &user_name, const char *what) const;

    /**
     * @brief Throws unless the name is recorded and the user holds it or is an administrator.
     * @throws RS_NotFoundException when no characterization carries the name.
     * @throws RS_InvalidAccessException when the user neither holds the name nor administers.
     */
    void _checkCharacterizationAccess(
        const std::string &user_name,
        const RS_WorldCharacterizationName &characterization_name
    ) const;

    /**
     * @brief The reference of a worker, empty when none carries the id.
     */
    RS_WorldModuleWeakReference<RS_WorldWorker> _findWorker(RIndex worker_id);

    /**
     * @brief Whether the local worker's world last reported running or paused.
     */
    bool _isWorldLive();

    /**
     * @brief Mark a worker ended, and terminate it with the end status and the reason.
     */
    void _endWorker(RIndex worker_id, RSE_WorldStatus end_status, const std::string &reason);

    /**
     * @brief Every server, copied under the server mutex.
     */
    Servers _getServers();

    /**
     * @brief Build the controller route from the database and the admitted users, and hand it to
     *        every worker that has not ended.
     */
    void _pushRouteOfController();

    /**
     * @brief Read each command's name and dependencies, the transaction's rows and its parts.
     */
    SubmittedTransaction
    _prepareTransaction(const std::string &user_name, RS_WorldTransaction &&transaction);

    /**
     * @brief Draw a gid from the id generator for every add, and give every update the gid of its
     *        name, from an earlier add of this transaction or from the database.
     * @throws RS_CommunicationException when the id generator is gone.
     */
    void _assignTransactionCommandGids(SubmittedTransaction &transaction);

    /**
     * @brief The state the transaction's workers hold it to: ended when any has ended, else
     *        unsynced or interrupted when any is, else synced.
     */
    RSE_WorldWorkerState _getTransactionWorkerState(const SubmittedTransaction &transaction);

    /**
     * @brief Try to take the rows, check under them, then hand each part to its participant, or
     *        suspend when the rows are held.
     * @return Whether the transaction released rows, so suspended ones may be retried.
     */
    bool _trySubmitTransaction(
        SubmittedTransaction &&transaction,
        std::deque<SubmittedTransaction> &suspended,
        std::vector<SubmittedTransaction> &finished
    );

    /**
     * @brief Run every check on a transaction whose rows are held, in command order.
     * @return The refusal and the place of the refused command, or a refusal with an empty error
     *         when nothing is refused.
     */
    RS_WorldTaskDataFailed
    _checkTransactionUnderLocks(const SubmittedTransaction &transaction, RIndex &failed_index);

    /**
     * @brief Retry every suspended transaction oldest first, until a pass releases nothing. One
     *        touching a worker that is not synced stays suspended, one touching an ended worker
     *        is refused.
     */
    void _retrySuspendedTransactions(std::vector<SubmittedTransaction> &finished);

    /**
     * @brief Commit a transaction whose every part voted yes on every participant, writing it into
     *        the database first, or roll it back on every participant that voted yes, then fill
     *        its results and release its rows.
     */
    void _decideTransaction(SubmittedTransaction &transaction);

    /**
     * @brief Set every command's result from the votes of the parts.
     */
    void _fillTransactionResults(SubmittedTransaction &transaction);

    /**
     * @brief Set the refused command's result to the refusal and every other to rolled back
     *        naming that refusal. RS_NULL_INDEX refuses every command.
     */
    void _refuseTransaction(
        SubmittedTransaction &transaction,
        RIndex failed_index,
        const RS_WorldTaskDataFailed &refusal
    );

    /**
     * @brief Write a committed transaction into the database, in command order.
     */
    void _writeTransactionToDatabase(const SubmittedTransaction &transaction);

    /**
     * @brief Deliver the result of a finished transaction to its user. Run outside the
     *        transaction mutex.
     */
    void _deliverTransactionResult(const SubmittedTransaction &transaction);

    /**
     * @brief The committed characterization under a name, empty when the store holds none.
     * @throws RS_CommunicationException when the store is gone.
     */
    RS_Any _getCharacterization(const RS_WorldCharacterizationName &name);

    /**
     * @brief Write a committed characterization into the store, logging nothing when the store
     *        is gone.
     */
    void _putCharacterization(const RS_WorldCharacterizationName &name, RS_Any characterization);

    /**
     * @brief Drop a characterization from the store, logging nothing when the store is gone.
     */
    void _removeCharacterization(const RS_WorldCharacterizationName &name);

    /**
     * @brief Deliver messages to every server.
     */
    void _deliverMessages(const std::vector<RS_WorldMessage> &messages);

    /**
     * @brief Append a message of the supervisor's own to the world's log and deliver it.
     */
    void _postMessage(RSE_WorldMessageLevel level, const std::string &text);

    /**
     * @brief The participant that runs the command kind: the io manager for a recorder or
     *        controller command, the kernel manager for every other.
     */
    static RSE_WorldTransactionParticipantType _getCommandParticipantType(
        RSE_WorldCommandType type
    );

    /**
     * @brief Whether the command kind adds or updates a characterization.
     */
    static bool _isAddCommand(RSE_WorldCommandType type);

    /**
     * @brief The name a command creates, changes or removes.
     */
    static RS_WorldCharacterizationName _getCommandName(const RS_WorldCommand &command);

    /**
     * @brief The names a command's characterization is built on, read off its fields.
     */
    static std::vector<RS_WorldCharacterizationName> _getCommandDependencies(
        const RS_WorldCommand &command
    );

    /**
     * @brief Validate the characterization an add or update carries with the validator.
     * @throws RS_InvalidCharacterizationException when the characterization does not hold up.
     */
    static void _validateCommandRSC(RS_RSCValidator &validator, const RS_WorldCommand &command);
};

}  // namespace rise

#endif  // RS_WORLD_SUPERVISOR_H
