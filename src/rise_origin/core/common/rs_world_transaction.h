// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_TRANSACTION_H
#define RS_WORLD_TRANSACTION_H

#include <string>
#include <vector>

#include "rise_origin/core/rs_world_def.h"
#include "rise_origin/core/rs_world_handle.h"
#include "rise_origin/utils/data/rs_any.h"
#include "rise_origin/utils/rs_def.h"

namespace rise {

/**
 * @brief Kind of a command.
 */
RS_ENUM(
    RSE_WorldCommandType,
    RIndex,
    (RSE_WORLD_COMMAND_ADD_RESOURCE, 0),
    (RSE_WORLD_COMMAND_UPDATE_RESOURCE, 1),
    (RSE_WORLD_COMMAND_REMOVE_RESOURCE, 2),
    (RSE_WORLD_COMMAND_ADD_ESSENCE, 3),
    (RSE_WORLD_COMMAND_UPDATE_ESSENCE, 4),
    (RSE_WORLD_COMMAND_REMOVE_ESSENCE, 5),
    (RSE_WORLD_COMMAND_ADD_ENTITY, 6),
    (RSE_WORLD_COMMAND_REMOVE_ENTITY, 7),
    (RSE_WORLD_COMMAND_FREEZE_ENTITY, 8),
    (RSE_WORLD_COMMAND_UNFREEZE_ENTITY, 9),
    (RSE_WORLD_COMMAND_ADD_RECORD, 10),
    (RSE_WORLD_COMMAND_REMOVE_RECORD, 11),
    (RSE_WORLD_COMMAND_ADD_SIGNAL, 12),
    (RSE_WORLD_COMMAND_REMOVE_SIGNAL, 13),
    (RSE_WORLD_COMMAND_ADD_RECORDER, 14),
    (RSE_WORLD_COMMAND_REMOVE_RECORDER, 15),
    (RSE_WORLD_COMMAND_ADD_CONTROLLER, 16),
    (RSE_WORLD_COMMAND_REMOVE_CONTROLLER, 17),
    (RSE_WORLD_COMMAND_SET_SIMULATION, 18)
)

/**
 * @brief What the supervisor decided on a transaction a participant holds prepared.
 */
RS_ENUM(
    RSE_WorldTransactionDecision,
    RIndex,
    (RSE_WORLD_TRANSACTION_DECISION_NONE, 0),
    (RSE_WORLD_TRANSACTION_DECISION_COMMIT, 1),
    (RSE_WORLD_TRANSACTION_DECISION_ROLLBACK, 2)
)

/**
 * @brief Which participant of a worker a transaction part goes to.
 */
RS_ENUM(
    RSE_WorldTransactionParticipantType,
    RIndex,
    (RSE_WORLD_TRANSACTION_PARTICIPANT_KERNEL_MANAGER, 0),
    (RSE_WORLD_TRANSACTION_PARTICIPANT_IO_MANAGER, 1)
)

/**
 * @brief One thing a participant does, with what it needs to do it.
 */
struct RS_WorldCommand {
    /// Kind of the command.
    RSE_WorldCommandType type = RSE_WORLD_COMMAND_ADD_ENTITY;

    /// The characterization, the name, the (name, characterization) pair, or the simulation.
    RS_Any argument;

    /// Gid of the characterization an add or an update names, assigned by the supervisor.
    RGid gid = RS_NULL_GID;
};

/**
 * @brief What a participant prepares start to end, then commits whole or rolls back whole.
 */
struct RS_WorldTransaction {
    /// Id the sender knows the transaction by.
    RBigIndex id = RS_NULL_BIG_INDEX;

    /// Commands in the order they run.
    std::vector<RS_WorldCommand> commands;
};

/**
 * @brief A participant's answer to one command.
 */
struct RS_WorldCommandReport {
    /// Whether the command did what it was asked.
    bool is_success = false;

    /// Why it did not.
    std::string reason;

    /// The characterization the command named.
    RS_WorldCharacterizationName rsc_name;
};

/**
 * @brief A participant's vote on one transaction.
 */
struct RS_WorldTransactionReport {
    /// Id the sender knows the transaction by.
    RBigIndex id = RS_NULL_BIG_INDEX;

    /// Whether every command is prepared and waits for the decision, or none is.
    bool is_prepared = false;

