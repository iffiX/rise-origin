// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_LOCAL_SERVER_H
#define RS_WORLD_LOCAL_SERVER_H

#include <condition_variable>
#include <future>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "rise_origin/core/common/rs_world_message_log.h"
#include "rise_origin/core/common/rs_world_module.h"
#include "rise_origin/core/common/rs_world_status_receiver.h"
#include "rise_origin/core/common/rs_world_transaction.h"
#include "rise_origin/core/rs_world_callback.h"
#include "rise_origin/core/rs_world_controller.h"
#include "rise_origin/core/rs_world_def.h"
#include "rise_origin/core/rs_world_handle.h"
#include "rise_origin/core/supervisor/rs_world_supervisor.h"
#include "rise_origin/rsc/rsc_world.h"
#include "rise_origin/utils/data/rs_any.h"
#include "rise_origin/utils/rs_def.h"
#include "rise_origin/utils/rs_logging.h"

namespace rise {

class RS_WorldLocalHandle;
class RS_WorldWorker;

/**
 * @brief Serves the local user: speaks to the supervisor under its name, keeps the messages, the
 *        status and the tasks it waits on, and drives its controllers through the callback.
 * @details The local user is admitted in start and released in stop. Every call of its handle is
 * a method here that the supervisor runs under the user's name. A modification transaction is
 * assembled here between begin and end, so every task's promise stays here and the supervisor
 * answers it by delivering the transaction's result. The world's messages, status and info are
 * delivered the same way and written to the message log and the status receiver this server
 * shares with its handle, so the handle reads them after the server is gone.
 */
class RS_WorldLocalServer : public RS_WorldModule<RS_WorldLocalServer> {
   public:
    RS_WorldLocalServer() = default;

    RS_WorldLocalServer(const RS_WorldLocalServer &) = delete;
    RS_WorldLocalServer &operator=(const RS_WorldLocalServer &) = delete;

    /*****************************************************************
     * Life methods
     *****************************************************************/
    /**
     * @brief Take the world name and build the callback, the message log and the status receiver.
     */
    void init(std::string world_name);

    /**
     * @brief Take the supervisor, have the local user admitted, register, and open the handle.
     * @throws RS_InvalidAccessException when the supervisor refuses the local user.
     * @throws RS_CommunicationException when the supervisor is gone.
     */
    void start(RS_WorldModuleWeakReference<RS_WorldSupervisor> supervisor);

    /**
     * @brief Close the log and the status receiver, drop the open transaction, wait for the
     *        calls of the handle still inside, and give the supervisor up. The root user stays
     *        admitted for the world's life.
     */
    void stop();

    /**
     * @brief Finish the tasks still pending as never answered, and drop the handle and the
     *        callback.
     */
    void free();

    /**
     * @brief The local user's handle on the world.
     */
    [[nodiscard]] const std::shared_ptr<RS_WorldLocalHandle> &getHandle() const;

    /**
     * @brief The callback the local user binds its control function to.
     */
    [[nodiscard]] const std::shared_ptr<RS_WorldCallback> &getCallback() const;

    /*****************************************************************
     * Identity methods
     *****************************************************************/
    /**
     * @brief The local user's name.
     */
    [[nodiscard]] const std::string &getUserName() const;

    /**
     * @brief What kind of user the local user was admitted as.
     */
    [[nodiscard]] RSE_WorldUserType getUserType() const;

    /**
     * @brief Whether the local user administers the world.
     */
    [[nodiscard]] bool isAdministrator() const;

    /*****************************************************************
     * World methods
     *****************************************************************/
    /**
     * @brief Pause, resume or terminate the world.
     * @throws RS_InvalidAccessException when the user is not an administrator.
     * @throws RS_CommunicationException when the supervisor is gone.
     */
    void controlWorld(RSE_WorldSupervisorControlType control_type);

    /**
     * @brief Snapshot the world as a characterization, its recorders and controllers among them.
     * @throws RS_InvalidAccessException when the user is not an administrator.
     * @throws RS_CommunicationException when the supervisor is gone.
     */
    rsc::RSC_World getWorldRSC();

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
        const RS_WorldCharacterizationName &characterization_name
    );

    /**
     * @brief What is built on the named characterization, one level.
     * @throws RS_NotFoundException when no characterization carries the name.
     * @throws RS_InvalidAccessException when the user neither holds the name nor administers.
     * @throws RS_CommunicationException when the supervisor is gone.
     */
    std::vector<RS_WorldCharacterizationName> findDirectDependents(
        const RS_WorldCharacterizationName &characterization_name
    );

    /**
     * @brief Returns the characterization variant of the name's kind.
     * @throws RS_NotFoundException when no characterization carries the name.
     * @throws RS_CommunicationException when the supervisor is gone.
     */
    RS_Any findCharacterization(const RS_WorldCharacterizationName &characterization_name);

    /**
     * @brief Returns the global id of the name, RS_NULL_INDEX when absent.
     * @throws RS_CommunicationException when the supervisor is gone.
     */
    RGid findCharacterizationGID(const RS_WorldCharacterizationName &characterization_name);

