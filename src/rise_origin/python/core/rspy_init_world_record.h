// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RSPY_INIT_WORLD_RECORD_H
#define RSPY_INIT_WORLD_RECORD_H

#include "common/rspy_common.h"
#include "core/rspy_world_view_base.h"

/*****************************************************************
 * Record wrappers.
 *****************************************************************/

class RSPY_WorldStructureVoxelRecord : public RSPY_WorldRecordBase {
   public:
    RS_WorldStructureVoxelRecord record;
    RSPY_WorldStructureVoxelRecord(
        const RS_WorldStructureVoxelRecord &rec,
        const rise::RS_DeviceLocation &device,
        std::shared_ptr<RSPY_WorldCallbackScope> scope
    )
        : RSPY_WorldRecordBase(device, std::move(scope)), record(rec) {}

    class Voxel : public RSPY_WorldRecordBase {
       public:
        RS_WorldStructureVoxelRecord record;
        Voxel(
            const RS_WorldStructureVoxelRecord &rec,
            const rise::RS_DeviceLocation &device,
            std::shared_ptr<RSPY_WorldCallbackScope> scope
        )
            : RSPY_WorldRecordBase(device, std::move(scope)), record(rec) {}

        [[nodiscard]] RBigSize size() const { return record.voxels.object_num; }

        [[nodiscard]] RSPY_NdArray body_sid() const { return _ro(record.voxels.body_sid, size()); }
        [[nodiscard]] RSPY_NdArray voxel_sid() const {
            return _ro(record.voxels.voxel_sid, size());
        }
        [[nodiscard]] RSPY_NdArray segment_bid() const {
            return _ro(record.voxels.segment_bid, size());
        }
        [[nodiscard]] RSPY_NdArray index_x() const { return _ro(record.voxels.index_x, size()); }
        [[nodiscard]] RSPY_NdArray index_y() const { return _ro(record.voxels.index_y, size()); }
        [[nodiscard]] RSPY_NdArray index_z() const { return _ro(record.voxels.index_z, size()); }
        [[nodiscard]] RSPY_NdArray connectivity() const {
            return _ro(record.voxels.connectivity, size());
        }
        [[nodiscard]] RSPY_NdArray is_surface() const {
            return _ro(record.voxels.is_surface, size());
        }
        [[nodiscard]] RSPY_NdArray is_rigid() const { return _ro(record.voxels.is_rigid, size()); }
        [[nodiscard]] RSPY_NdArray material() const { return _ro(record.voxels.material, size()); }
        [[nodiscard]] RSPY_NdArray expansion() const {
            return _ro(record.voxels.expansion, size());
        }
        [[nodiscard]] RSPY_NdArray orientation() const {
            return _ro(reinterpret_cast<RFloat *>(record.voxels.orientation), size(), 4);
        }
        [[nodiscard]] RSPY_NdArray position() const {
            return _ro(reinterpret_cast<RFloat *>(record.voxels.position), size(), 3);
        }
        [[nodiscard]] RSPY_NdArray ppp_offset() const {
            return _ro(reinterpret_cast<RFloat *>(record.voxels.ppp_offset), size(), 3);
        }
        [[nodiscard]] RSPY_NdArray nnn_offset() const {
            return _ro(reinterpret_cast<RFloat *>(record.voxels.nnn_offset), size(), 3);
        }
        [[nodiscard]] RSPY_NdArray linear_velocity() const {
            return _ro(reinterpret_cast<RFloat *>(record.voxels.linear_velocity), size(), 3);
        }
        [[nodiscard]] RSPY_NdArray angular_velocity() const {
            return _ro(reinterpret_cast<RFloat *>(record.voxels.angular_velocity), size(), 3);
        }
        [[nodiscard]] RSPY_NdArray poissons_strain() const {
            return _ro(reinterpret_cast<RFloat *>(record.voxels.poissons_strain), size(), 3);
        }
    };

    class Link : public RSPY_WorldRecordBase {
       public:
        RS_WorldStructureVoxelRecord record;
        Link(
            const RS_WorldStructureVoxelRecord &rec,
            const rise::RS_DeviceLocation &device,
            std::shared_ptr<RSPY_WorldCallbackScope> scope
        )
            : RSPY_WorldRecordBase(device, std::move(scope)), record(rec) {}

        [[nodiscard]] RBigSize size() const { return record.links.object_num; }

        [[nodiscard]] RSPY_NdArray voxel_neg_sid() const {
            return _ro(record.links.voxel_neg_sid, size());
        }
        [[nodiscard]] RSPY_NdArray voxel_pos_sid() const {
            return _ro(record.links.voxel_pos_sid, size());
        }
        [[nodiscard]] RSPY_NdArray is_failed() const { return _ro(record.links.is_failed, size()); }
        [[nodiscard]] RSPY_NdArray strain() const { return _ro(record.links.strain, size()); }
        [[nodiscard]] RSPY_NdArray stress() const { return _ro(record.links.stress, size()); }
    };