    /// One answer per command, in the order they ran.
    std::vector<RS_WorldCommandReport> reports;
};

/**
 * @brief What a finished transaction answers its sender with.
 */
struct RS_WorldTransactionResult {
    /// Id the sender knows the transaction by.
    RBigIndex id = RS_NULL_BIG_INDEX;

    /// One result per command, in the order they were given.
    std::vector<RS_WorldTaskData> results;
};

/**
 * @brief One side of a world that prepares its part of a transaction and lands it on the
 *        supervisor's decision.
 * @details A transaction lands in two steps. The participant prepares every command as far as it
 * can be undone and reports its vote. The supervisor collects the votes of every participant the
 * transaction touches and commits all of them or rolls all of them back. A commit after a yes vote
 * does not fail. A participant that stops rolls back what it was running and casts no vote on it.
 */
class RS_WorldTransactionParticipant {
   public:
    virtual ~RS_WorldTransactionParticipant() = default;

    /**
     * @brief Queue one transaction to prepare. Returns at once. A stopped participant drops it.
     */
    virtual void submitTransaction(RS_WorldTransaction transaction) = 0;

    /**
     * @brief Block until a transaction is prepared or refused, then take its report. False once
     *        the participant is closed, which is how a reader learns there is nothing more to wait
     *        for.
     */
    virtual bool takeTransactionReport(RS_WorldTransactionReport &report) = 0;

    /**
     * @brief Land a prepared transaction.
     */
    virtual void commitTransaction(RBigIndex id) = 0;

    /**
     * @brief Undo a prepared transaction.
     */
    virtual void rollbackTransaction(RBigIndex id) = 0;

    /**
     * @brief Take back the transactions whatever state they are in, and return once none of them
     *        is held: a queued one is refused, a preparing one stops at its next command and rolls
     *        back, a prepared one is rolled back.
     * @return The ids actually taken back.
     */
    virtual std::vector<RBigIndex> cancelTransactions(const std::vector<RBigIndex> &ids) = 0;

    /**
     * @brief Remove the named characterizations at once, outside any transaction.
     * @return Every name removed, asked for or built on one asked for.
     */
    virtual std::vector<RS_WorldCharacterizationName> purge(
        const std::vector<RS_WorldCharacterizationName> &names
    ) = 0;
};

/**
 * @brief The participant that runs a command kind: the io manager for a recorder or controller
 *        command, the kernel manager for every other.
 */
inline RSE_WorldTransactionParticipantType getWorldCommandParticipantType(
    RSE_WorldCommandType type
) {
    switch (type) {
        case RSE_WORLD_COMMAND_ADD_RECORDER:
        case RSE_WORLD_COMMAND_REMOVE_RECORDER:
        case RSE_WORLD_COMMAND_ADD_CONTROLLER:
        case RSE_WORLD_COMMAND_REMOVE_CONTROLLER:
            return RSE_WORLD_TRANSACTION_PARTICIPANT_IO_MANAGER;
        default:
            return RSE_WORLD_TRANSACTION_PARTICIPANT_KERNEL_MANAGER;
    }
}

/**
 * @brief The command that removes a characterization of the kind.
 */
inline RSE_WorldCommandType getWorldRemoveCommandType(RSE_WorldRSCType type) {
    switch (type) {
        case RSE_WORLD_RSC_RESOURCE:
            return RSE_WORLD_COMMAND_REMOVE_RESOURCE;
        case RSE_WORLD_RSC_ESSENCE:
            return RSE_WORLD_COMMAND_REMOVE_ESSENCE;
        case RSE_WORLD_RSC_ENTITY:
            return RSE_WORLD_COMMAND_REMOVE_ENTITY;
        case RSE_WORLD_RSC_RECORD:
            return RSE_WORLD_COMMAND_REMOVE_RECORD;
        case RSE_WORLD_RSC_SIGNAL:
            return RSE_WORLD_COMMAND_REMOVE_SIGNAL;
        case RSE_WORLD_RSC_RECORDER:
            return RSE_WORLD_COMMAND_REMOVE_RECORDER;
        case RSE_WORLD_RSC_CONTROLLER:
            return RSE_WORLD_COMMAND_REMOVE_CONTROLLER;
    }
    return RSE_WORLD_COMMAND_REMOVE_ENTITY;
}

}  // namespace rise

#endif  // RS_WORLD_TRANSACTION_H
