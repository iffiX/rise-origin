// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_KERNEL_INTERSECT_REGION_MANAGER_H
#define RS_KERNEL_INTERSECT_REGION_MANAGER_H

#include <string>
#include <vector>

#include "rise_origin/core/rs_world_record.h"
#include "rise_origin/device/data/rs_buffer.h"
#include "rise_origin/logic/record/rs_intersect_region_m.h"
#include "rise_origin/rsc/record/rsc_intersect_region.h"
#include "rise_origin/utils/data/rs_variant.h"
#include "rise_origin/utils/math/rs_quat.h"
#include "rise_origin/utils/math/rs_vec.h"
#include "rise_origin/utils/memory/rs_memory.h"
#include "rise_origin/utils/rs_def.h"
#include "rs_kernel_data_manager.h"
#include "rs_kernel_gid_registration.h"
#include "rs_kernel_structure_voxel_manager.h"

namespace rise {

class RS_KernelManager;

/**
 * @brief Owns one intersect-region record (world-fixed cuboid or sphere, or a cuboid or sphere
 *        rigidly linked to a rigid body), publishes its source mem into the context, and stages
 *        the per-step membership record for controller / recorder delivery.
 */
class RS_KernelIntersectRegionManager : public RS_KernelDataManager {
   public:
    using SupportedRSC = RS_Variant<
        rsc::RSC_IntersectRegionCuboid,
        rsc::RSC_IntersectRegionCuboidRigidBodyLinked,
        rsc::RSC_IntersectRegionSphere,
        rsc::RSC_IntersectRegionSphereRigidBodyLinked>;

    /**
     * @brief Register the record, build the region host data, and, for the linked variant,
     *        reference the host structure and resolve its rigid body.
     * @throws RS_InvalidCharacterizationException if the characterization does not hold up.
     */
    RS_KernelIntersectRegionManager(
        RS_KernelManager *kernel_manager,
        const SupportedRSC &region_rsc
    );

    /**
     * @brief Commit the region source mem to the kernel context.
     */
    void commit() override;

    /**
     * @brief Decommit the region source mem from the kernel context.
     */
    void decommit() override;

    /**
     * @brief Retire the region's name and structure reference.
     */
    void retire() override;

    /**
     * @brief Unretire the region's name and structure reference.
     */
    void unretire() override;

    /**
     * @brief Copy the current membership record into the next recorder frame slot. A full
     *        recorder drops the frame.
     */
    void storeRecorderRecord();

    /**
     * @brief No-op, the recorder frames are host-resident and need no copy.
     */
    void syncRecorderRecords();

    /**
     * @brief No-op, the recorder frames are host-resident and need no copy.
     */
    void waitForRecorderRecordsSync();

    /**
     * @brief Hand out the stored recorder frames, oldest first, and empty the recorder.
     */
    std::vector<RS_WorldIntersectRegionRecord> getRecorderRecords();

    /**
     * @brief True iff this region emits a controller record (always true).
     */
    bool hasControllerRecord();

    /**
     * @brief Copy the current membership record into the controller buffer.
     */
    void storeControllerRecord();

    /**
     * @brief Mirror the controller record onto the device for a device target, otherwise a no-op.
     */
    void syncControllerRecord(RS_DeviceLocation target);

    /**
     * @brief Read the staged controller record on the target device.
     */
    RS_WorldIntersectRegionRecord getControllerRecord(RS_DeviceLocation target);

    /**
     * @brief Populate this region's membership record from the contiguous slice
     *        pairs[offset, offset + size), stamped with the record step and time. A zero size
     *        yields an empty record.
     */
    void setIntersectRegionRecord(
        const std::vector<logic::RS_IntersectRegionPair> &pairs,
        RSize offset,
        RSize size,
        RBigIndex step,
        RBigFloat time
    );

    /**
     * @brief Record name from the active characterization.
     */
    std::string getRecordName() const;

    /**
     * @brief Name of the controller this region's record is sent to
     *        (record.target_controller_reference).
     */
    std::string getRecordControllerName() const;

    /**
     * @brief Name of the recorder this region's record is sent to
     *        (record.target_recorder_reference).
     */
    std::string getRecordRecorderName() const;

    /**
     * @brief Global id of the record entry.
     */
    RIndex getRecordGid() const;

    /**
     * @brief Linked structure name for the rigid-body-linked variant; empty otherwise.
     */
    std::string getStructureName() const;

    /**
     * @brief Linked structure gid for the rigid-body-linked variant; RS_NULL_INDEX otherwise.
     */
    RIndex getStructureGid() const;

    /**
     * @brief Read-only access to the active region characterization.
     */
    [[nodiscard]] const SupportedRSC &getRSC() const;

   private:
    RS_KernelManager *_kernel_manager = nullptr;
    std::unique_ptr<RS_MemoryScopedProvider> _scoped_device_provider;

    RS_KernelGidRegistration _record_registration;

    /// Gid of the structure the region is linked to, RS_NULL_INDEX for a free region.
    RIndex _structure_gid = RS_NULL_INDEX;

    bool _is_kernel_data_inited = false;

    SupportedRSC _rsc;

    /// Linked structure rigid body pose, only valid for the rigid-body-linked variant.
    RIndex _rigid_body_sid = RS_NULL_INDEX;
    RVec3rf _rb_anchor = RVec3rf::zero();
    RQuat3rf _rb_orientation = RQuat3rf::unit();

    /// Current membership record on host, grown to the largest membership set seen.
    RS_MemoryPtr _membership_buffer;
    RSize _membership_capacity = 0;
    RSize _membership_size = 0;
    RS_WorldIntersectRegionRecord _membership_record;

    /// Recorder frames on host, one slot per buffered frame, each grown to the largest set it held.
    std::vector<RS_MemoryPtr> _recorder_frame_buffers;
    std::vector<RS_WorldIntersectRegionRecord> _recorder_records;
    RSize _recorder_frame_num = 0;

    /// Controller record on host with its device mirror, grown to the largest set it held.
    device::RS_DirectBuffer _controller_buffer;
    RSize _controller_membership_size = 0;
    RS_WorldIntersectRegionRecord _controller_record;

    void _initKernelData();

    void _freeKernelData();

    /**
     * @brief True iff the active characterization is a rigid-body-linked cuboid or sphere.
     */
    bool _isRigidBodyLinked() const;

    /**
     * @brief Resolve the linked structure and rigid body, seed the anchor pose, and reference the
     *        structure so it cannot be removed while this region is alive.
     */
    void _resolveLinkedRigidBody(
        const std::string &structure_name,
        RIndex body_sid,
        RIndex segment_bid,
        const RVec3rf &relative_anchor,
        const RQuat3rf &relative_orientation
    );
};

}  // namespace rise

#endif  // RS_KERNEL_INTERSECT_REGION_MANAGER_H
