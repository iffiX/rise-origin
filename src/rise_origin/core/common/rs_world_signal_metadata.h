// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_SIGNAL_METADATA_H
#define RS_WORLD_SIGNAL_METADATA_H

#include <array>

#include "rise_origin/core/common/rs_world_object_group_metadata.h"
#include "rise_origin/core/rs_world_signal.h"
#include "rise_origin/utils/memory/rs_memory.h"

namespace rise {

/*****************************************************************
 * Metadata classes
 *****************************************************************/
/**
 * @brief Structure of a structure signal, holding the sub-signal metadata every structure signal
 * assembles.
 */
struct RS_WorldStructureSignalMetaDataBase : RS_WorldObjectGroupMetaDataBase,
                                             RS_WorldObjectGroupMetaDataBase::RootInfo {
    /// The root, named again so it does not read as the container's nested type.
    using RootInfo = RS_WorldObjectGroupMetaDataBase::RootInfo;

    /// Structure of an expansion sub-signal.
    struct Expansion : ObjectInfo {
        void fromData(const RS_WorldStructureSignalBase::Expansion& expansion) {
            object_num = expansion.object_num;
            required_memory_size =
                RS_WorldStructureSignalBase::Expansion::getRequiredMemorySize(object_num);
        }
    };

    /// Structure of a hinge sub-signal.
    struct Hinge : ObjectInfo {
        void fromData(const RS_WorldStructureSignalBase::Hinge& hinge) {
            object_num = hinge.object_num;
            required_memory_size =
                RS_WorldStructureSignalBase::Hinge::getRequiredMemorySize(object_num);
        }
    };

    /// Structure of a prismatic sub-signal.
    struct Prismatic : ObjectInfo {
        void fromData(const RS_WorldStructureSignalBase::Prismatic& prismatic) {
            object_num = prismatic.object_num;
            required_memory_size =
                RS_WorldStructureSignalBase::Prismatic::getRequiredMemorySize(object_num);
        }
    };
};

/**
 * @brief Structure of RS_WorldStructureVoxelSignal.
 */
struct RS_WorldStructureVoxelSignalMetaData : RS_WorldStructureSignalMetaDataBase {
    /// Structure global id.
    RIndex structure_gid = RS_NULL_INDEX;

    /// Structure of the expansion sub-signal.
    Expansion expansion_signals;

    /// Structure of the hinge sub-signal.
    Hinge hinge_signals;

    /// Structure of the prismatic sub-signal.
    Prismatic prismatic_signals;

    void fromData(const RS_WorldStructureVoxelSignal& signal) {
        is_valid = signal.is_valid;
        structure_gid = signal.structure_gid;
        expansion_signals.fromData(signal.expansion_signals);
        hinge_signals.fromData(signal.hinge_signals);
        prismatic_signals.fromData(signal.prismatic_signals);
        required_memory_size = is_valid ? RS_WorldStructureVoxelSignal::getRequiredMemorySize(
                                              expansion_signals.object_num,
                                              hinge_signals.object_num,
                                              prismatic_signals.object_num
                                          )
                                        : 0;
    }

    void toData(const RS_MemoryPtr& root, RS_WorldStructureVoxelSignal& signal) const {
        signal.structure_gid = structure_gid;
        if (!is_valid || root.empty()) return;
        signal.initFromMemory(
            root,
            expansion_signals.object_num,
            hinge_signals.object_num,
            prismatic_signals.object_num
        );
    }

