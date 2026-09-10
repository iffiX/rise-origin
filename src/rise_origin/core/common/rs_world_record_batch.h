// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_RECORD_BATCH_H
#define RS_WORLD_RECORD_BATCH_H

#include <string>
#include <vector>

#include "rise_origin/core/rs_world_controller.h"
#include "rise_origin/utils/memory/rs_nd_memory.h"
#include "rise_origin/utils/rs_def.h"

namespace rise {

/**
 * @brief The records one recorder gets from one entity or record in one record interval.
 */
struct RS_WorldRecordBatchEntry {
    std::string recorder_name;

    /// Name of the entity or the record the frames are of.
    std::string name;

    /// Frames oldest first, laid out in the batch's memory.
    std::vector<RS_WorldRecordVariant> records;
};

/**
 * @brief Every record of one record interval, with the memory it lives in.
 * @details The kernel manager copies the records out of its buffers into one block, so whoever
 * holds the batch holds the records and nothing in the kernel is touched while they are written.
 */
struct RS_WorldRecordBatch {
    RS_NdMemory<RByte> memory;

    /// One entry per recorder and name, in no particular order.
    std::vector<RS_WorldRecordBatchEntry> entries;
};

}  // namespace rise

#endif  // RS_WORLD_RECORD_BATCH_H
