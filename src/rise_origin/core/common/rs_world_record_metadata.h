// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_RECORD_METADATA_H
#define RS_WORLD_RECORD_METADATA_H

#include <array>

#include "rise_origin/core/common/rs_world_object_group_metadata.h"
#include "rise_origin/core/rs_world_record.h"
#include "rise_origin/utils/memory/rs_memory.h"

namespace rise {

/*****************************************************************
 * Metadata classes
 *****************************************************************/
/**
 * @brief Structure of a structure record, holding the sub-record metadata every structure record
 * assembles.
 */
struct RS_WorldStructureRecordMetaDataBase : RS_WorldObjectGroupMetaDataBase,
                                             RS_WorldObjectGroupMetaDataBase::RootInfo {
    /// The root, named again so it does not read as the container's nested type.
    using RootInfo = RS_WorldObjectGroupMetaDataBase::RootInfo;

    /// Structure of a voxel sub-record.
    struct Voxel : ObjectInfo {
        void fromData(const RS_WorldStructureRecordBase::Voxel& voxel) {
            object_num = voxel.object_num;
            required_memory_size =
                RS_WorldStructureRecordBase::Voxel::getRequiredMemorySize(object_num);
        }
    };

    /// Structure of a link sub-record.
    struct Link : ObjectInfo {
        void fromData(const RS_WorldStructureRecordBase::Link& link) {
            object_num = link.object_num;
            required_memory_size =
                RS_WorldStructureRecordBase::Link::getRequiredMemorySize(object_num);
        }
    };

    /// Structure of a rigid body sub-record.
    struct RigidBody : ObjectInfo {
        void fromData(const RS_WorldStructureRecordBase::RigidBody& rigid_body) {
            object_num = rigid_body.object_num;
            required_memory_size =
                RS_WorldStructureRecordBase::RigidBody::getRequiredMemorySize(object_num);
        }
    };

    /// Structure of a joint sub-record.
    struct Joint : ObjectInfo {
        void fromData(const RS_WorldStructureRecordBase::Joint& joint) {
            object_num = joint.object_num;
            required_memory_size =
                RS_WorldStructureRecordBase::Joint::getRequiredMemorySize(object_num);
        }
    };
};

/**
 * @brief Structure of RS_WorldStructureVoxelRecord.
 */
struct RS_WorldStructureVoxelRecordMetaData : RS_WorldStructureRecordMetaDataBase {
    /// Structure global id.
    RIndex structure_gid = RS_NULL_INDEX;

    /// Structure of the voxel sub-record.
    Voxel voxels;

    /// Structure of the link sub-record.
    Link links;

    /// Structure of the rigid body sub-record.
    RigidBody rigid_bodies;

    /// Structure of the joint sub-record.
    Joint joints;

    void fromData(const RS_WorldStructureVoxelRecord& record) {
        is_valid = record.is_valid;
        structure_gid = record.structure_gid;
        voxels.fromData(record.voxels);
        links.fromData(record.links);
        rigid_bodies.fromData(record.rigid_bodies);
        joints.fromData(record.joints);
        required_memory_size = is_valid ? RS_WorldStructureVoxelRecord::getRequiredMemorySize(
                                              voxels.object_num,
                                              links.object_num,
                                              rigid_bodies.object_num,
                                              joints.object_num
                                          )
                                        : 0;
    }

    void toData(const RS_MemoryPtr& root, RS_WorldStructureVoxelRecord& record) const {
        record.structure_gid = structure_gid;
        if (!is_valid || root.empty()) return;
        record.initFromMemory(
            root, voxels.object_num, links.object_num, rigid_bodies.object_num, joints.object_num
        );
    }