    template <typename Serializer>
    void serialize(Serializer& s) {
        RootInfo::serialize(s);
        s("structure_gid", structure_gid);
        s("expansion_signals", expansion_signals);
        s("hinge_signals", hinge_signals);
        s("prismatic_signals", prismatic_signals);
    }
};

/**
 * @brief Structure of a camera signal, holding the sub-signal metadata every camera signal
 * assembles.
 */
struct RS_WorldCameraSignalMetaDataBase : RS_WorldObjectGroupMetaDataBase,
                                          RS_WorldObjectGroupMetaDataBase::RootInfo {
    /// The root, named again so it does not read as the container's nested type.
    using RootInfo = RS_WorldObjectGroupMetaDataBase::RootInfo;

    /// Structure of a position sub-signal.
    struct Position : ObjectInfo {
        void fromData(const RS_WorldCameraSignalBase::Position& position) {
            object_num = position.object_num;
            required_memory_size =
                RS_WorldCameraSignalBase::Position::getRequiredMemorySize(object_num);
        }
    };

    /// Structure of an orientation sub-signal.
    struct Orientation : ObjectInfo {
        void fromData(const RS_WorldCameraSignalBase::Orientation& orientation) {
            object_num = orientation.object_num;
            required_memory_size =
                RS_WorldCameraSignalBase::Orientation::getRequiredMemorySize(object_num);
        }
    };

    /// Structure of an optics sub-signal.
    struct Optics : ObjectInfo {
        void fromData(const RS_WorldCameraSignalBase::Optics& optics) {
            object_num = optics.object_num;
            required_memory_size =
                RS_WorldCameraSignalBase::Optics::getRequiredMemorySize(object_num, object_num);
        }
    };
};

/**
 * @brief Structure of RS_WorldCameraPerspectiveSignal.
 */
struct RS_WorldCameraPerspectiveSignalMetaData : RS_WorldCameraSignalMetaDataBase {
    /// Camera global id.
    RIndex camera_gid = RS_NULL_INDEX;

    /// Structure of the position sub-signal.
    Position position_signals;

    /// Structure of the orientation sub-signal.
    Orientation orientation_signals;

    /// Structure of the optics sub-signal.
    Optics optics_signals;

    void fromData(const RS_WorldCameraPerspectiveSignal& signal) {
        is_valid = signal.is_valid;
        camera_gid = signal.camera_gid;
        position_signals.fromData(signal.position_signals);
        orientation_signals.fromData(signal.orientation_signals);
        optics_signals.fromData(signal.optics_signals);
        required_memory_size = is_valid ? RS_WorldCameraPerspectiveSignal::getRequiredMemorySize(
                                              position_signals.object_num,
                                              orientation_signals.object_num,
                                              optics_signals.object_num
                                          )
                                        : 0;
    }

    void toData(const RS_MemoryPtr& root, RS_WorldCameraPerspectiveSignal& signal) const {
        signal.camera_gid = camera_gid;
        if (!is_valid || root.empty()) return;
        signal.initFromMemory(
            root,
            position_signals.object_num,
            orientation_signals.object_num,
            optics_signals.object_num
        );
    }

    template <typename Serializer>
    void serialize(Serializer& s) {
        RootInfo::serialize(s);
        s("camera_gid", camera_gid);
        s("position_signals", position_signals);
        s("orientation_signals", orientation_signals);
        s("optics_signals", optics_signals);
    }
};

/**
 * @brief Structure of RS_WorldCameraStereoSignal, which stores every sub-signal once per eye.
 */
struct RS_WorldCameraStereoSignalMetaData : RS_WorldCameraSignalMetaDataBase {
    /// Camera global id.
    RIndex camera_gid = RS_NULL_INDEX;

    /// Structure of the left eye position sub-signal.
    Position left_position_signals;

    /// Structure of the right eye position sub-signal.
    Position right_position_signals;

    /// Structure of the left eye orientation sub-signal.
    Orientation left_orientation_signals;

    /// Structure of the right eye orientation sub-signal.
    Orientation right_orientation_signals;

    /// Structure of the left eye optics sub-signal.
    Optics left_optics_signals;

    /// Structure of the right eye optics sub-signal.
    Optics right_optics_signals;