    class RigidBody : public RSPY_WorldRecordBase {
       public:
        RS_WorldStructureVoxelRecord record;
        RigidBody(
            const RS_WorldStructureVoxelRecord &rec,
            const rise::RS_DeviceLocation &device,
            std::shared_ptr<RSPY_WorldCallbackScope> scope
        )
            : RSPY_WorldRecordBase(device, std::move(scope)), record(rec) {}

        [[nodiscard]] RBigSize size() const { return record.rigid_bodies.object_num; }

        [[nodiscard]] RSPY_NdArray rigid_body_sid() const {
            return _ro(record.rigid_bodies.rigid_body_sid, size());
        }
        [[nodiscard]] RSPY_NdArray body_sid() const {
            return _ro(record.rigid_bodies.body_sid, size());
        }
        [[nodiscard]] RSPY_NdArray segment_bid() const {
            return _ro(record.rigid_bodies.segment_bid, size());
        }
        [[nodiscard]] RSPY_NdArray mass() const { return _ro(record.rigid_bodies.mass, size()); }
        [[nodiscard]] RSPY_NdArray orientation() const {
            return _ro(reinterpret_cast<RFloat *>(record.rigid_bodies.orientation), size(), 4);
        }
        [[nodiscard]] RSPY_NdArray com() const {
            return _ro(reinterpret_cast<RFloat *>(record.rigid_bodies.com), size(), 3);
        }
        [[nodiscard]] RSPY_NdArray linear_velocity() const {
            return _ro(reinterpret_cast<RFloat *>(record.rigid_bodies.linear_velocity), size(), 3);
        }
        [[nodiscard]] RSPY_NdArray angular_velocity() const {
            return _ro(reinterpret_cast<RFloat *>(record.rigid_bodies.angular_velocity), size(), 3);
        }
    };

    class Joint : public RSPY_WorldRecordBase {
       public:
        RS_WorldStructureVoxelRecord record;
        Joint(
            const RS_WorldStructureVoxelRecord &rec,
            const rise::RS_DeviceLocation &device,
            std::shared_ptr<RSPY_WorldCallbackScope> scope
        )
            : RSPY_WorldRecordBase(device, std::move(scope)), record(rec) {}

        [[nodiscard]] RBigSize size() const { return record.joints.object_num; }

        [[nodiscard]] RSPY_NdArray rigid_body_a_sid() const {
            return _ro(record.joints.rigid_body_a_sid, size());
        }
        [[nodiscard]] RSPY_NdArray rigid_body_b_sid() const {
            return _ro(record.joints.rigid_body_b_sid, size());
        }
        [[nodiscard]] RSPY_NdArray type() const { return _ro(record.joints.type, size()); }
        [[nodiscard]] RSPY_NdArray position() const {
            return _ro(reinterpret_cast<RFloat *>(record.joints.position), size(), 3);
        }
        [[nodiscard]] RSPY_NdArray axis() const {
            return _ro(reinterpret_cast<RFloat *>(record.joints.axis), size(), 3);
        }
        [[nodiscard]] RSPY_NdArray hinge_signal_sid() const {
            return _ro(record.joints.hinge_signal_sid, size());
        }
        [[nodiscard]] RSPY_NdArray hinge_min() const {
            return _ro(record.joints.hinge_min, size());
        }
        [[nodiscard]] RSPY_NdArray hinge_max() const {
            return _ro(record.joints.hinge_max, size());
        }
        [[nodiscard]] RSPY_NdArray hinge_angle() const {
            return _ro(record.joints.hinge_angle, size());
        }
        [[nodiscard]] RSPY_NdArray hinge_torque() const {
            return _ro(record.joints.hinge_torque, size());
        }
        [[nodiscard]] RSPY_NdArray prismatic_signal_sid() const {
            return _ro(record.joints.prismatic_signal_sid, size());
        }
        [[nodiscard]] RSPY_NdArray prismatic_min() const {
            return _ro(record.joints.prismatic_min, size());
        }
        [[nodiscard]] RSPY_NdArray prismatic_max() const {
            return _ro(record.joints.prismatic_max, size());
        }
        [[nodiscard]] RSPY_NdArray prismatic_distance() const {
            return _ro(record.joints.prismatic_distance, size());
        }
        [[nodiscard]] RSPY_NdArray prismatic_force() const {
            return _ro(record.joints.prismatic_force, size());
        }
    };

    [[nodiscard]] RBigIndex step() const { return record.getStep(); }
    [[nodiscard]] RBigFloat time() const { return record.getTime(); }
    [[nodiscard]] RIndex structure_gid() const { return record.structure_gid; }

    [[nodiscard]] Voxel voxels() const { return Voxel(record, _device, _scope); }
    [[nodiscard]] Link links() const { return Link(record, _device, _scope); }
    [[nodiscard]] RigidBody rigid_bodies() const { return RigidBody(record, _device, _scope); }
    [[nodiscard]] Joint joints() const { return Joint(record, _device, _scope); }
};

