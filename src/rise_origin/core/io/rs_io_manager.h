// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_IO_MANAGER_H
#define RS_IO_MANAGER_H

#include <atomic>
#include <condition_variable>
#include <functional>
#include <future>
#include <list>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "rise_origin/core/common/rs_world_module.h"
#include "rise_origin/core/common/rs_world_record_batch.h"
#include "rise_origin/core/common/rs_world_transaction.h"
#include "rise_origin/core/rs_world_def.h"
#include "rise_origin/core/rs_world_handle.h"
#include "rise_origin/rsc/rsc_world.h"
#include "rise_origin/utils/concurrency/rs_mailbox.h"
#include "rise_origin/utils/concurrency/rs_thread_pool.h"
#include "rise_origin/utils/memory/rs_device.h"
#include "rise_origin/utils/rs_def.h"
#include "rise_origin/utils/rs_logging.h"
#include "rs_io_recorder.h"

namespace rise {

/**
 * @brief Stage of a transaction the io manager runs.
 */
RS_ENUM(
    RSE_IOTransactionStage,
    RIndex,
    (RSE_IO_TRANSACTION_QUEUED, 0),
    (RSE_IO_TRANSACTION_PREPARING, 1),
    (RSE_IO_TRANSACTION_BUILDING, 2),
    (RSE_IO_TRANSACTION_PREPARED, 3)
)

/**
 * @brief Owner of the recorders and controllers of one world.
 * @details Work on a recorder or controller splits in two phases, as in the kernel manager.
 * Prepare runs in slices on the stepping thread: an add puts the entry in its table and builds
 * its recorder on the thread pool, a removal takes the entry out of its table into the
 * transaction's staging. Commit
 * finishes every recorder taken out; rollback puts every entry back where it was. A reader reads
 * the committed tables. They change only at a commit. Records are written on the manager's own
 * thread pool from a batch that owns its memory, and a recorder is finished only once no write
 * is running.
 */
class RS_IOManager : public RS_WorldTransactionParticipant {
   public:
    RS_IOManager() = default;

    /**
     * @brief Take the message sink and the thread pool. Starts no thread.
     * @param max_build_task_num How many transactions may build a recorder at the same time.
     * @param max_active_task_num How many transactions may be started and not yet flushed or
     *        rolled back at the same time.
     * @param max_task_threads How many threads the record writes may use.
     */
    void init(
        std::function<void(RSE_WorldMessageLevel, const std::string &)> message_sink = {},
        RSize max_build_task_num = 2,
        RSize max_active_task_num = 4,
        RSize max_task_threads = 8
    );

    /**
     * @brief Start nothing. The io manager has no thread of its own.
     */
    void start();

    /**
     * @brief Roll back every running transaction without a report and close the mailboxes.
     *        Idempotent.
     */
    void stop();

    /**
     * @brief Finish every recorder and free the tables. Idempotent.
     */
    void free();

    /**
     * @brief Run the commands to completion on the calling thread, prepare and flush in one go,
     *        and return a report per command. The first failure rolls the whole load back.
     * @details For loading a world that no transaction has reached yet. Nothing votes and nothing
     * waits for a decision.
     */
    std::vector<RS_WorldCommandReport> load(const std::vector<RS_WorldCommand> &commands);

    /*****************************************************************
     * Transaction methods
     *****************************************************************/
    /**
     * @brief Run slices of the running transactions until the time budget in seconds is used or
     *        none has work to do.
     * @details Called by the stepping thread only. A slice is one command, one build started or
     * collected, one flush or one rollback. At least one slice runs when a transaction has work to
     * do.
     */
    void step(RBigFloat time_budget);

    /**
     * @brief Post one transaction to prepare. Returns at once. A stopped manager drops it.
     */
    void submitTransaction(RS_WorldTransaction transaction) override;

    /**
     * @brief Block until a transaction is prepared or refused, then take its report. Returns false
     *        once the report mailbox is closed and empty.
     */
    bool takeTransactionReport(RS_WorldTransactionReport &report) override;

    /**
     * @brief Post the decision to flush a prepared transaction. Returns at once.
     */
    void commitTransaction(RBigIndex id) override;

    /**
     * @brief Post the decision to roll back a prepared transaction. Returns at once.
     */
    void rollbackTransaction(RBigIndex id) override;

    /**
     * @brief Take back the transactions whatever state they are in, and return once none of them
     *        remains: a queued one is refused, a preparing one is rolled back once its running
     *        build has ended, a prepared one is rolled back.
     * @return The ids actually taken back.
     */
    std::vector<RBigIndex> cancelTransactions(const std::vector<RBigIndex> &ids) override;