    void fromData(const RS_WorldCameraStereoSignal& signal) {
        is_valid = signal.is_valid;
        camera_gid = signal.camera_gid;
        left_position_signals.fromData(signal.left_position_signals);
        right_position_signals.fromData(signal.right_position_signals);
        left_orientation_signals.fromData(signal.left_orientation_signals);
        right_orientation_signals.fromData(signal.right_orientation_signals);
        left_optics_signals.fromData(signal.left_optics_signals);
        right_optics_signals.fromData(signal.right_optics_signals);
        required_memory_size = is_valid ? RS_WorldCameraStereoSignal::getRequiredMemorySize(
                                              left_position_signals.object_num,
                                              left_orientation_signals.object_num,
                                              left_optics_signals.object_num
                                          )
                                        : 0;
    }

    void toData(const RS_MemoryPtr& root, RS_WorldCameraStereoSignal& signal) const {
        signal.camera_gid = camera_gid;
        if (!is_valid || root.empty()) return;
        signal.initFromMemory(
            root,
            left_position_signals.object_num,
            left_orientation_signals.object_num,
            left_optics_signals.object_num
        );
    }

    template <typename Serializer>
    void serialize(Serializer& s) {
        RootInfo::serialize(s);
        s("camera_gid", camera_gid);
        s("left_position_signals", left_position_signals);
        s("right_position_signals", right_position_signals);
        s("left_orientation_signals", left_orientation_signals);
        s("right_orientation_signals", right_orientation_signals);
        s("left_optics_signals", left_optics_signals);
        s("right_optics_signals", right_optics_signals);
    }
};

/**
 * @brief Structure of a ray sensor signal, holding the sub-signal metadata every ray sensor signal
 * assembles.
 */
struct RS_WorldRaySensorSignalMetaDataBase : RS_WorldObjectGroupMetaDataBase,
                                             RS_WorldObjectGroupMetaDataBase::RootInfo {
    /// The root, named again so it does not read as the container's nested type.
    using RootInfo = RS_WorldObjectGroupMetaDataBase::RootInfo;

    /// Structure of a position sub-signal.
    struct Position : ObjectInfo {
        void fromData(const RS_WorldRaySensorSignalBase::Position& position) {
            object_num = position.object_num;
            required_memory_size =
                RS_WorldRaySensorSignalBase::Position::getRequiredMemorySize(object_num);
        }
    };

    /// Structure of an orientation sub-signal.
    struct Orientation : ObjectInfo {
        void fromData(const RS_WorldRaySensorSignalBase::Orientation& orientation) {
            object_num = orientation.object_num;
            required_memory_size =
                RS_WorldRaySensorSignalBase::Orientation::getRequiredMemorySize(object_num);
        }
    };
};

/**
 * @brief Structure of RS_WorldRaySensorSignal.
 */
struct RS_WorldRaySensorSignalMetaData : RS_WorldRaySensorSignalMetaDataBase {
    /// Sensor global id.
    RIndex sensor_gid = RS_NULL_INDEX;

    /// Structure of the position sub-signal.
    Position position_signals;

    /// Structure of the orientation sub-signal.
    Orientation orientation_signals;

    void fromData(const RS_WorldRaySensorSignal& signal) {
        is_valid = signal.is_valid;
        sensor_gid = signal.sensor_gid;
        position_signals.fromData(signal.position_signals);
        orientation_signals.fromData(signal.orientation_signals);
        required_memory_size = is_valid
                                   ? RS_WorldRaySensorSignal::getRequiredMemorySize(
                                         position_signals.object_num, orientation_signals.object_num
                                     )
                                   : 0;
    }

    void toData(const RS_MemoryPtr& root, RS_WorldRaySensorSignal& signal) const {
        signal.sensor_gid = sensor_gid;
        if (!is_valid || root.empty()) return;
        signal.initFromMemory(root, position_signals.object_num, orientation_signals.object_num);
    }

