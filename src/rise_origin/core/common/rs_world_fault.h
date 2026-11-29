// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_FAULT_H
#define RS_WORLD_FAULT_H

#include <string>
#include <vector>

#include "rise_origin/core/rs_world_def.h"
#include "rise_origin/utils/rs_def.h"

namespace rise {

/**
 * @brief Kind of a world fault.
 */
RS_ENUM(
    RSE_WorldFaultType,
    RIndex,
    (RSE_WORLD_FAULT_STRUCTURE_INVALID, 0),
    (RSE_WORLD_FAULT_DEGENERATE_TIME_STEP, 1),
    (RSE_WORLD_FAULT_WORKER_BROKEN, 2)
)

/**
 * @brief The sentinel's verdict on a fault report.
 */
RS_ENUM(
    RSE_WorldSentinelVerdictType,
    RIndex,
    (RSE_WORLD_SENTINEL_VERDICT_CONTINUE, 0),
    (RSE_WORLD_SENTINEL_VERDICT_TERMINATE, 1)
)

/**
 * @brief One thing that went wrong in a world.
 */
struct RS_WorldFault {
    /// Kind of the fault.
    RSE_WorldFaultType type = RSE_WORLD_FAULT_STRUCTURE_INVALID;

    /// The characterization at fault, empty for a world wide fault.
    RS_WorldCharacterizationName name;

    /// What was found.
    std::string reason;

    template <typename Serializer>
    void serialize(Serializer &s) {
        s("type", type);
        s("name", name);
        s("reason", reason);
    }
};

/**
 * @brief Every fault one probe of a worker found.
 */
struct RS_WorldFaultReport {
    /// Id the worker knows the report by.
    RBigIndex fault_id = RS_NULL_BIG_INDEX;

    /// The worker that found the faults.
    RIndex worker_id = RS_NULL_INDEX;

    /// The faults, in the order they were found.
    std::vector<RS_WorldFault> faults;

    template <typename Serializer>
    void serialize(Serializer &s) {
        s("fault_id", fault_id);
        s("worker_id", worker_id);
        s("faults", faults);
    }
};

/**
 * @brief What the sentinel decided on one fault report.
 */
struct RS_WorldFaultVerdict {
    /// Id of the report the verdict answers.
    RBigIndex fault_id = RS_NULL_BIG_INDEX;

    /// Whether the worker goes on or ends.
    RSE_WorldSentinelVerdictType verdict = RSE_WORLD_SENTINEL_VERDICT_CONTINUE;

    /// Why the world ends, empty on a continue.
    std::string reason;

    template <typename Serializer>
    void serialize(Serializer &s) {
        s("fault_id", fault_id);
        s("verdict", verdict);
        s("reason", reason);
    }
};

}  // namespace rise

#endif  // RS_WORLD_FAULT_H
