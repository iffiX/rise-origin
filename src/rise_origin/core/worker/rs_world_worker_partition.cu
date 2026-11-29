// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rs_world_worker_partition.h"

namespace rise {

std::pair<RSE_WorldStatus, std::string> RS_WorldWorkerPartition::getStatusAndStatusInfo() {
    std::lock_guard lock(status_mutex);
    return std::make_pair(status, status_info);
}

void RS_WorldWorkerPartition::setStatusAndStatusInfo(
    RSE_WorldStatus new_status,
    const std::string &new_status_info
) {
    {
        std::lock_guard lock(status_mutex);
        status = new_status;
        status_info = new_status_info;
    }
    if (isWorldEnd(new_status)) message_log.close();
}

}  // namespace rise
