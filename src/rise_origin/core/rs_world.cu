// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rs_world.h"

namespace rise {

/*****************************************************************
 * State
 *****************************************************************/
std::pair<RSE_WorldStatus, std::string> RS_World::getStatusAndStatusInfo() {
    std::lock_guard lock(status_mutex);
    return std::make_pair(status, status_info);
}

void RS_World::setStatusAndStatusInfo(
    RSE_WorldStatus new_status,
    const std::string &new_status_info
) {
    {
        std::lock_guard lock(status_mutex);
        status = new_status;
        status_info = new_status_info;
        status_cv.notify_all();
    }
    if (isWorldEnd(new_status)) message_log.close();
}

bool RS_World::waitForStatus(const RSE_WorldStatus &expected_status) {
    std::unique_lock lock(status_mutex);
    status_cv.wait(lock, [this, expected_status] {
        return status == expected_status || isWorldEnd(status);
    });
    return expected_status == status;
}

bool RS_World::waitForLive() {
    std::unique_lock lock(status_mutex);
    status_cv.wait(lock, [this] {
        return status == RSE_WORLD_RUNNING || status == RSE_WORLD_PAUSED || isWorldEnd(status);
    });
    return status == RSE_WORLD_RUNNING || status == RSE_WORLD_PAUSED;
}

void RS_World::waitForEnd() {
    std::unique_lock lock(status_mutex);
    status_cv.wait(lock, [this] { return isWorldEnd(status); });
}

RSE_WorldStatus RS_World::waitForStatusChange(const RSE_WorldStatus &last_status) {
    std::unique_lock lock(status_mutex);
    status_cv.wait(lock, [this, last_status] {
        return status != last_status || isWorldEnd(status);
    });
    return status;
}

}  // namespace rise
