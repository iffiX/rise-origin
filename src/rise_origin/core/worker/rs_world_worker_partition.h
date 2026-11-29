// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_WORKER_PARTITION_H
#define RS_WORLD_WORKER_PARTITION_H

#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>
#include <utility>

#include "rise_origin/core/common/rs_world_message_log.h"
#include "rise_origin/core/rs_world_def.h"
#include "rise_origin/utils/math/rs_float.h"

namespace rise {

class RS_KernelManager;
class RS_IOManager;

/**
 * @brief The share of a world one worker holds: its managers, its message log, the world's name
 *        and the status the worker last reached.
 * @details The worker and its executor read it directly. Nothing outside the worker reaches it;
 * what the rest of the engine asks about the world, the supervisor answers from its database.
 */
class RS_WorldWorkerPartition {
   public:
    std::mutex status_mutex;
    RSE_WorldStatus status{RSE_WORLD_PENDING};
    std::string status_info;
    std::string name;
    RSE_FloatType simulation_memory_accuracy = RSE_FLOAT_32;
    std::shared_ptr<RS_KernelManager> kernel_manager;
    std::shared_ptr<RS_IOManager> io_manager;
    RS_WorldMessageLog message_log;

    RS_WorldWorkerPartition() = default;

    /*****************************************************************
     * State
     *****************************************************************/
    /**
     * @brief Read the current status and status info atomically.
     */
    [[nodiscard]] std::pair<RSE_WorldStatus, std::string> getStatusAndStatusInfo();

    /**
     * @brief Set the status and status info and wake all status waiters. An end status also
     *        closes the message log.
     */
    void setStatusAndStatusInfo(RSE_WorldStatus new_status, const std::string &new_status_info);
};

}  // namespace rise

#endif  // RS_WORLD_WORKER_PARTITION_H