    template <typename Serializer>
    void serialize(Serializer& s) {
        RootInfo::serialize(s);
        s("structure_gid", structure_gid);
        s("voxels", voxels);
        s("links", links);
        s("rigid_bodies", rigid_bodies);
        s("joints", joints);
    }
};

/**
 * @brief Structure of a camera record, holding the sub-record metadata every camera record
 * assembles.
 */
struct RS_WorldCameraRecordMetaDataBase : RS_WorldObjectGroupMetaDataBase,
                                          RS_WorldObjectGroupMetaDataBase::RootInfo {
    /// The root, named again so it does not read as the container's nested type.
    using RootInfo = RS_WorldObjectGroupMetaDataBase::RootInfo;

    /// Structure of a color sub-record.
    struct RGB : ObjectInfo {
        void fromData(const RS_WorldCameraRecordBase::RGB& rgb) {
            object_num = rgb.object_num;
            required_memory_size = RS_WorldCameraRecordBase::RGB::getRequiredMemorySize(object_num);
        }
    };

    /// Structure of a depth sub-record.
    struct Depth : ObjectInfo {
        void fromData(const RS_WorldCameraRecordBase::Depth& depth) {
            object_num = depth.object_num;
            required_memory_size =
                RS_WorldCameraRecordBase::Depth::getRequiredMemorySize(object_num);
        }
    };

    /// Structure of a normal sub-record.
    struct Normal : ObjectInfo {
        void fromData(const RS_WorldCameraRecordBase::Normal& normal) {
            object_num = normal.object_num;
            required_memory_size =
                RS_WorldCameraRecordBase::Normal::getRequiredMemorySize(object_num);
        }
    };

    /// Structure of a motion sub-record.
    struct Motion : ObjectInfo {
        void fromData(const RS_WorldCameraRecordBase::Motion& motion) {
            object_num = motion.object_num;
            required_memory_size =
                RS_WorldCameraRecordBase::Motion::getRequiredMemorySize(object_num);
        }
    };

    /// Structure of an entity info sub-record.
    struct EntityInfo : ObjectInfo {
        void fromData(const RS_WorldCameraRecordBase::EntityInfo& entity_info) {
            object_num = entity_info.object_num;
            required_memory_size =
                RS_WorldCameraRecordBase::EntityInfo::getRequiredMemorySize(object_num);
        }
    };

    /// Structure of a camera state sub-record.
    struct State : ObjectInfo {
        void fromData(const RS_WorldCameraRecordBase::State& state) {
            object_num = state.object_num;
            required_memory_size =
                RS_WorldCameraRecordBase::State::getRequiredMemorySize(object_num);
        }
    };
};

/**
 * @brief Structure of RS_WorldCameraPerspectiveRecord.
 */
struct RS_WorldCameraPerspectiveRecordMetaData : RS_WorldCameraRecordMetaDataBase {
    /// Camera global id.
    RIndex camera_gid = RS_NULL_INDEX;

    /// Linked structure global id.
    RIndex structure_gid = RS_NULL_INDEX;

    /// Linked rigid body id in the structure.
    RIndex rigid_body_sid = RS_NULL_INDEX;

    /// Frame width in pixels.
    RSize width = 0;

    /// Frame height in pixels.
    RSize height = 0;

    /// Structure of the color sub-record.
    RGB rgb;

    /// Structure of the depth sub-record.
    Depth depth;

    /// Structure of the normal sub-record.
    Normal normal;

    /// Structure of the motion sub-record.
    Motion motion;

    /// Structure of the entity info sub-record.
    EntityInfo entity_info;

    /// Structure of the camera state sub-record.
    State camera_state;

    void fromData(const RS_WorldCameraPerspectiveRecord& record) {
        is_valid = record.is_valid;
        camera_gid = record.camera_gid;
        structure_gid = record.structure_gid;
        rigid_body_sid = record.rigid_body_sid;
        width = record.width;
        height = record.height;
        rgb.fromData(record.rgb);
        depth.fromData(record.depth);
        normal.fromData(record.normal);
        motion.fromData(record.motion);
        entity_info.fromData(record.entity_info);
        camera_state.fromData(record.camera_state);
        required_memory_size = is_valid ? RS_WorldCameraPerspectiveRecord::getRequiredMemorySize(
                                              rgb.object_num,
                                              depth.object_num,
                                              normal.object_num,
                                              motion.object_num,
                                              entity_info.object_num,
                                              camera_state.object_num
                                          )
                                        : 0;
    }

    void toData(const RS_MemoryPtr& root, RS_WorldCameraPerspectiveRecord& record) const {
        record.camera_gid = camera_gid;
        record.structure_gid = structure_gid;
        record.rigid_body_sid = rigid_body_sid;
        record.width = width;
        record.height = height;
        if (!is_valid || root.empty()) return;
        record.initFromMemory(
            root,
            rgb.object_num,
            depth.object_num,
            normal.object_num,
            motion.object_num,
            entity_info.object_num,
            camera_state.object_num
        );
    }