    /**
     * @brief Take the named recorders and controllers out of their tables at once, outside any
     *        transaction, finishing every recorder among them.
     * @details Called by the stepping thread only. Every decided transaction is flushed or rolled
     * back first.
     * @return Every name removed.
     */
    std::vector<RS_WorldCharacterizationName> purge(
        const std::vector<RS_WorldCharacterizationName> &names
    ) override;

    /*****************************************************************
     * Recorder methods
     *****************************************************************/
    /**
     * @brief Write a batch to its recorders on the thread pool, one task per recorder, and hand
     *        back the futures of those tasks. Returns at once.
     */
    RS_MultiFuture<void> writeRecords(RS_WorldRecordBatch batch);

    /*****************************************************************
     * Controller methods
     *****************************************************************/
    /**
     * @brief Snapshot the committed controller names and the device each reads on, the run device
     *        for a local controller asking for device readout and the host for every other.
     */
    std::unordered_map<std::string, RS_DeviceLocation> getControllerDevices(
        const RS_DeviceLocation &run_device
    );

    /**
     * @brief Snapshot the names of the committed controllers routed to the remote sink.
     */
    std::unordered_set<std::string> getRemoteControllerNames();

   private:
    /*****************************************************************
     * Types
     *****************************************************************/
    /// One recorder in the table, or taken out of it by a transaction.
    struct Recorder {
        rsc::RSC_RecorderVariant rsc;
        RGid gid = RS_NULL_GID;
        std::shared_ptr<RS_IORecorder> instance;
    };

    /// One controller in the table, or taken out of it by a transaction.
    struct Controller {
        rsc::RSC_ControllerVariant rsc;
        RGid gid = RS_NULL_GID;
    };

    /// One change a transaction records now and finishes or undoes at its flush or rollback.
    struct PendingChange {
        /// Kind of the change.
        RSE_WorldCommandType type = RSE_WORLD_COMMAND_ADD_RECORDER;

        /// Name of the entry the change is about.
        std::string name;

        /// The recorder a removal took out of the table.
        Recorder recorder;

        /// The controller a removal took out of the table.
        Controller controller;
    };

    /// A decision of the supervisor on a transaction.
    struct TransactionDecision {
        /// Id of the transaction.
        RBigIndex id = RS_NULL_BIG_INDEX;

        /// The decision.
        RSE_WorldTransactionDecision decision = RSE_WORLD_TRANSACTION_DECISION_NONE;
    };

    /// Everything one transaction holds while it runs, dropped when it has landed.
    struct StagingTransaction {
        /// Changes in the order they were recorded.
        std::vector<PendingChange> pending_changes;

        /// The recorder the last command constructed, until its build is done.
        std::shared_ptr<RS_IORecorder> building_recorder;
    };

    /// A transaction from its arrival until it is flushed or rolled back.
    struct RunningTransaction {
        /// The transaction as the supervisor submitted it.
        RS_WorldTransaction transaction;

        /// Changes its commands recorded so far.
        StagingTransaction staging;

        /// Report of the commands run so far.
        RS_WorldTransactionReport report;

        /// Stage the transaction is in.
        RSE_IOTransactionStage stage = RSE_IO_TRANSACTION_QUEUED;

        /// Index of the command to run next.
        RIndex next_command_index = 0;

        /// Decision of the supervisor, none until it arrives.
        RSE_WorldTransactionDecision decision = RSE_WORLD_TRANSACTION_DECISION_NONE;

        /// The build of the recorder its last command constructed, invalid when no build is
        /// running.
        std::future<void> build_future;
    };

    /*****************************************************************
     * Data
     *****************************************************************/
    std::shared_ptr<logging::logger> _logger;
    std::shared_ptr<RS_ThreadPool> _thread_pool;

    /// Number of transactions that may build a recorder at the same time.
    RSize _max_build_task_num = 2;

    /// Number of transactions that may be started and not yet flushed or rolled back at the same
    /// time.
    RSize _max_active_task_num = 4;

    /// Number of threads the record writes may use.
    RSize _max_task_threads = 8;

    /// Whether stop was called.
    std::atomic<bool> _is_closed = {false};

    /// Transactions posted by the supervisor, waiting for the next step.
    RS_Mailbox<RS_WorldTransaction> _submitted_transaction_mailbox;

    /// Decisions posted by the supervisor, waiting for the next step.
    RS_Mailbox<TransactionDecision> _transaction_decision_mailbox;

    /// Reports of prepared and refused transactions, waiting for a reader.
    RS_Mailbox<RS_WorldTransactionReport> _transaction_report_mailbox;