class RSPY_WorldCameraPerspectiveRecord : public RSPY_WorldRecordBase {
   public:
    RS_WorldCameraPerspectiveRecord record;
    RSPY_WorldCameraPerspectiveRecord(
        const RS_WorldCameraPerspectiveRecord &rec,
        const rise::RS_DeviceLocation &device,
        std::shared_ptr<RSPY_WorldCallbackScope> scope
    )
        : RSPY_WorldRecordBase(device, std::move(scope)), record(rec) {}

    class RGB : public RSPY_WorldRecordBase {
       public:
        RS_WorldCameraPerspectiveRecord record;
        RGB(const RS_WorldCameraPerspectiveRecord &rec,
            const rise::RS_DeviceLocation &device,
            std::shared_ptr<RSPY_WorldCallbackScope> scope)
            : RSPY_WorldRecordBase(device, std::move(scope)), record(rec) {}

        [[nodiscard]] RSize width() const { return record.width; }
        [[nodiscard]] RSize height() const { return record.height; }

        /// Pixel data as a [height, width, 3] uint8 ndarray.
        [[nodiscard]] RSPY_NdArray pixel() const {
            if (record.width == 0 || record.height == 0 || !record.is_valid) {
                return _empty<uint8_t>();
            }
            const size_t w = record.width;
            const size_t h = record.height;
            return _ro(
                reinterpret_cast<uint8_t *>(record.rgb.pixel), {h, w, static_cast<size_t>(3)}
            );
        }
    };

    class Depth : public RSPY_WorldRecordBase {
       public:
        RS_WorldCameraPerspectiveRecord record;
        Depth(
            const RS_WorldCameraPerspectiveRecord &rec,
            const rise::RS_DeviceLocation &device,
            std::shared_ptr<RSPY_WorldCallbackScope> scope
        )
            : RSPY_WorldRecordBase(device, std::move(scope)), record(rec) {}

        [[nodiscard]] RSize width() const { return record.width; }
        [[nodiscard]] RSize height() const { return record.height; }

        /// Pixel data as a [height, width] float32 ndarray, empty when disabled.
        [[nodiscard]] RSPY_NdArray pixel() const {
            if (record.depth.object_num == 0 || !record.is_valid) {
                return _empty<float>();
            }
            const size_t w = record.width;
            const size_t h = record.height;
            return _ro(record.depth.pixel, {h, w});
        }
    };

    class Normal : public RSPY_WorldRecordBase {
       public:
        RS_WorldCameraPerspectiveRecord record;
        Normal(
            const RS_WorldCameraPerspectiveRecord &rec,
            const rise::RS_DeviceLocation &device,
            std::shared_ptr<RSPY_WorldCallbackScope> scope
        )
            : RSPY_WorldRecordBase(device, std::move(scope)), record(rec) {}

        [[nodiscard]] RSize width() const { return record.width; }
        [[nodiscard]] RSize height() const { return record.height; }

        /// Pixel data as a [height, width, 3] float32 ndarray, empty when disabled.
        [[nodiscard]] RSPY_NdArray pixel() const {
            if (record.normal.object_num == 0 || !record.is_valid) {
                return _empty<float>();
            }
            const size_t w = record.width;
            const size_t h = record.height;
            return _ro(
                reinterpret_cast<float *>(record.normal.pixel), {h, w, static_cast<size_t>(3)}
            );
        }
    };

    class Motion : public RSPY_WorldRecordBase {
       public:
        RS_WorldCameraPerspectiveRecord record;
        Motion(
            const RS_WorldCameraPerspectiveRecord &rec,
            const rise::RS_DeviceLocation &device,
            std::shared_ptr<RSPY_WorldCallbackScope> scope
        )
            : RSPY_WorldRecordBase(device, std::move(scope)), record(rec) {}

        [[nodiscard]] RSize width() const { return record.width; }
        [[nodiscard]] RSize height() const { return record.height; }

        /// Pixel data as a [height, width, 2] float32 ndarray, empty when disabled.
        [[nodiscard]] RSPY_NdArray pixel() const {
            if (record.motion.object_num == 0 || !record.is_valid) {
                return _empty<float>();
            }
            const size_t w = record.width;
            const size_t h = record.height;
            return _ro(
                reinterpret_cast<float *>(record.motion.pixel), {h, w, static_cast<size_t>(2)}
            );
        }
    };

    class EntityInfo : public RSPY_WorldRecordBase {
       public:
        RS_WorldCameraPerspectiveRecord record;
        EntityInfo(
            const RS_WorldCameraPerspectiveRecord &rec,
            const rise::RS_DeviceLocation &device,
            std::shared_ptr<RSPY_WorldCallbackScope> scope
        )
            : RSPY_WorldRecordBase(device, std::move(scope)), record(rec) {}

        [[nodiscard]] RSize width() const { return record.width; }
        [[nodiscard]] RSize height() const { return record.height; }