    template <typename Serializer>
    void serialize(Serializer& s) {
        RootInfo::serialize(s);
        s("camera_gid", camera_gid);
        s("structure_gid", structure_gid);
        s("rigid_body_sid", rigid_body_sid);
        s("width", width);
        s("height", height);
        s("rgb", rgb);
        s("depth", depth);
        s("normal", normal);
        s("motion", motion);
        s("entity_info", entity_info);
        s("camera_state", camera_state);
    }
};

/**
 * @brief Structure of RS_WorldCameraStereoRecord, which stores every sub-record once per eye.
 */
struct RS_WorldCameraStereoRecordMetaData : RS_WorldCameraRecordMetaDataBase {
    /// Camera global id.
    RIndex camera_gid = RS_NULL_INDEX;

    /// Linked structure global id.
    RIndex structure_gid = RS_NULL_INDEX;

    /// Linked rigid body id in the structure.
    RIndex rigid_body_sid = RS_NULL_INDEX;

    /// Frame width in pixels, per eye.
    RSize width = 0;

    /// Frame height in pixels, per eye.
    RSize height = 0;

    /// Structure of the left eye color sub-record.
    RGB left_rgb;

    /// Structure of the right eye color sub-record.
    RGB right_rgb;

    /// Structure of the left eye depth sub-record.
    Depth left_depth;

    /// Structure of the right eye depth sub-record.
    Depth right_depth;

    /// Structure of the left eye normal sub-record.
    Normal left_normal;

    /// Structure of the right eye normal sub-record.
    Normal right_normal;

    /// Structure of the left eye motion sub-record.
    Motion left_motion;

    /// Structure of the right eye motion sub-record.
    Motion right_motion;

    /// Structure of the left eye entity info sub-record.
    EntityInfo left_entity_info;

    /// Structure of the right eye entity info sub-record.
    EntityInfo right_entity_info;

    /// Structure of the left eye camera state sub-record.
    State left_camera_state;

    /// Structure of the right eye camera state sub-record.
    State right_camera_state;

    void fromData(const RS_WorldCameraStereoRecord& record) {
        is_valid = record.is_valid;
        camera_gid = record.camera_gid;
        structure_gid = record.structure_gid;
        rigid_body_sid = record.rigid_body_sid;
        width = record.width;
        height = record.height;
        left_rgb.fromData(record.left_rgb);
        right_rgb.fromData(record.right_rgb);
        left_depth.fromData(record.left_depth);
        right_depth.fromData(record.right_depth);
        left_normal.fromData(record.left_normal);
        right_normal.fromData(record.right_normal);
        left_motion.fromData(record.left_motion);
        right_motion.fromData(record.right_motion);
        left_entity_info.fromData(record.left_entity_info);
        right_entity_info.fromData(record.right_entity_info);
        left_camera_state.fromData(record.left_camera_state);
        right_camera_state.fromData(record.right_camera_state);
        required_memory_size = is_valid ? RS_WorldCameraStereoRecord::getRequiredMemorySize(
                                              left_rgb.object_num,
                                              left_depth.object_num,
                                              left_normal.object_num,
                                              left_motion.object_num,
                                              left_entity_info.object_num,
                                              left_camera_state.object_num
                                          )
                                        : 0;
    }

    void toData(const RS_MemoryPtr& root, RS_WorldCameraStereoRecord& record) const {
        record.camera_gid = camera_gid;
        record.structure_gid = structure_gid;
        record.rigid_body_sid = rigid_body_sid;
        record.width = width;
        record.height = height;
        if (!is_valid || root.empty()) return;
        record.initFromMemory(
            root,
            left_rgb.object_num,
            left_depth.object_num,
            left_normal.object_num,
            left_motion.object_num,
            left_entity_info.object_num,
            left_camera_state.object_num
        );
    }

