// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_SUPERVISOR_H
#define RS_WORLD_SUPERVISOR_H

#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "rise_origin/core/rs_world.h"
#include "rise_origin/core/rs_world_def.h"
#include "rise_origin/core/rs_world_handle.h"
#include "rise_origin/core/common/rs_world_transaction.h"
#include "rise_origin/rsc/rs_rsc_validator.h"
#include "rise_origin/rsc/rsc_simulation.h"
#include "rise_origin/utils/rs_def.h"
#include "rs_world_supervisor_database.h"
#include "rs_world_supervisor_lock_table.h"
#include "rs_world_supervisor_transaction.h"
#include "rs_world_supervisor_user.h"

namespace rise {

/**
 * @brief Admits users, and runs every operation a user makes on the world under the user's name:
 *        the reads go to the tables holding the answer, and a transaction takes the row locks, is
 *        checked under them, is handed to every participant it touches, and is committed on all
 *        of them or rolled back on all of them from the votes that come back.
 * @details A transaction takes every row it touches or none, is checked only under those rows,
 * and releases them only after the database is written, so whoever takes the rows next reads a
 * database that already holds the transaction before it. A transaction that cannot take its rows
 * is suspended and retried oldest first whenever rows are released. No task is answered before
 * its transaction is finished. The kernel manager is the first participant and the io manager the
 * second, and a decision reaches them in that order, since the io manager's commit waits for a
 * recorder flush that waits for the kernel commit thread to leave its transaction.
 */
class RS_WorldSupervisor : public std::enable_shared_from_this<RS_WorldSupervisor> {
   public:
    RS_WorldSupervisor(
        std::shared_ptr<RS_World> world,
        const rsc::RSC_SimulationUserAuthenticationConstant &authentication
    );

    /**
     * @brief Join the monitor threads when stop() was not called.
     */
    ~RS_WorldSupervisor();

    RS_WorldSupervisor(const RS_WorldSupervisor &) = delete;
    RS_WorldSupervisor &operator=(const RS_WorldSupervisor &) = delete;

    /*****************************************************************
     * Life
     *****************************************************************/
    /**
     * @brief Start one monitor thread per participant and let submits through. Call once the
     *        kernel manager is inited, since its monitor reads its reports.
     */
    void start();

    /**
     * @brief Join the kernel manager's monitor thread, which leaves once the kernel commit thread
     *        has closed, then close every other participant and join its monitor thread.
     */
    void stop();

    /*****************************************************************
     * Users
     *****************************************************************/
    /**
     * @brief Whether a user of this name is admitted and still held.
     */
    bool isUserAdmitted(const std::string &user_name);

    /**
     * @brief Admit the local user, the root that built the world. Only the coordinator calls it.
     * @throws RS_InvalidAccessException when the local user is already admitted.
     */
    std::shared_ptr<RS_WorldSupervisorUser> admitLocalUser();

    /**
     * @brief Admit a user by password.
     * @throws RS_InvalidAccessException when the user is unknown, the password is wrong, the name
     *         is the local user's, which is never admitted by password, or the user is already
     *         admitted.
     */
    std::shared_ptr<RS_WorldSupervisorUser>
    admitUser(const std::string &user_name, const std::string &password);

    /*****************************************************************
     * User operations
     *****************************************************************/
    std::string getWorldName(const std::string &user_name);

    /**
     * @brief Returns the named piece of kernel information, empty when the world is not live.
     */
    std::string getWorldInfo(const std::string &user_name, const std::string &info_name);

    RSE_WorldStatus getWorldStatus(const std::string &user_name);

    /**
     * @brief Block until the status differs from last_status or the world ends, then return it.
     */
    RSE_WorldStatus
    waitForWorldStatusChange(const std::string &user_name, RSE_WorldStatus last_status);

    /**
     * @brief Pause, resume or terminate the world.
     * @throws RS_InvalidAccessException when the user is not an administrator.
     */
    void controlWorld(const std::string &user_name, RSE_WorldSupervisorControlType control_type);

    RS_WorldMessageLog &getMessageLog(const std::string &user_name);

    /**
     * @brief Take a user's transaction: lock its rows, check it, hand each part to its
     *        participant. Called by the user, never by a handle.
     * @details Blocks until the supervisor is started. Every task the transaction owes is
     * answered once it is finished, or at once when the kernel commit thread has closed.
     */
    void submitTransaction(const std::string &user_name, RS_WorldSupervisorTransaction transaction);

    /**
     * @brief Snapshot the world as a characterization, its recorders and controllers among them.
     * @throws RS_InvalidAccessException when the user is not an administrator.
     */
    rsc::RSC_World getWorldRSC(const std::string &user_name);

    /**
     * @brief List the names in the scope: every name, the names the user may modify, or the names
     *        it holds.
     */
    RS_WorldCharacterizationNames
    getCharacterizationNames(const std::string &user_name, RSE_WorldSupervisorNameScope name_scope);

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
     * @brief Returns the characterization variant of the name's kind, empty when the world is not
     *        live.
     * @throws RS_NotFoundException when no characterization carries the name.
     */
    RS_Any findCharacterization(
        const std::string &user_name,
        const RS_WorldCharacterizationName &characterization_name
    );

