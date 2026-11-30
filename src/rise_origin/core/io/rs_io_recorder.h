// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_IO_RECORDER_H
#define RS_IO_RECORDER_H

#include <string>
#include <vector>

#include "rise_origin/core/rs_world_controller.h"

namespace rise {

/**
 * RS_IORecorder is the base class for performing recording actions
 * on a world. Several typical use cases include:
 * 1. Record frame information for visualization
 * 2. Process frame information and record results for analysis or event detection
 *
 * Usually, complete frame information is not viable for storing when there are millions
 * to billions of voxels, therefore only a part of all information is stored.
 */
class RS_IORecorder {
   public:
    virtual ~RS_IORecorder() = default;

    /// Recorder name.
    virtual std::string getName() const = 0;

    /**
     * @brief Open the storage the recorder writes to. It reads and writes this recorder only.
     * @throws RS_IOException if the storage will not open.
     */
    virtual void build() {};

    /**
     * @brief Append the frames of one entity or record, all of one record kind, oldest first.
     */
    virtual void
    writeRecords(const std::string &name, const std::vector<RS_WorldRecordVariant> &records) {};

    /// Flush + close the underlying storage.
    virtual void finish() {};
};

}  // namespace rise

#endif  // RS_IO_RECORDER_H