    /// Transactions in arrival order.
    std::list<RunningTransaction> _running_transactions;

    /// Mutex of the running transactions and of the two tables a slice reads or writes.
    std::mutex _running_transaction_mutex;

    /// Message sink where output are given to
    std::function<void(RSE_WorldMessageLevel, const std::string &)> _message_sink;

    /// Recorders, keyed by name.
    std::unordered_map<std::string, Recorder> _recorders;

    /// Controllers, keyed by name.
    std::unordered_map<std::string, Controller> _controllers;

    /// Committed recorders, keyed by name. Only the stepping thread reads and writes them.
    std::unordered_map<std::string, std::shared_ptr<RS_IORecorder>> _committed_recorders;

    /// Committed controllers, keyed by name. Only the stepping thread reads and writes them.
    std::unordered_map<std::string, rsc::RSC_ControllerVariant> _committed_controllers;

    /// Write tasks still running on the thread pool, which a finish waits out.
    RSize _running_write_num = 0;
    std::mutex _running_write_mutex;
    std::condition_variable _running_write_cv;

    /*****************************************************************
     * Running transactions
     *****************************************************************/
    /**
     * @brief Take the posted decisions and transactions into the running transactions.
     */
    void _takeMailboxes();

    /**
     * @brief Find the next transaction with work to do, returning the end when there is none.
     * @details A decided transaction comes first, then the others in turn. A queued transaction
     * starts only while fewer than _max_active_task_num are started.
     */
    std::list<RunningTransaction>::iterator _findRunnableTransaction();

    /**
     * @brief Run one slice of a transaction: one command, one build started or collected, one flush
     *        or one rollback.
     */
    void _stepRunningTransaction(std::list<RunningTransaction>::iterator transaction);

    /**
     * @brief Roll back what a transaction has done so far. A queued one has done nothing.
     */
    void _rollbackRunningTransaction(std::list<RunningTransaction>::iterator transaction);

    /**
     * @brief Roll a transaction back, report every command not run yet with the reason, and drop
     *        the transaction.
     */
    void _abortRunningTransaction(
        std::list<RunningTransaction>::iterator transaction,
        const std::string &reason
    );

    /**
     * @brief Post one report and wake a waiting reader.
     */
    void _pushTransactionReport(RS_WorldTransactionReport report);

    /*****************************************************************
     * Command bodies
     *****************************************************************/
    /**
     * @brief Run one command against the staging and return its report.
     * @throws RS_BaseException from the command, which fails the whole transaction.
     */
    RS_WorldCommandReport _runCommand(const RS_WorldCommand &command, StagingTransaction &staging);

    /**
     * @brief Construct a recorder from the variant, put it in the table and record it to build.
     * @throws RS_InvalidCharacterizationException if this build has no recorder for the variant.
     * @throws RS_DuplicateException if a recorder already carries the name.
     */
    RS_WorldCommandReport
    _addRecorder(const rsc::RSC_RecorderVariant &recorder, RGid gid, StagingTransaction &staging);

    /**
     * @brief Take the named recorder out of the table into the staging, still open.
     * @throws RS_NotFoundException if no recorder carries the name.
     */
    RS_WorldCommandReport _removeRecorder(const std::string &name, StagingTransaction &staging);

    /**
     * @brief Build a constructed recorder.
     * @throws RS_InvalidCharacterizationException if the recorder cannot open its storage.
     */
    static void _buildRecorder(const std::shared_ptr<RS_IORecorder> &recorder);

    /**
     * @brief Put a controller from the variant in the table.
     * @throws RS_DuplicateException if a controller already carries the name.
     */
    RS_WorldCommandReport _addController(
        const rsc::RSC_ControllerVariant &controller,
        RGid gid,
        StagingTransaction &staging
    );

    /**
     * @brief Take the named controller out of the table into the staging.
     * @throws RS_NotFoundException if no controller carries the name.
     */
    RS_WorldCommandReport _removeController(const std::string &name, StagingTransaction &staging);

    /*****************************************************************
     * Staging, flush and rollback
     *****************************************************************/
    /**
     * @brief Put every recorded change into the committed tables, finish every recorder a removal
     *        took out and drop the staging.
     */
    void _flushTransaction(StagingTransaction &staging);

    /**
     * @brief Undo every recorded change in reverse: an added entry is taken out and a recorder
     * among them finished, a removed entry is put back.
     */
    void _rollbackTransaction(StagingTransaction &staging);

    /**
     * @brief Block until no write task runs.
     */
    void _waitForRunningWrites();
};

}  // namespace rise

#endif  // RS_IO_MANAGER_H