    template <typename Serializer>
    void serialize(Serializer& s) {
        RootInfo::serialize(s);
        s("camera_gid", camera_gid);
        s("structure_gid", structure_gid);
        s("rigid_body_sid", rigid_body_sid);
        s("width", width);
        s("height", height);
        s("left_rgb", left_rgb);
        s("right_rgb", right_rgb);
        s("left_depth", left_depth);
        s("right_depth", right_depth);
        s("left_normal", left_normal);
        s("right_normal", right_normal);
        s("left_motion", left_motion);
        s("right_motion", right_motion);
        s("left_entity_info", left_entity_info);
        s("right_entity_info", right_entity_info);
        s("left_camera_state", left_camera_state);
        s("right_camera_state", right_camera_state);
    }
};

/**
 * @brief Structure of a ray sensor record, holding the sub-record metadata every ray sensor record
 * assembles.
 */
struct RS_WorldRaySensorRecordMetaDataBase : RS_WorldObjectGroupMetaDataBase,
                                             RS_WorldObjectGroupMetaDataBase::RootInfo {
    /// The root, named again so it does not read as the container's nested type.
    using RootInfo = RS_WorldObjectGroupMetaDataBase::RootInfo;

    /// Structure of a hit sub-record.
    struct Hit : ObjectInfo {
        void fromData(const RS_WorldRaySensorRecordBase::Hit& hit) {
            object_num = hit.object_num;
            required_memory_size =
                RS_WorldRaySensorRecordBase::Hit::getRequiredMemorySize(object_num);
        }
    };

    /// Structure of an entity info sub-record.
    struct EntityInfo : ObjectInfo {
        void fromData(const RS_WorldRaySensorRecordBase::EntityInfo& entity_info) {
            object_num = entity_info.object_num;
            required_memory_size =
                RS_WorldRaySensorRecordBase::EntityInfo::getRequiredMemorySize(object_num);
        }
    };

    /// Structure of an entity detail sub-record.
    struct EntityDetail : ObjectInfo {
        void fromData(const RS_WorldRaySensorRecordBase::EntityDetail& entity_detail) {
            object_num = entity_detail.object_num;
            required_memory_size =
                RS_WorldRaySensorRecordBase::EntityDetail::getRequiredMemorySize(object_num);
        }
    };

    /// Structure of a material sub-record.
    struct Material : ObjectInfo {
        void fromData(const RS_WorldRaySensorRecordBase::Material& material) {
            object_num = material.object_num;
            required_memory_size =
                RS_WorldRaySensorRecordBase::Material::getRequiredMemorySize(object_num);
        }
    };

    /// Structure of a normal sub-record.
    struct Normal : ObjectInfo {
        void fromData(const RS_WorldRaySensorRecordBase::Normal& normal) {
            object_num = normal.object_num;
            required_memory_size =
                RS_WorldRaySensorRecordBase::Normal::getRequiredMemorySize(object_num);
        }
    };

    /// Structure of a velocity sub-record.
    struct Velocity : ObjectInfo {
        void fromData(const RS_WorldRaySensorRecordBase::Velocity& velocity) {
            object_num = velocity.object_num;
            required_memory_size =
                RS_WorldRaySensorRecordBase::Velocity::getRequiredMemorySize(object_num);
        }
    };

    /// Structure of a sensor state sub-record.
    struct State : ObjectInfo {
        void fromData(const RS_WorldRaySensorRecordBase::State& state) {
            object_num = state.object_num;
            required_memory_size =
                RS_WorldRaySensorRecordBase::State::getRequiredMemorySize(object_num);
        }
    };
};

/**
 * @brief Structure of RS_WorldRaySensorRecord.
 */
struct RS_WorldRaySensorRecordMetaData : RS_WorldRaySensorRecordMetaDataBase {
    /// Sensor global id.
    RIndex sensor_gid = RS_NULL_INDEX;

    /// Linked structure global id.
    RIndex structure_gid = RS_NULL_INDEX;

    /// Linked rigid body id in the structure.
    RIndex rigid_body_sid = RS_NULL_INDEX;

    /// Number of rays the sensor casts.
    RSize ray_num = 0;

    /// Structure of the hit sub-record.
    Hit hit;

    /// Structure of the entity info sub-record.
    EntityInfo entity_info;

    /// Structure of the entity detail sub-record.
    EntityDetail entity_detail;

    /// Structure of the material sub-record.
    Material material;

    /// Structure of the normal sub-record.
    Normal normal;

    /// Structure of the velocity sub-record.
    Velocity velocity;

    /// Structure of the sensor state sub-record.
    State sensor_state;