    /**
     * @brief Returns the global id of the name, RS_NULL_INDEX when absent.
     */
    RIndex findCharacterizationGID(
        const std::string &user_name,
        const RS_WorldCharacterizationName &characterization_name
    );

    /**
     * @brief Returns the name of a global id of the kind, empty when absent.
     */
    std::string
    findCharacterizationName(const std::string &user_name, RSE_WorldRSCType rsc_type, RIndex gid);

    /**
     * @brief Whether the entity is frozen, false when the world is not live.
     */
    bool isEntityFrozen(const std::string &user_name, const std::string &name);

   private:
    /// One command of a submitted transaction, with what the checks and the verdict need.
    struct SubmittedCommand {
        RS_WorldCommand command;

        /// Name the command creates, changes or removes; empty for a simulation change.
        RS_WorldCharacterizationName name;

        /// Names the command's characterization is built on, read off the characterization.
        std::vector<RS_WorldCharacterizationName> dependencies;

        std::promise<RS_WorldTaskData> promise;

        /// What the promise is answered with, set when the transaction is finished.
        RS_WorldTaskData result;
    };

    /// The part of a transaction one participant runs, and its vote on it.
    struct TransactionPart {
        /// Place of the participant in the participant list.
        RSize participant_index = 0;

        /// Places of the part's commands in the transaction, in the order they go.
        std::vector<RSize> command_indices;

        /// Whether the participant has voted.
        bool has_reported = false;

        /// The vote, once the participant has reported.
        RS_WorldTransactionReport report;
    };

    /// One transaction from submit to finish.
    struct SubmittedTransaction {
        RBigIndex id = RS_NULL_BIG_INDEX;
        std::string user_name;
        std::vector<SubmittedCommand> commands;

        /// Every name the transaction touches, the union over its commands.
        std::vector<RS_WorldCharacterizationName> rows;

        /// One part per participant the transaction touches, in participant order.
        std::vector<TransactionPart> parts;

        /// The decision, once every part has voted.
        bool is_committed = false;
    };

    std::shared_ptr<RS_World> _world;
    RS_RSCValidator _validator;
    RS_WorldSupervisorDatabase _database;
    RS_WorldSupervisorLockTable _lock_table;

    /// The kernel manager first, then the io manager; a decision reaches them in this order.
    std::vector<RS_WorldTransactionParticipant *> _participants;

    /// Every admitted user still held by someone, keyed by name.
    std::unordered_map<std::string, std::weak_ptr<RS_WorldSupervisorUser>> _admitted_users;

    /// Guards the admitted users.
    std::mutex _admitted_user_mutex;

    /// Transactions that could not take their rows, oldest first.
    std::deque<SubmittedTransaction> _suspended_transactions;

    /// Transactions the participants hold prepared or are preparing, keyed by id.
    std::unordered_map<RBigIndex, SubmittedTransaction> _in_flight_transactions;

    /// Next id handed out; ids double as age for the lock table.
    RBigIndex _next_transaction_id = 0;

    bool _is_started = false;

    /// Whether the kernel commit thread has closed, so a submit fails at once.
    bool _is_kernel_commit_thread_closed = false;

    /// One per participant, reads its reports and decides transactions with them.
    std::vector<std::unique_ptr<std::thread>> _monitor_threads;

    /// Guards every transaction container, the lock table and the two flags.
    std::mutex _transaction_mutex;

    /// Notified when the supervisor starts or the kernel commit thread closes.
    std::condition_variable _transaction_cv;

    /**
     * @brief Take one participant's votes and decide every transaction whose last vote came in,
     *        until the participant closes. The kernel manager's monitor then fails everything
     *        still waiting, since its closing is the world ending.
     */
    void _monitorThreadFunc(RSize participant_index);

    /**
     * @brief Make the user and record it as admitted.
     * @throws RS_InvalidAccessException when a user of this name is still held.
     */
    std::shared_ptr<RS_WorldSupervisorUser>
    _admitUser(const std::string &user_name, RSE_WorldUserType user_type);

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
     * @brief Read each command's name and dependencies and the transaction's rows.
     */
    SubmittedTransaction
    _prepareTransaction(const std::string &user_name, RS_WorldSupervisorTransaction &&transaction);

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
     * @return The reason it is refused and the place of the refused command, or an empty reason.
     */
    std::string
    _checkTransactionUnderLocks(const SubmittedTransaction &transaction, RSize &failed_index);

    /**
     * @brief Retry every suspended transaction oldest first, until a pass releases nothing.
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
     * @brief Set the refused command's result to the reason and every other to aborted
     *        naming that reason.
     */
    void _refuseTransaction(
        SubmittedTransaction &transaction,
        RSize failed_index,
        const std::string &reason
    );

    /**
     * @brief Write a committed transaction into the database, in command order.
     */
    void _writeTransactionToDatabase(const SubmittedTransaction &transaction);

    /**
     * @brief Answer every promise of a finished transaction. Run outside the transaction mutex.
     */
    void _answerTransactionPromises(SubmittedTransaction &transaction);

    /**
     * @brief Place in the participant list of the participant that runs the command kind: the io
     *        manager for a recorder or controller command, the kernel manager for every other.
     */
    static RSize _getCommandParticipantIndex(RSE_WorldCommandType type);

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
