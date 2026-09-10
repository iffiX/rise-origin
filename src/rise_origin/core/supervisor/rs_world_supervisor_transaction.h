// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_SUPERVISOR_TRANSACTION_H
#define RS_WORLD_SUPERVISOR_TRANSACTION_H

#include <future>
#include <vector>

#include "rise_origin/core/rs_world_handle.h"
#include "rise_origin/core/common/rs_world_transaction.h"
#include "rise_origin/utils/rs_def.h"

namespace rise {

/**
 * @brief The commands a user hands in together, and the task each one owes.
 * @details The user's handle assembles it and the supervisor takes it whole, so a transaction
 * exists nowhere but in the hands of whoever is building it until it is submitted.
 */
struct RS_WorldSupervisorTransaction {
    /// Commands in the order they run.
    std::vector<RS_WorldCommand> commands;

    /// One promise per command, answered when the transaction is finished.
    std::vector<std::promise<RS_WorldTaskData>> promises;

    /**
     * @brief Append one command and return the task that answers it.
     */
    RS_WorldTask addCommand(RS_WorldCommand command) {
        commands.push_back(std::move(command));
        promises.emplace_back();
        return RS_WorldTask(promises.back().get_future().share());
    }
};

}  // namespace rise

#endif  // RS_WORLD_SUPERVISOR_TRANSACTION_H