    template <typename Serializer>
    void serialize(Serializer& s) {
        RootInfo::serialize(s);
        s("sensor_gid", sensor_gid);
        s("position_signals", position_signals);
        s("orientation_signals", orientation_signals);
    }
};

/**
 * @brief Structure of a force signal, holding the sub-signal metadata every force signal assembles.
 */
struct RS_WorldForceSignalMetaDataBase : RS_WorldObjectGroupMetaDataBase,
                                         RS_WorldObjectGroupMetaDataBase::RootInfo {
    /// The root, named again so it does not read as the container's nested type.
    using RootInfo = RS_WorldObjectGroupMetaDataBase::RootInfo;

    /// Structure of a force sub-signal.
    struct Force : ObjectInfo {
        void fromData(const RS_WorldForceSignalBase::Force& force) {
            object_num = force.object_num;
            required_memory_size =
                RS_WorldForceSignalBase::Force::getRequiredMemorySize(object_num);
        }
    };
};

/**
 * @brief Structure of RS_WorldForceSignal.
 */
struct RS_WorldForceSignalMetaData : RS_WorldForceSignalMetaDataBase {
    /// Structure global id.
    RIndex structure_gid = RS_NULL_INDEX;

    /// Structure of the force sub-signal.
    Force force_signals;

    void fromData(const RS_WorldForceSignal& signal) {
        is_valid = signal.is_valid;
        structure_gid = signal.structure_gid;
        force_signals.fromData(signal.force_signals);
        required_memory_size =
            is_valid ? RS_WorldForceSignal::getRequiredMemorySize(force_signals.object_num) : 0;
    }

    void toData(const RS_MemoryPtr& root, RS_WorldForceSignal& signal) const {
        signal.structure_gid = structure_gid;
        if (!is_valid || root.empty()) return;
        signal.initFromMemory(root, force_signals.object_num);
    }

    template <typename Serializer>
    void serialize(Serializer& s) {
        RootInfo::serialize(s);
        s("structure_gid", structure_gid);
        s("force_signals", force_signals);
    }
};

/**
 * @brief Structure of a torque signal, holding the sub-signal metadata every torque signal
 * assembles.
 */
struct RS_WorldTorqueSignalMetaDataBase : RS_WorldObjectGroupMetaDataBase,
                                          RS_WorldObjectGroupMetaDataBase::RootInfo {
    /// The root, named again so it does not read as the container's nested type.
    using RootInfo = RS_WorldObjectGroupMetaDataBase::RootInfo;

    /// Structure of a torque sub-signal.
    struct Torque : ObjectInfo {
        void fromData(const RS_WorldTorqueSignalBase::Torque& torque) {
            object_num = torque.object_num;
            required_memory_size =
                RS_WorldTorqueSignalBase::Torque::getRequiredMemorySize(object_num);
        }
    };
};

/**
 * @brief Structure of RS_WorldTorqueSignal.
 */
struct RS_WorldTorqueSignalMetaData : RS_WorldTorqueSignalMetaDataBase {
    /// Structure global id.
    RIndex structure_gid = RS_NULL_INDEX;

    /// Structure of the torque sub-signal.
    Torque torque_signals;

    void fromData(const RS_WorldTorqueSignal& signal) {
        is_valid = signal.is_valid;
        structure_gid = signal.structure_gid;
        torque_signals.fromData(signal.torque_signals);
        required_memory_size =
            is_valid ? RS_WorldTorqueSignal::getRequiredMemorySize(torque_signals.object_num) : 0;
    }

    void toData(const RS_MemoryPtr& root, RS_WorldTorqueSignal& signal) const {
        signal.structure_gid = structure_gid;
        if (!is_valid || root.empty()) return;
        signal.initFromMemory(root, torque_signals.object_num);
    }