    /**
     * @brief Returns the name of a global id of the kind, empty when absent.
     * @throws RS_CommunicationException when the supervisor is gone.
     */
    std::string findCharacterizationName(RSE_WorldRSCType rsc_type, RGid gid);

    /**
     * @brief Whether the entity is frozen, false when no entity carries the name.
     * @throws RS_CommunicationException when the supervisor is gone.
     */
    bool isEntityFrozen(const std::string &name);

    /*****************************************************************
     * Transaction methods
     *****************************************************************/
    /**
     * @brief Open a transaction that every command the calling thread queues until the end joins.
     *        Waits while another thread holds one. Does nothing when the calling thread already
     *        holds one.
     * @throws RS_ClosedException when this server is stopped.
     */
    void beginModificationTransaction();

    /**
     * @brief Hand the calling thread's open transaction to the supervisor. Does nothing when the
     *        calling thread holds none.
     * @throws RS_ClosedException when this server is stopped.
     */
    void endModificationTransaction();

    /**
     * @brief Append the command to the calling thread's open transaction, or submit it as a
     *        transaction of its own, and return the future of its result. Waits while another
     *        thread holds a transaction.
     * @throws RS_ClosedException when this server is stopped.
     */
    std::shared_future<RS_WorldTaskData> queueCommand(RSE_WorldCommandType type, RS_Any argument);

    /**
     * @brief Remove the named characterization and everything built on it, dependents first, in
     *        one transaction.
     * @throws RS_NotFoundException when no characterization carries the name.
     * @throws RS_InvalidAccessException when the user neither holds the name nor administers.
     * @throws RS_CommunicationException when the supervisor is gone.
     * @throws RS_ClosedException when this server is stopped.
     */
    std::shared_future<RS_WorldTaskData> removeWithDependents(
        const RS_WorldCharacterizationName &characterization_name
    );

    /*****************************************************************
     * Control actions
     *****************************************************************/
    /**
     * @brief Run the callback on the controllers and deliver the signals it wrote to the worker.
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
     * @brief Answer every task of the transaction the result names. A result for a transaction
     *        this user never submitted is dropped.
     */
    void
    deliverTransactionResult(const std::string &user_name, const RS_WorldTransactionResult &result);

    /**
     * @brief Append the messages to the local user's message log.
     */
    void deliverMessages(const std::vector<RS_WorldMessage> &messages);

    /**
     * @brief Deliver the status to the status receiver. An end status also closes the message log
     *        and finishes the tasks still pending as never answered.
     */
    void deliverWorldStatus(RSE_WorldStatus status, const std::string &status_info);

    /**
     * @brief Deliver the world's info to the status receiver.
     */
    void deliverWorldInfo(const std::unordered_map<std::string, std::string> &info);

   private:
    std::shared_ptr<logging::logger> _logger;
    std::string _world_name;
    RS_WorldModuleWeakReference<RS_WorldSupervisor> _supervisor;
    std::shared_ptr<RS_WorldLocalHandle> _handle;
    std::shared_ptr<RS_WorldCallback> _callback;
    RSE_WorldUserType _user_type = RSE_WORLD_USER_TYPE_REGULAR;

    /// The local user's copy of the world's messages, shared with the handle.
    std::shared_ptr<RS_WorldMessageLog> _message_log;

    /// The world's status and info as last delivered, shared with the handle.
    std::shared_ptr<RS_WorldStatusReceiver> _status_receiver;

    /// Next transaction id handed out.
    RBigIndex _next_transaction_id = 0;

    /// The promises of every transaction created and not yet answered, keyed by transaction id,
    /// one promise per command in command order.
    std::unordered_map<RBigIndex, std::vector<std::promise<RS_WorldTaskData>>> _pending_promises;
    std::mutex _pending_promise_mutex;

    /// Transaction between beginModificationTransaction() and endModificationTransaction().
    std::unique_ptr<RS_WorldTransaction> _open_transaction;

    /// Thread holding the open transaction, no thread when none is open.
    std::thread::id _transaction_owner;

    /// Whether stop ran, so nothing waits for a transaction to end again.
    bool _is_stopped = false;

    /// Guards the open transaction, its owner and the stopped flag. Never held across calls.
    std::mutex _open_transaction_mutex;

    /// Wakes the threads waiting for the open transaction to end.
    std::condition_variable _open_transaction_cv;

    /**
     * @brief A new empty transaction under an id of this user's own.
     */
    RS_WorldTransaction _createTransaction();

    /**
     * @brief Append a command to the transaction and return the future of its result.
     */
    std::shared_future<RS_WorldTaskData>
    _addCommand(RS_WorldTransaction &transaction, RS_WorldCommand command);

    /**
     * @brief Hand the transaction to the supervisor as the local user. Every task it owes is
     *        answered once the result is delivered, or finished as never answered when the
     *        world has ended.
     */
    void _submitTransaction(RS_WorldTransaction transaction);

    /**
     * @brief Finish every task still pending with RS_ClosedException.
     */
    void _closePendingPromises();

    /**
     * @brief Take the promises of a transaction out of the table, empty when it has none.
     */
    std::vector<std::promise<RS_WorldTaskData>> _takePendingPromises(RBigIndex transaction_id);
};

}  // namespace rise

#endif  // RS_WORLD_LOCAL_SERVER_H