        /// Entity type ids as a [height, width] uint32 ndarray, empty when disabled.
        [[nodiscard]] RSPY_NdArray entity_type() const {
            if (record.entity_info.object_num == 0 || !record.is_valid) {
                return _empty<uint32_t>();
            }
            const size_t w = record.width;
            const size_t h = record.height;
            return _ro(reinterpret_cast<uint32_t *>(record.entity_info.entity_type), {h, w});
        }

        /// Entity global ids as a [height, width] uint32 ndarray, empty when disabled.
        [[nodiscard]] RSPY_NdArray entity_gid() const {
            if (record.entity_info.object_num == 0 || !record.is_valid) {
                return _empty<uint32_t>();
            }
            const size_t w = record.width;
            const size_t h = record.height;
            return _ro(reinterpret_cast<uint32_t *>(record.entity_info.entity_gid), {h, w});
        }
    };

    class State : public RSPY_WorldRecordBase {
       public:
        RS_WorldCameraPerspectiveRecord record;
        State(
            const RS_WorldCameraPerspectiveRecord &rec,
            const rise::RS_DeviceLocation &device,
            std::shared_ptr<RSPY_WorldCallbackScope> scope
        )
            : RSPY_WorldRecordBase(device, std::move(scope)), record(rec) {}

        [[nodiscard]] RBigSize size() const { return record.camera_state.object_num; }

        [[nodiscard]] RSPY_NdArray position() const {
            return _ro(reinterpret_cast<RFloat *>(record.camera_state.position), size(), 3);
        }
        [[nodiscard]] RSPY_NdArray orientation() const {
            return _ro(reinterpret_cast<RFloat *>(record.camera_state.orientation), size(), 4);
        }
        [[nodiscard]] RSPY_NdArray focus_distance() const {
            return _ro(record.camera_state.focus_distance, size());
        }
        [[nodiscard]] RSPY_NdArray field_of_view() const {
            return _ro(record.camera_state.field_of_view, size());
        }
    };

    [[nodiscard]] RBigIndex step() const { return record.getStep(); }
    [[nodiscard]] RBigFloat time() const { return record.getTime(); }
    [[nodiscard]] RIndex camera_gid() const { return record.camera_gid; }
    [[nodiscard]] RIndex structure_gid() const { return record.structure_gid; }
    [[nodiscard]] RIndex rigid_body_sid() const { return record.rigid_body_sid; }
    [[nodiscard]] RSize width() const { return record.width; }
    [[nodiscard]] RSize height() const { return record.height; }
    [[nodiscard]] bool is_valid() const { return record.is_valid; }

    [[nodiscard]] RGB rgb() const { return RGB(record, _device, _scope); }
    [[nodiscard]] Depth depth() const { return Depth(record, _device, _scope); }
    [[nodiscard]] Normal normal() const { return Normal(record, _device, _scope); }
    [[nodiscard]] Motion motion() const { return Motion(record, _device, _scope); }
    [[nodiscard]] EntityInfo entity_info() const { return EntityInfo(record, _device, _scope); }
    [[nodiscard]] State state() const { return State(record, _device, _scope); }
};

class RSPY_WorldCameraStereoRecord : public RSPY_WorldRecordBase {
   public:
    RS_WorldCameraStereoRecord record;
    RSPY_WorldCameraStereoRecord(
        const RS_WorldCameraStereoRecord &rec,
        const rise::RS_DeviceLocation &device,
        std::shared_ptr<RSPY_WorldCallbackScope> scope
    )
        : RSPY_WorldRecordBase(device, std::move(scope)), record(rec) {}

    class RGB : public RSPY_WorldRecordBase {
       public:
        RS_WorldCameraRecordBase::RGB rgb;
        RSize w, h;
        bool valid;
        RGB(const RS_WorldCameraRecordBase::RGB &r,
            RSize w,
            RSize h,
            bool v,
            const rise::RS_DeviceLocation &device,
            std::shared_ptr<RSPY_WorldCallbackScope> scope)
            : RSPY_WorldRecordBase(device, std::move(scope)), rgb(r), w(w), h(h), valid(v) {}

        [[nodiscard]] RSize width() const { return w; }
        [[nodiscard]] RSize height() const { return h; }

        /// Pixel data as a [height, width, 3] uint8 ndarray.
        [[nodiscard]] RSPY_NdArray pixel() const {
            if (w == 0 || h == 0 || !valid) return _empty<uint8_t>();
            return _ro(
                reinterpret_cast<uint8_t *>(rgb.pixel),
                {static_cast<size_t>(h), static_cast<size_t>(w), static_cast<size_t>(3)}
            );
        }
    };

    class Depth : public RSPY_WorldRecordBase {
       public:
        RS_WorldCameraRecordBase::Depth depth;
        RSize w, h;
        bool valid;
        Depth(
            const RS_WorldCameraRecordBase::Depth &d,
            RSize w,
            RSize h,
            bool v,
            const rise::RS_DeviceLocation &device,
            std::shared_ptr<RSPY_WorldCallbackScope> scope
        )
            : RSPY_WorldRecordBase(device, std::move(scope)), depth(d), w(w), h(h), valid(v) {}