    template <typename Serializer>
    void serialize(Serializer& s) {
        RootInfo::serialize(s);
        s("structure_gid", structure_gid);
        s("torque_signals", torque_signals);
    }
};

/**
 * @brief Structure of a transform signal, holding the sub-signal metadata every transform signal
 * assembles.
 */
struct RS_WorldTransformSignalMetaDataBase : RS_WorldObjectGroupMetaDataBase,
                                             RS_WorldObjectGroupMetaDataBase::RootInfo {
    /// The root, named again so it does not read as the container's nested type.
    using RootInfo = RS_WorldObjectGroupMetaDataBase::RootInfo;

    /// Structure of a translation sub-signal.
    struct Translation : ObjectInfo {
        void fromData(const RS_WorldTransformSignalBase::Translation& translation) {
            object_num = translation.object_num;
            required_memory_size =
                RS_WorldTransformSignalBase::Translation::getRequiredMemorySize(object_num);
        }
    };

    /// Structure of a rotation sub-signal.
    struct Rotation : ObjectInfo {
        void fromData(const RS_WorldTransformSignalBase::Rotation& rotation) {
            object_num = rotation.object_num;
            required_memory_size =
                RS_WorldTransformSignalBase::Rotation::getRequiredMemorySize(object_num);
        }
    };
};

/**
 * @brief Structure of RS_WorldTransformSignal.
 */
struct RS_WorldTransformSignalMetaData : RS_WorldTransformSignalMetaDataBase {
    /// Structure global id.
    RIndex structure_gid = RS_NULL_INDEX;

    /// Structure of the translation sub-signal.
    Translation translation_signals;

    /// Structure of the rotation sub-signal.
    Rotation rotation_signals;

    void fromData(const RS_WorldTransformSignal& signal) {
        is_valid = signal.is_valid;
        structure_gid = signal.structure_gid;
        translation_signals.fromData(signal.translation_signals);
        rotation_signals.fromData(signal.rotation_signals);
        required_memory_size = is_valid
                                   ? RS_WorldTransformSignal::getRequiredMemorySize(
                                         translation_signals.object_num, rotation_signals.object_num
                                     )
                                   : 0;
    }

    void toData(const RS_MemoryPtr& root, RS_WorldTransformSignal& signal) const {
        signal.structure_gid = structure_gid;
        if (!is_valid || root.empty()) return;
        signal.initFromMemory(root, translation_signals.object_num, rotation_signals.object_num);
    }

