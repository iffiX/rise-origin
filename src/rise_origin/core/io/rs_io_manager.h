// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_IO_MANAGER_H
#define RS_IO_MANAGER_H

#include <atomic>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <queue>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "rise_origin/core/common/rs_world_module.h"
#include "rise_origin/core/common/rs_world_record_batch.h"
#include "rise_origin/core/common/rs_world_transaction.h"
#include "rise_origin/core/rs_world_def.h"
#include "rise_origin/core/rs_world_handle.h"
#include "rise_origin/rsc/rsc_world.h"
#include "rise_origin/utils/concurrency/rs_thread_pool.h"
#include "rise_origin/utils/memory/rs_device.h"
#include "rise_origin/utils/rs_def.h"
#include "rise_origin/utils/rs_logging.h"
#include "rs_io_recorder.h"

namespace rise {

/**
 * @brief Owner of the recorders and controllers of one world.
 * @details Work on a recorder or controller splits in two phases, as in the kernel manager.
 * Prepare runs on the commit thread: an add builds the entry and puts it in its table, a removal
 * takes the entry out of its table into the transaction's staging. Commit finishes every recorder
 * taken out; rollback puts every entry back where it was. The commit thread holds command
 * execution from prepare to the decision, so a reader that pauses command execution never sees a
 * table in the middle of a transaction. Records are written on the manager's own thread pool from
 * a batch that owns its memory, and a recorder is finished only once no write is running.
 */
class RS_IOManager : public RS_WorldTransactionParticipant {
   public:
    RS_IOManager() = default;

    /**
     * @brief Take the message sink and the thread pool. Starts no thread.
     */
    void init(std::function<void(RSE_WorldMessageLevel, const std::string &)> message_sink = {});

    /**
     * @brief Start the commit thread.
     */
    void start();

    /**
     * @brief Let the commit thread roll back what it holds, refuse every queued transaction and
     *        leave. Idempotent.
     */
    void stop();

    /**
     * @brief Join the commit thread, finish every recorder and free the tables. Idempotent.
     */
    void free();

    /**
     * @brief Run the commands to completion on the calling thread, prepare and flush in one go,
     *        and return a report per command. The first failure rolls the whole load back.
     * @details For loading a world that no transaction has reached yet. Nothing votes and nothing
     * waits for a decision.
     */
    std::vector<RS_WorldCommandReport> load(const std::vector<RS_WorldCommand> &commands);

    /**
     * @brief Pause/resume command execution.
     */
    void pauseCommandExecution();
    void resumeCommandExecution();

    /*****************************************************************
     * Transaction methods
     *****************************************************************/
    /**
     * @brief Queue one transaction to prepare. Returns at once.
     */
    void submitTransaction(RS_WorldTransaction transaction) override;

    /**
     * @brief Block until a transaction is prepared or refused, then take its report. False once the
     * commit thread has closed, which is how a reader learns there is nothing more to wait for.
     */
    bool takeTransactionReport(RS_WorldTransactionReport &report) override;

    /**
     * @brief Let the commit thread flush the transaction it holds prepared. Returns at once.
     */
    void commitTransaction(RBigIndex id) override;

    /**
     * @brief Let the commit thread roll back the transaction it holds prepared. Returns at once.
     */
    void rollbackTransaction(RBigIndex id) override;

    /**
     * @brief Take back the transactions whatever state they are in, and return once none of them
     *        is held: a queued one is refused, a preparing one stops at its next command and rolls
     *        back, a prepared one is rolled back.
     * @return The ids actually taken back.
     */
    std::vector<RBigIndex> cancelTransactions(const std::vector<RBigIndex> &ids) override;

    /**
     * @brief Take the named recorders and controllers out of their tables at once, outside any
     *        transaction, finishing every recorder among them.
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
     * @brief Snapshot the registered controller names and the device each reads on, the run device
     *        for a local controller asking for device readout and the host for every other.
     */
    std::unordered_map<std::string, RS_DeviceLocation> getControllerDevices(
        const RS_DeviceLocation &run_device
    );

    /**
     * @brief Snapshot the names of the controllers routed to the remote sink.
     */
    std::unordered_set<std::string> getRemoteControllerNames();

   private:
    /*****************************************************************
     * Types
     *****************************************************************/
    // RAII scope raising the command execution depth for one transaction, released on every exit
    // path.
    struct CommandExecutionScope {
        RS_IOManager *manager;
        CommandExecutionScope(RS_IOManager *manager) : manager(manager) {
            manager->_acquireCommandExecution();
        }
        ~CommandExecutionScope() { manager->_releaseCommandExecution(); }
    };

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

    /// Everything one transaction holds while it runs, dropped when it has landed.
    struct StagingTransaction {
        /// Changes in the order they were recorded.
        std::vector<PendingChange> pending_changes;
    };