        [[nodiscard]] RSize width() const { return w; }
        [[nodiscard]] RSize height() const { return h; }

        /// Pixel data as a [height, width] float32 ndarray, empty when disabled.
        [[nodiscard]] RSPY_NdArray pixel() const {
            if (depth.object_num == 0 || !valid) return _empty<float>();
            return _ro(depth.pixel, {static_cast<size_t>(h), static_cast<size_t>(w)});
        }
    };

    class Normal : public RSPY_WorldRecordBase {
       public:
        RS_WorldCameraRecordBase::Normal normal;
        RSize w, h;
        bool valid;
        Normal(
            const RS_WorldCameraRecordBase::Normal &n,
            RSize w,
            RSize h,
            bool v,
            const rise::RS_DeviceLocation &device,
            std::shared_ptr<RSPY_WorldCallbackScope> scope
        )
            : RSPY_WorldRecordBase(device, std::move(scope)), normal(n), w(w), h(h), valid(v) {}

        [[nodiscard]] RSize width() const { return w; }
        [[nodiscard]] RSize height() const { return h; }

        /// Pixel data as a [height, width, 3] float32 ndarray, empty when disabled.
        [[nodiscard]] RSPY_NdArray pixel() const {
            if (normal.object_num == 0 || !valid) return _empty<float>();
            return _ro(
                reinterpret_cast<float *>(normal.pixel),
                {static_cast<size_t>(h), static_cast<size_t>(w), static_cast<size_t>(3)}
            );
        }
    };

    class Motion : public RSPY_WorldRecordBase {
       public:
        RS_WorldCameraRecordBase::Motion motion;
        RSize w, h;
        bool valid;
        Motion(
            const RS_WorldCameraRecordBase::Motion &m,
            RSize w,
            RSize h,
            bool v,
            const rise::RS_DeviceLocation &device,
            std::shared_ptr<RSPY_WorldCallbackScope> scope
        )
            : RSPY_WorldRecordBase(device, std::move(scope)), motion(m), w(w), h(h), valid(v) {}

        [[nodiscard]] RSize width() const { return w; }
        [[nodiscard]] RSize height() const { return h; }

        /// Pixel data as a [height, width, 2] float32 ndarray, empty when disabled.
        [[nodiscard]] RSPY_NdArray pixel() const {
            if (motion.object_num == 0 || !valid) return _empty<float>();
            return _ro(
                reinterpret_cast<float *>(motion.pixel),
                {static_cast<size_t>(h), static_cast<size_t>(w), static_cast<size_t>(2)}
            );
        }
    };

    class EntityInfo : public RSPY_WorldRecordBase {
       public:
        RS_WorldCameraRecordBase::EntityInfo entity_info;
        RSize w, h;
        bool valid;
        EntityInfo(
            const RS_WorldCameraRecordBase::EntityInfo &e,
            RSize w,
            RSize h,
            bool v,
            const rise::RS_DeviceLocation &device,
            std::shared_ptr<RSPY_WorldCallbackScope> scope
        )
            : RSPY_WorldRecordBase(device, std::move(scope)),
              entity_info(e),
              w(w),
              h(h),
              valid(v) {}

        [[nodiscard]] RSize width() const { return w; }
        [[nodiscard]] RSize height() const { return h; }

        /// Entity type ids as a [height, width] uint32 ndarray, empty when disabled.
        [[nodiscard]] RSPY_NdArray entity_type() const {
            if (entity_info.object_num == 0 || !valid) return _empty<uint32_t>();
            return _ro(
                reinterpret_cast<uint32_t *>(entity_info.entity_type),
                {static_cast<size_t>(h), static_cast<size_t>(w)}
            );
        }

        /// Entity global ids as a [height, width] uint32 ndarray, empty when disabled.
        [[nodiscard]] RSPY_NdArray entity_gid() const {
            if (entity_info.object_num == 0 || !valid) return _empty<uint32_t>();
            return _ro(
                reinterpret_cast<uint32_t *>(entity_info.entity_gid),
                {static_cast<size_t>(h), static_cast<size_t>(w)}
            );
        }
    };

    class State : public RSPY_WorldRecordBase {
       public:
        RS_WorldCameraRecordBase::State state;
        State(
            const RS_WorldCameraRecordBase::State &s,
            const rise::RS_DeviceLocation &device,
            std::shared_ptr<RSPY_WorldCallbackScope> scope
        )
            : RSPY_WorldRecordBase(device, std::move(scope)), state(s) {}

        [[nodiscard]] RBigSize size() const { return state.object_num; }

