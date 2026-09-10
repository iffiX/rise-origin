// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_H
#define RS_WORLD_H

#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>
#include <utility>

#include "rise_origin/core/rs_world_def.h"
#include "rise_origin/utils/math/rs_float.h"
#include "rise_origin/core/common/rs_world_message_log.h"

namespace rise {

class RS_KernelManager;
class RS_IOManager;

class RS_World {
   public:
    std::mutex status_mutex;
    std::condition_variable status_cv;
    RSE_WorldStatus status{RSE_WORLD_UNINITIALIZED};
    std::string status_info;
    std::string name;
    RSE_FloatType simulation_memory_accuracy = RSE_FLOAT_32;

    std::shared_ptr<RS_KernelManager> kernel_manager;
    std::shared_ptr<RS_IOManager> io_manager;

    RS_WorldMessageLog message_log;

    RS_World() = default;

    /*****************************************************************
     * State
     *****************************************************************/

    /**
     * @brief Read the current status and status info atomically.
     */
    [[nodiscard]] std::pair<RSE_WorldStatus, std::string> getStatusAndStatusInfo();

    /**
     * @brief Set the status and status info and wake all status waiters.
     */
    void setStatusAndStatusInfo(RSE_WorldStatus new_status, const std::string &new_status_info);

    /**
     * @brief Block until the status reaches expected_status or the world ends; true if it matched.
     */
    bool waitForStatus(const RSE_WorldStatus &expected_status);

    /**
     * @brief Block until the world is live, running or paused, or ends; true while it is live.
     */
    bool waitForLive();

    /**
     * @brief Block until the world ends.
     */
    void waitForEnd();

    /**
     * @brief Block until the status differs from last_status or the world ends, then return the
     *        status it reached.
     */
    RSE_WorldStatus waitForStatusChange(const RSE_WorldStatus &last_status);
};

}  // namespace rise

#endif  // RS_WORLD_H