    template <typename Serializer>
    void serialize(Serializer& s) {
        RootInfo::serialize(s);
        s("structure_gid", structure_gid);
        s("translation_signals", translation_signals);
        s("rotation_signals", rotation_signals);
    }
};

/*****************************************************************
 * RS_WorldMetaDataOf specializations
 *****************************************************************/
template <>
struct RS_WorldMetaDataOf<RS_WorldStructureVoxelSignal> {
    using Type = RS_WorldStructureVoxelSignalMetaData;
};

template <>
struct RS_WorldMetaDataOf<RS_WorldCameraPerspectiveSignal> {
    using Type = RS_WorldCameraPerspectiveSignalMetaData;
};

template <>
struct RS_WorldMetaDataOf<RS_WorldCameraStereoSignal> {
    using Type = RS_WorldCameraStereoSignalMetaData;
};

template <>
struct RS_WorldMetaDataOf<RS_WorldRaySensorSignal> {
    using Type = RS_WorldRaySensorSignalMetaData;
};

template <>
struct RS_WorldMetaDataOf<RS_WorldForceSignal> {
    using Type = RS_WorldForceSignalMetaData;
};

template <>
struct RS_WorldMetaDataOf<RS_WorldTorqueSignal> {
    using Type = RS_WorldTorqueSignalMetaData;
};

template <>
struct RS_WorldMetaDataOf<RS_WorldTransformSignal> {
    using Type = RS_WorldTransformSignalMetaData;
};

/*****************************************************************
 * Root and object access
 *****************************************************************/
/**
 * @brief Returns the root of a signal, its metadata and its memory, which is empty since a signal
 * keeps no head of its own.
 */
template <typename MetaData>
inline RS_WorldObjectGroupMetaDataBase::RootMemory
getRoot(MetaData& metadata, const RS_WorldRootSignal& signal) {
    return {&metadata, signal.root.slice(0, RS_WorldRootSignal::getRequiredMemorySize())};
}

/**
 * @brief Returns the objects of a structure voxel signal, in the order they were laid out.
 */
inline auto getObjects(
    RS_WorldStructureVoxelSignalMetaData& metadata,
    const RS_WorldStructureVoxelSignal& signal
) {
    return std::array<RS_WorldObjectGroupMetaDataBase::ObjectMemory, 3>{
        {{&metadata.expansion_signals, signal.expansion_signals.root},
         {&metadata.hinge_signals, signal.hinge_signals.root},
         {&metadata.prismatic_signals, signal.prismatic_signals.root}}
    };
}

/**
 * @brief Returns the objects of a perspective camera signal, in the order they were laid out.
 */
inline auto getObjects(
    RS_WorldCameraPerspectiveSignalMetaData& metadata,
    const RS_WorldCameraPerspectiveSignal& signal
) {
    return std::array<RS_WorldObjectGroupMetaDataBase::ObjectMemory, 3>{
        {{&metadata.position_signals, signal.position_signals.root},
         {&metadata.orientation_signals, signal.orientation_signals.root},
         {&metadata.optics_signals, signal.optics_signals.root}}
    };
}

/**
 * @brief Returns the objects of a stereo camera signal, in the order they were laid out.
 */
inline auto
getObjects(RS_WorldCameraStereoSignalMetaData& metadata, const RS_WorldCameraStereoSignal& signal) {
    return std::array<RS_WorldObjectGroupMetaDataBase::ObjectMemory, 6>{
        {{&metadata.left_position_signals, signal.left_position_signals.root},
         {&metadata.right_position_signals, signal.right_position_signals.root},
         {&metadata.left_orientation_signals, signal.left_orientation_signals.root},
         {&metadata.right_orientation_signals, signal.right_orientation_signals.root},
         {&metadata.left_optics_signals, signal.left_optics_signals.root},
         {&metadata.right_optics_signals, signal.right_optics_signals.root}}
    };
}

/**
 * @brief Returns the objects of a ray sensor signal, in the order they were laid out.
 */
inline auto
getObjects(RS_WorldRaySensorSignalMetaData& metadata, const RS_WorldRaySensorSignal& signal) {
    return std::array<RS_WorldObjectGroupMetaDataBase::ObjectMemory, 2>{
        {{&metadata.position_signals, signal.position_signals.root},
         {&metadata.orientation_signals, signal.orientation_signals.root}}
    };
}

/**
 * @brief Returns the objects of a force signal, in the order they were laid out.
 */
inline auto getObjects(RS_WorldForceSignalMetaData& metadata, const RS_WorldForceSignal& signal) {
    return std::array<RS_WorldObjectGroupMetaDataBase::ObjectMemory, 1>{
        {{&metadata.force_signals, signal.force_signals.root}}
    };
}

/**
 * @brief Returns the objects of a torque signal, in the order they were laid out.
 */
inline auto getObjects(RS_WorldTorqueSignalMetaData& metadata, const RS_WorldTorqueSignal& signal) {
    return std::array<RS_WorldObjectGroupMetaDataBase::ObjectMemory, 1>{
        {{&metadata.torque_signals, signal.torque_signals.root}}
    };
}

/**
 * @brief Returns the objects of a transform signal, in the order they were laid out.
 */
inline auto
getObjects(RS_WorldTransformSignalMetaData& metadata, const RS_WorldTransformSignal& signal) {
    return std::array<RS_WorldObjectGroupMetaDataBase::ObjectMemory, 2>{
        {{&metadata.translation_signals, signal.translation_signals.root},
         {&metadata.rotation_signals, signal.rotation_signals.root}}
    };
}

}  // namespace rise

#endif  // RS_WORLD_SIGNAL_METADATA_H