        [[nodiscard]] RSPY_NdArray position() const {
            return _ro(reinterpret_cast<RFloat *>(state.position), size(), 3);
        }
        [[nodiscard]] RSPY_NdArray orientation() const {
            return _ro(reinterpret_cast<RFloat *>(state.orientation), size(), 4);
        }
        [[nodiscard]] RSPY_NdArray focus_distance() const {
            return _ro(state.focus_distance, size());
        }
        [[nodiscard]] RSPY_NdArray field_of_view() const {
            return _ro(state.field_of_view, size());
        }
    };

    [[nodiscard]] RBigIndex step() const { return record.getStep(); }
    [[nodiscard]] RBigFloat time() const { return record.getTime(); }
    [[nodiscard]] RIndex camera_gid() const { return record.camera_gid; }
    [[nodiscard]] RIndex structure_gid() const { return record.structure_gid; }
    [[nodiscard]] RIndex rigid_body_sid() const { return record.rigid_body_sid; }
    [[nodiscard]] RSize width() const { return record.width; }
    [[nodiscard]] RSize height() const { return record.height; }
    [[nodiscard]] bool is_valid() const { return record.is_valid; }

    [[nodiscard]] RGB left_rgb() const {
        return RGB(record.left_rgb, record.width, record.height, record.is_valid, _device, _scope);
    }
    [[nodiscard]] RGB right_rgb() const {
        return RGB(record.right_rgb, record.width, record.height, record.is_valid, _device, _scope);
    }
    [[nodiscard]] Depth left_depth() const {
        return Depth(
            record.left_depth, record.width, record.height, record.is_valid, _device, _scope
        );
    }
    [[nodiscard]] Depth right_depth() const {
        return Depth(
            record.right_depth, record.width, record.height, record.is_valid, _device, _scope
        );
    }
    [[nodiscard]] Normal left_normal() const {
        return Normal(
            record.left_normal, record.width, record.height, record.is_valid, _device, _scope
        );
    }
    [[nodiscard]] Normal right_normal() const {
        return Normal(
            record.right_normal, record.width, record.height, record.is_valid, _device, _scope
        );
    }
    [[nodiscard]] Motion left_motion() const {
        return Motion(
            record.left_motion, record.width, record.height, record.is_valid, _device, _scope
        );
    }
    [[nodiscard]] Motion right_motion() const {
        return Motion(
            record.right_motion, record.width, record.height, record.is_valid, _device, _scope
        );
    }
    [[nodiscard]] EntityInfo left_entity_info() const {
        return EntityInfo(
            record.left_entity_info, record.width, record.height, record.is_valid, _device, _scope
        );
    }
    [[nodiscard]] EntityInfo right_entity_info() const {
        return EntityInfo(
            record.right_entity_info, record.width, record.height, record.is_valid, _device, _scope
        );
    }
    [[nodiscard]] State left_camera_state() const {
        return State(record.left_camera_state, _device, _scope);
    }
    [[nodiscard]] State right_camera_state() const {
        return State(record.right_camera_state, _device, _scope);
    }
};

class RSPY_WorldRaySensorRecord : public RSPY_WorldRecordBase {
   public:
    RS_WorldRaySensorRecord record;
    RSPY_WorldRaySensorRecord(
        const RS_WorldRaySensorRecord &rec,
        const rise::RS_DeviceLocation &device,
        std::shared_ptr<RSPY_WorldCallbackScope> scope
    )
        : RSPY_WorldRecordBase(device, std::move(scope)), record(rec) {}

    class Hit : public RSPY_WorldRecordBase {
       public:
        RS_WorldRaySensorRecord record;
        Hit(const RS_WorldRaySensorRecord &rec,
            const rise::RS_DeviceLocation &device,
            std::shared_ptr<RSPY_WorldCallbackScope> scope)
            : RSPY_WorldRecordBase(device, std::move(scope)), record(rec) {}

        [[nodiscard]] RSize size() const { return record.ray_num; }

        /// Hit flag per ray as a [ray_num] uint8 ndarray, empty when disabled.
        [[nodiscard]] RSPY_NdArray is_hit() const {
            if (record.hit.object_num == 0 || !record.is_valid) return _empty<uint8_t>();
            return _ro(reinterpret_cast<uint8_t *>(record.hit.is_hit), record.ray_num);
        }

        /// Hit distance per ray as a [ray_num] float ndarray, empty when disabled.
        [[nodiscard]] RSPY_NdArray distance() const {
            if (record.hit.object_num == 0 || !record.is_valid) return _empty<RFloat>();
            return _ro(record.hit.distance, record.ray_num);
        }

        /// Hit position per ray as a [ray_num, 3] float ndarray, empty when disabled.
        [[nodiscard]] RSPY_NdArray hit_position() const {
            if (record.hit.object_num == 0 || !record.is_valid) return _empty<RFloat>();
            return _ro(reinterpret_cast<RFloat *>(record.hit.hit_position), record.ray_num, 3);
        }
    };

    class EntityInfo : public RSPY_WorldRecordBase {
       public:
        RS_WorldRaySensorRecord record;
        EntityInfo(
            const RS_WorldRaySensorRecord &rec,
            const rise::RS_DeviceLocation &device,
            std::shared_ptr<RSPY_WorldCallbackScope> scope
        )
            : RSPY_WorldRecordBase(device, std::move(scope)), record(rec) {}