    /*****************************************************************
     * Data
     *****************************************************************/
    std::shared_ptr<logging::logger> _logger;
    std::shared_ptr<RS_ThreadPool> _thread_pool;
    std::unique_ptr<std::thread> _io_commit_thread;

    /// Whether the commit thread was told to leave.
    std::atomic<bool> _is_closed = {false};

    /// Transactions waiting for the commit thread, oldest first.
    std::queue<RS_WorldTransaction> _transaction_queue;
    std::mutex _transaction_queue_mutex;
    std::condition_variable _transaction_queue_cv;
    bool _is_transaction_queue_closed = false;

    /// The transaction the commit thread runs, RS_NULL_BIG_INDEX between two.
    RBigIndex _running_transaction_id = RS_NULL_BIG_INDEX;

    /// Transactions taken back while the commit thread runs them, keyed by id.
    std::unordered_set<RBigIndex> _cancelled_transaction_ids;
    std::mutex _transaction_cancel_mutex;
    std::condition_variable _transaction_cancel_cv;

    /// The decision the commit thread waits for on the transaction it holds prepared.
    RBigIndex _decided_transaction_id = RS_NULL_BIG_INDEX;
    RSE_WorldTransactionDecision _transaction_decision = RSE_WORLD_TRANSACTION_DECISION_NONE;
    std::mutex _transaction_decision_mutex;
    std::condition_variable _transaction_decision_cv;

    /// Reports of prepared transactions waiting for a reader, oldest first.
    std::queue<RS_WorldTransactionReport> _report_queue;
    std::mutex _report_queue_mutex;
    std::condition_variable _report_queue_cv;
    bool _is_report_queue_closed = false;

    // Readers raise the pause count; the commit thread raises the execution depth for a whole
    // transaction. Readers wait while a transaction runs; the commit thread waits while paused.
    std::mutex _command_execution_mutex;
    std::condition_variable _command_execution_cv;
    RSize _command_pause_count = 0;
    RSize _command_execution_depth = 0;

    /// Message sink where output are given to
    std::function<void(RSE_WorldMessageLevel, const std::string &)> _message_sink;

    /// Recorders, keyed by name.
    std::unordered_map<std::string, Recorder> _recorders;

    /// Controllers, keyed by name.
    std::unordered_map<std::string, Controller> _controllers;

    /// Write tasks still running on the thread pool, which a finish waits out.
    RSize _running_write_num = 0;
    std::mutex _running_write_mutex;
    std::condition_variable _running_write_cv;

    /*****************************************************************
     * Command queue
     *****************************************************************/
    /**
     * @brief Run every queued transaction, one at a time, until closed.
     */
    void _ioCommitThreadFunc();

    /**
     * @brief Prepare one transaction start to end, report it, then flush it or roll it back on the
     * decision. A transaction that fails to prepare is rolled back without waiting.
     */
    void _runTransaction(const RS_WorldTransaction &transaction);

    /**
     * @brief Block until the supervisor decides on the transaction or the manager closes, which
     * counts as a rollback.
     */
    RSE_WorldTransactionDecision _waitForTransactionDecision(RBigIndex id);

    /**
     * @brief Queue one report and wake a waiting reader.
     */
    void _pushTransactionReport(RS_WorldTransactionReport report);

    /**
     * @brief Close the transaction queue and report every transaction still waiting on it as
     * rolled back.
     */
    void _closeTransactionQueue();

    /**
     * @brief Close the report queue and wake every waiting reader so it can leave.
     */
    void _closeReportQueue();

    /**
     * @brief Raise and drop the command execution depth, which readers wait on.
     */
    void _acquireCommandExecution();
    void _releaseCommandExecution();

    /*****************************************************************
     * Command bodies
     *****************************************************************/
    /**
     * @brief Run one command against the staging and answer for it, on the commit thread.
     * @throws RS_BaseException from the command, which fails the whole transaction.
     */
    RS_WorldCommandReport _runCommand(const RS_WorldCommand &command, StagingTransaction &staging);

    /**
     * @brief Build a recorder from the variant, start it and put it in the table.
     * @throws RS_InvalidCharacterizationException if this build has no recorder for the variant
     *         or the recorder cannot open its storage.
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
     * @brief Finish every recorder a removal took out and drop the staging.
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

/**
 * @brief RAII guard that pauses command execution for its lifetime.
 */
class RS_IOManagerCommandExecutionGuard {
   public:
    RS_IOManagerCommandExecutionGuard(RS_IOManager *io_manager) : _io_manager(io_manager) {
        io_manager->pauseCommandExecution();
    }

    ~RS_IOManagerCommandExecutionGuard() { _io_manager->resumeCommandExecution(); }

   private:
    RS_IOManager *_io_manager;
};

}  // namespace rise

#endif  // RS_IO_MANAGER_H