    void fromData(const RS_WorldRaySensorRecord& record) {
        is_valid = record.is_valid;
        sensor_gid = record.sensor_gid;
        structure_gid = record.structure_gid;
        rigid_body_sid = record.rigid_body_sid;
        ray_num = record.ray_num;
        hit.fromData(record.hit);
        entity_info.fromData(record.entity_info);
        entity_detail.fromData(record.entity_detail);
        material.fromData(record.material);
        normal.fromData(record.normal);
        velocity.fromData(record.velocity);
        sensor_state.fromData(record.sensor_state);
        required_memory_size = is_valid ? RS_WorldRaySensorRecord::getRequiredMemorySize(
                                              hit.object_num,
                                              entity_info.object_num,
                                              entity_detail.object_num,
                                              material.object_num,
                                              normal.object_num,
                                              velocity.object_num,
                                              sensor_state.object_num
                                          )
                                        : 0;
    }

    void toData(const RS_MemoryPtr& root, RS_WorldRaySensorRecord& record) const {
        record.sensor_gid = sensor_gid;
        record.structure_gid = structure_gid;
        record.rigid_body_sid = rigid_body_sid;
        record.ray_num = ray_num;
        if (!is_valid || root.empty()) return;
        record.initFromMemory(
            root,
            hit.object_num,
            entity_info.object_num,
            entity_detail.object_num,
            material.object_num,
            normal.object_num,
            velocity.object_num,
            sensor_state.object_num
        );
    }

    template <typename Serializer>
    void serialize(Serializer& s) {
        RootInfo::serialize(s);
        s("sensor_gid", sensor_gid);
        s("structure_gid", structure_gid);
        s("rigid_body_sid", rigid_body_sid);
        s("ray_num", ray_num);
        s("hit", hit);
        s("entity_info", entity_info);
        s("entity_detail", entity_detail);
        s("material", material);
        s("normal", normal);
        s("velocity", velocity);
        s("sensor_state", sensor_state);
    }
};

/**
 * @brief Structure of an intersect region record, holding the sub-record metadata every intersect
 * region record assembles.
 */
struct RS_WorldIntersectRegionRecordMetaDataBase : RS_WorldObjectGroupMetaDataBase,
                                                   RS_WorldObjectGroupMetaDataBase::RootInfo {
    /// The root, named again so it does not read as the container's nested type.
    using RootInfo = RS_WorldObjectGroupMetaDataBase::RootInfo;

    /// Structure of a membership sub-record.
    struct Membership : ObjectInfo {
        void fromData(const RS_WorldIntersectRegionRecordBase::Membership& membership) {
            object_num = membership.object_num;
            required_memory_size =
                RS_WorldIntersectRegionRecordBase::Membership::getRequiredMemorySize(object_num);
        }
    };
};

/**
 * @brief Structure of RS_WorldIntersectRegionRecord.
 */
struct RS_WorldIntersectRegionRecordMetaData : RS_WorldIntersectRegionRecordMetaDataBase {
    /// Record global id.
    RIndex record_gid = RS_NULL_INDEX;

    /// Structure of the membership sub-record.
    Membership memberships;

    void fromData(const RS_WorldIntersectRegionRecord& record) {
        is_valid = record.is_valid;
        record_gid = record.record_gid;
        memberships.fromData(record.memberships);
        required_memory_size =
            is_valid ? RS_WorldIntersectRegionRecord::getRequiredMemorySize(memberships.object_num)
                     : 0;
    }

    void toData(const RS_MemoryPtr& root, RS_WorldIntersectRegionRecord& record) const {
        record.record_gid = record_gid;
        if (!is_valid || root.empty()) return;
        record.initFromMemory(root, memberships.object_num);
    }