        [[nodiscard]] RSize size() const { return record.ray_num; }

        /// Hit entity global id per ray as a [ray_num] uint32 ndarray, empty when disabled.
        [[nodiscard]] RSPY_NdArray entity_gid() const {
            if (record.entity_info.object_num == 0 || !record.is_valid) return _empty<uint32_t>();
            return _ro(reinterpret_cast<uint32_t *>(record.entity_info.entity_gid), record.ray_num);
        }

        /// Hit entity type per ray as a [ray_num] uint32 ndarray, empty when disabled.
        [[nodiscard]] RSPY_NdArray entity_type() const {
            if (record.entity_info.object_num == 0 || !record.is_valid) return _empty<uint32_t>();
            return _ro(
                reinterpret_cast<uint32_t *>(record.entity_info.entity_type), record.ray_num
            );
        }
    };

    class EntityDetail : public RSPY_WorldRecordBase {
       public:
        RS_WorldRaySensorRecord record;
        EntityDetail(
            const RS_WorldRaySensorRecord &rec,
            const rise::RS_DeviceLocation &device,
            std::shared_ptr<RSPY_WorldCallbackScope> scope
        )
            : RSPY_WorldRecordBase(device, std::move(scope)), record(rec) {}

        [[nodiscard]] RSize size() const { return record.ray_num; }

        /// Hit body id per ray as a [ray_num] uint32 ndarray, empty when disabled.
        [[nodiscard]] RSPY_NdArray body_sid() const {
            if (record.entity_detail.object_num == 0 || !record.is_valid) return _empty<uint32_t>();
            return _ro(reinterpret_cast<uint32_t *>(record.entity_detail.body_sid), record.ray_num);
        }

        /// Hit segment id per ray as a [ray_num] uint32 ndarray, empty when disabled.
        [[nodiscard]] RSPY_NdArray segment_bid() const {
            if (record.entity_detail.object_num == 0 || !record.is_valid) return _empty<uint32_t>();
            return _ro(
                reinterpret_cast<uint32_t *>(record.entity_detail.segment_bid), record.ray_num
            );
        }

        /// Hit voxel id per ray as a [ray_num] uint32 ndarray, empty when disabled.
        [[nodiscard]] RSPY_NdArray voxel_sid() const {
            if (record.entity_detail.object_num == 0 || !record.is_valid) return _empty<uint32_t>();
            return _ro(
                reinterpret_cast<uint32_t *>(record.entity_detail.voxel_sid), record.ray_num
            );
        }
    };

    class Material : public RSPY_WorldRecordBase {
       public:
        RS_WorldRaySensorRecord record;
        Material(
            const RS_WorldRaySensorRecord &rec,
            const rise::RS_DeviceLocation &device,
            std::shared_ptr<RSPY_WorldCallbackScope> scope
        )
            : RSPY_WorldRecordBase(device, std::move(scope)), record(rec) {}

        [[nodiscard]] RSize size() const { return record.ray_num; }

        /// Hit material id per ray as a [ray_num] uint32 ndarray, empty when disabled.
        [[nodiscard]] RSPY_NdArray material_id() const {
            if (record.material.object_num == 0 || !record.is_valid) return _empty<uint32_t>();
            return _ro(reinterpret_cast<uint32_t *>(record.material.material_id), record.ray_num);
        }

        /// Hit material emission per ray as a [ray_num] float ndarray, empty when disabled.
        [[nodiscard]] RSPY_NdArray emission() const {
            if (record.material.object_num == 0 || !record.is_valid) return _empty<RFloat>();
            return _ro(record.material.emission, record.ray_num);
        }
    };

    class Normal : public RSPY_WorldRecordBase {
       public:
        RS_WorldRaySensorRecord record;
        Normal(
            const RS_WorldRaySensorRecord &rec,
            const rise::RS_DeviceLocation &device,
            std::shared_ptr<RSPY_WorldCallbackScope> scope
        )
            : RSPY_WorldRecordBase(device, std::move(scope)), record(rec) {}

        [[nodiscard]] RSize size() const { return record.ray_num; }

        /// Hit normal per ray as a [ray_num, 3] float ndarray, empty when disabled.
        [[nodiscard]] RSPY_NdArray normal() const {
            if (record.normal.object_num == 0 || !record.is_valid) return _empty<RFloat>();
            return _ro(reinterpret_cast<RFloat *>(record.normal.normal), record.ray_num, 3);
        }
    };

    class Velocity : public RSPY_WorldRecordBase {
       public:
        RS_WorldRaySensorRecord record;
        Velocity(
            const RS_WorldRaySensorRecord &rec,
            const rise::RS_DeviceLocation &device,
            std::shared_ptr<RSPY_WorldCallbackScope> scope
        )
            : RSPY_WorldRecordBase(device, std::move(scope)), record(rec) {}