    template <typename Serializer>
    void serialize(Serializer& s) {
        RootInfo::serialize(s);
        s("record_gid", record_gid);
        s("memberships", memberships);
    }
};

/*****************************************************************
 * RS_WorldMetaDataOf specializations
 *****************************************************************/
template <>
struct RS_WorldMetaDataOf<RS_WorldStructureVoxelRecord> {
    using Type = RS_WorldStructureVoxelRecordMetaData;
};

template <>
struct RS_WorldMetaDataOf<RS_WorldCameraPerspectiveRecord> {
    using Type = RS_WorldCameraPerspectiveRecordMetaData;
};

template <>
struct RS_WorldMetaDataOf<RS_WorldCameraStereoRecord> {
    using Type = RS_WorldCameraStereoRecordMetaData;
};

template <>
struct RS_WorldMetaDataOf<RS_WorldRaySensorRecord> {
    using Type = RS_WorldRaySensorRecordMetaData;
};

template <>
struct RS_WorldMetaDataOf<RS_WorldIntersectRegionRecord> {
    using Type = RS_WorldIntersectRegionRecordMetaData;
};

/*****************************************************************
 * Root and object access
 *****************************************************************/
/**
 * @brief Returns the root of a record, its metadata and the memory its step and time sit in.
 */
template <typename MetaData>
inline RS_WorldObjectGroupMetaDataBase::RootMemory
getRoot(MetaData& metadata, const RS_WorldRootRecord& record) {
    return {&metadata, record.root.slice(0, RS_WorldRootRecord::getRequiredMemorySize())};
}

/**
 * @brief Returns the objects of a structure voxel record, in the order they were laid out.
 */
inline auto getObjects(
    RS_WorldStructureVoxelRecordMetaData& metadata,
    const RS_WorldStructureVoxelRecord& record
) {
    return std::array<RS_WorldObjectGroupMetaDataBase::ObjectMemory, 4>{
        {{&metadata.voxels, record.voxels.root},
         {&metadata.links, record.links.root},
         {&metadata.rigid_bodies, record.rigid_bodies.root},
         {&metadata.joints, record.joints.root}}
    };
}

/**
 * @brief Returns the objects of a perspective camera record, in the order they were laid out.
 */
inline auto getObjects(
    RS_WorldCameraPerspectiveRecordMetaData& metadata,
    const RS_WorldCameraPerspectiveRecord& record
) {
    return std::array<RS_WorldObjectGroupMetaDataBase::ObjectMemory, 6>{
        {{&metadata.rgb, record.rgb.root},
         {&metadata.depth, record.depth.root},
         {&metadata.normal, record.normal.root},
         {&metadata.motion, record.motion.root},
         {&metadata.entity_info, record.entity_info.root},
         {&metadata.camera_state, record.camera_state.root}}
    };
}

/**
 * @brief Returns the objects of a stereo camera record, in the order they were laid out.
 */
inline auto
getObjects(RS_WorldCameraStereoRecordMetaData& metadata, const RS_WorldCameraStereoRecord& record) {
    return std::array<RS_WorldObjectGroupMetaDataBase::ObjectMemory, 12>{
        {{&metadata.left_rgb, record.left_rgb.root},
         {&metadata.right_rgb, record.right_rgb.root},
         {&metadata.left_depth, record.left_depth.root},
         {&metadata.right_depth, record.right_depth.root},
         {&metadata.left_normal, record.left_normal.root},
         {&metadata.right_normal, record.right_normal.root},
         {&metadata.left_motion, record.left_motion.root},
         {&metadata.right_motion, record.right_motion.root},
         {&metadata.left_entity_info, record.left_entity_info.root},
         {&metadata.right_entity_info, record.right_entity_info.root},
         {&metadata.left_camera_state, record.left_camera_state.root},
         {&metadata.right_camera_state, record.right_camera_state.root}}
    };
}

/**
 * @brief Returns the objects of a ray sensor record, in the order they were laid out.
 */
inline auto
getObjects(RS_WorldRaySensorRecordMetaData& metadata, const RS_WorldRaySensorRecord& record) {
    return std::array<RS_WorldObjectGroupMetaDataBase::ObjectMemory, 7>{
        {{&metadata.hit, record.hit.root},
         {&metadata.entity_info, record.entity_info.root},
         {&metadata.entity_detail, record.entity_detail.root},
         {&metadata.material, record.material.root},
         {&metadata.normal, record.normal.root},
         {&metadata.velocity, record.velocity.root},
         {&metadata.sensor_state, record.sensor_state.root}}
    };
}

/**
 * @brief Returns the objects of an intersect region record, in the order they were laid out.
 */
inline auto getObjects(
    RS_WorldIntersectRegionRecordMetaData& metadata,
    const RS_WorldIntersectRegionRecord& record
) {
    return std::array<RS_WorldObjectGroupMetaDataBase::ObjectMemory, 1>{
        {{&metadata.memberships, record.memberships.root}}
    };
}

}  // namespace rise

#endif  // RS_WORLD_RECORD_METADATA_H