        [[nodiscard]] RSize size() const { return record.ray_num; }

        /// Hit world velocity per ray as a [ray_num, 3] float ndarray, empty when disabled.
        [[nodiscard]] RSPY_NdArray v_hit() const {
            if (record.velocity.object_num == 0 || !record.is_valid) return _empty<RFloat>();
            return _ro(reinterpret_cast<RFloat *>(record.velocity.v_hit), record.ray_num, 3);
        }

        /// Relative velocity per ray as a [ray_num, 3] float ndarray, empty when disabled.
        [[nodiscard]] RSPY_NdArray v_rel() const {
            if (record.velocity.object_num == 0 || !record.is_valid) return _empty<RFloat>();
            return _ro(reinterpret_cast<RFloat *>(record.velocity.v_rel), record.ray_num, 3);
        }

        /// Radial velocity per ray as a [ray_num] float ndarray, empty when disabled.
        [[nodiscard]] RSPY_NdArray v_radial() const {
            if (record.velocity.object_num == 0 || !record.is_valid) return _empty<RFloat>();
            return _ro(record.velocity.v_radial, record.ray_num);
        }
    };

    class State : public RSPY_WorldRecordBase {
       public:
        RS_WorldRaySensorRecord record;
        State(
            const RS_WorldRaySensorRecord &rec,
            const rise::RS_DeviceLocation &device,
            std::shared_ptr<RSPY_WorldCallbackScope> scope
        )
            : RSPY_WorldRecordBase(device, std::move(scope)), record(rec) {}

        [[nodiscard]] RBigSize size() const { return record.sensor_state.object_num; }

        [[nodiscard]] RSPY_NdArray position() const {
            return _ro(reinterpret_cast<RFloat *>(record.sensor_state.position), size(), 3);
        }
        [[nodiscard]] RSPY_NdArray orientation() const {
            return _ro(reinterpret_cast<RFloat *>(record.sensor_state.orientation), size(), 4);
        }
    };

    [[nodiscard]] RBigIndex step() const { return record.getStep(); }
    [[nodiscard]] RBigFloat time() const { return record.getTime(); }
    [[nodiscard]] RIndex sensor_gid() const { return record.sensor_gid; }
    [[nodiscard]] RIndex structure_gid() const { return record.structure_gid; }
    [[nodiscard]] RIndex rigid_body_sid() const { return record.rigid_body_sid; }
    [[nodiscard]] RSize ray_num() const { return record.ray_num; }
    [[nodiscard]] bool is_valid() const { return record.is_valid; }

    [[nodiscard]] Hit hit() const { return Hit(record, _device, _scope); }
    [[nodiscard]] EntityInfo entity_info() const { return EntityInfo(record, _device, _scope); }
    [[nodiscard]] EntityDetail entity_detail() const {
        return EntityDetail(record, _device, _scope);
    }
    [[nodiscard]] Material material() const { return Material(record, _device, _scope); }
    [[nodiscard]] Normal normal() const { return Normal(record, _device, _scope); }
    [[nodiscard]] Velocity velocity() const { return Velocity(record, _device, _scope); }
    [[nodiscard]] State state() const { return State(record, _device, _scope); }
};

class RSPY_WorldIntersectRegionRecord : public RSPY_WorldRecordBase {
   public:
    RS_WorldIntersectRegionRecord record;
    RSPY_WorldIntersectRegionRecord(
        const RS_WorldIntersectRegionRecord &rec,
        const rise::RS_DeviceLocation &device,
        std::shared_ptr<RSPY_WorldCallbackScope> scope
    )
        : RSPY_WorldRecordBase(device, std::move(scope)), record(rec) {}

    class Membership : public RSPY_WorldRecordBase {
       public:
        RS_WorldIntersectRegionRecord record;
        Membership(
            const RS_WorldIntersectRegionRecord &rec,
            const rise::RS_DeviceLocation &device,
            std::shared_ptr<RSPY_WorldCallbackScope> scope
        )
            : RSPY_WorldRecordBase(device, std::move(scope)), record(rec) {}

        [[nodiscard]] RBigSize size() const { return record.memberships.object_num; }

        [[nodiscard]] RSPY_NdArray structure_gid() const {
            return _ro(record.memberships.structure_gid, size());
        }

        [[nodiscard]] RSPY_NdArray closest_relative_position() const {
            return _ro(
                reinterpret_cast<RFloat *>(record.memberships.closest_relative_position), size(), 3
            );
        }
    };

    [[nodiscard]] RBigIndex step() const { return record.getStep(); }
    [[nodiscard]] RBigFloat time() const { return record.getTime(); }
    [[nodiscard]] RIndex record_gid() const { return record.record_gid; }

    [[nodiscard]] Membership memberships() const { return Membership(record, _device, _scope); }
};

/// Bind the runtime world record snapshot types.
void initRSPYWorldRecord(nb::module_ &m);

#endif  // RSPY_INIT_WORLD_RECORD_H
