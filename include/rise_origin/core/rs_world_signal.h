// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_SIGNAL_H
#define RS_WORLD_SIGNAL_H

#include "rise_origin/utils/math/rs_quat.h"
#include "rise_origin/utils/math/rs_vec.h"
#include "rise_origin/utils/memory/rs_device.h"
#include "rise_origin/utils/memory/rs_memory.h"
#include "rise_origin/utils/rs_conf.h"
#include "rise_origin/utils/rs_def.h"

/**
 * @note Naming rule for object level member instances under each root:
 * A member is plural when each row is an independently addressable signal slot
 * selected by its own sid, so every signal member carries the plural
 * <aspect>_signals suffix such as position_signals and force_signals. A member is
 * singular when it is one dense buffer or one value. Subsignal types and inner
 * column pointers are always singular.
 */

namespace rise {

namespace world_signal_helper {

template <typename SizeType>
HOST_DEVICE_INLINE_QUALIFIER RBigSize align(SizeType needed_size) {
    return RS_ALIGN(needed_size, RS_WORLD_SIGNAL_ALIGN_SIZE);
}

template <typename T1, typename T2, typename SizeType>
HOST_DEVICE_INLINE_QUALIFIER void setPtr(T1*& current, T2* previous_start, SizeType previous_size) {
    current = reinterpret_cast<T1*>(
        reinterpret_cast<RByte*>(previous_start) +
        RS_ALIGN(previous_size, RS_WORLD_SIGNAL_ALIGN_SIZE)
    );
}

}  // namespace world_signal_helper

class RS_WorldObjectSignal {
   public:
    RS_MemoryPtr root = {};

    RBigSize object_num = 0;

    RS_WorldObjectSignal() = default;

    [[nodiscard]] HOST_DEVICE_INLINE_QUALIFIER static RBigSize getRequiredMemorySize(
        RBigSize object_num
    ) {
        return 0;
    }

    HOST_DEVICE_INLINE_QUALIFIER void
    initFromMemory(const RS_MemoryPtr& memory, RBigSize object_num) {
        this->object_num = object_num;
        this->root = memory;
    }
};

/**
 * @brief Root of a signal, a view over the memory its columns are written to.
 * @details A signal never owns memory, the engine does, and root is the memory this signal's own
 * head sits in while each sub-signal's root is the memory that sub-signal sits in. initFromMemory
 * lays a whole signal over one section, so it marks the signal both valid and contiguous. A signal
 * assembled from separate sections instead is valid but not contiguous, and a reader must then copy
 * it sub-signal by sub-signal.
 */
class RS_WorldRootSignal {
   public:
    RS_MemoryPtr root = {};

    /// Whether this signal holds a value for this step.
    bool is_valid = false;

    /// Whether this signal and every sub-signal were laid over one section of memory.
    bool is_contiguous = false;

    RS_WorldRootSignal() = default;

    [[nodiscard]] static HOST_DEVICE_INLINE_QUALIFIER RBigSize getRequiredMemorySize() { return 0; }

    HOST_DEVICE_INLINE_QUALIFIER RS_MemoryPtr initFromMemory(const RS_MemoryPtr& memory) {
        root = memory;
        is_valid = true;
        is_contiguous = true;
        return memory;
    }
};

class RS_WorldStructureSignalBase : public RS_WorldRootSignal {
   public:
    /**
     * Expansion signals applied to voxels of a structure.
     * One scalar per signal index; voxels select an entry through their
     * own per-voxel expansion_signal_sid.
     */
    struct Expansion : public RS_WorldObjectSignal {
        /// Scalar expansion signal per signal entry.
        RFloat* expansion = nullptr;

        Expansion() = default;

        [[nodiscard]] HOST_DEVICE_INLINE_QUALIFIER static RBigSize getRequiredMemorySize(
            RBigSize object_num
        ) {
            using namespace world_signal_helper;
            return align(object_num * sizeof(RFloat));  // expansion
        }

        HOST_DEVICE_INLINE_QUALIFIER RS_MemoryPtr
        initFromMemory(RS_MemoryPtr memory, RBigSize object_num) {
            using namespace world_signal_helper;

            RS_WorldObjectSignal::initFromMemory(
                memory.slice(0, getRequiredMemorySize(object_num)), object_num
            );

            setPtr(expansion, memory.ptr(), 0);

            return memory + getRequiredMemorySize(object_num);
        }
    };

    /**
     * Hinge signals applied to hinge motor joints of a structure.
     * One scalar per signal index; hinge joints select an entry through
     * their own per-joint hinge_signal_sid.
     */
    struct Hinge : public RS_WorldObjectSignal {
        /// Scalar hinge signal per signal entry.
        RFloat* hinge = nullptr;

        Hinge() = default;

        [[nodiscard]] HOST_DEVICE_INLINE_QUALIFIER static RBigSize getRequiredMemorySize(
            RBigSize object_num
        ) {
            using namespace world_signal_helper;
            return align(object_num * sizeof(RFloat));  // hinge
        }

        HOST_DEVICE_INLINE_QUALIFIER RS_MemoryPtr
        initFromMemory(RS_MemoryPtr memory, RBigSize object_num) {
            using namespace world_signal_helper;

            RS_WorldObjectSignal::initFromMemory(
                memory.slice(0, getRequiredMemorySize(object_num)), object_num
            );

            setPtr(hinge, memory.ptr(), 0);

            return memory + getRequiredMemorySize(object_num);
        }
    };

    /**
     * Prismatic signals applied to prismatic motor joints of a structure.
     * One scalar per signal index; prismatic joints select an entry
     * through their own per-joint prismatic_signal_sid.
     */
    struct Prismatic : public RS_WorldObjectSignal {
        /// Scalar prismatic signal per signal entry.
        RFloat* prismatic = nullptr;

        Prismatic() = default;

        [[nodiscard]] HOST_DEVICE_INLINE_QUALIFIER static RBigSize getRequiredMemorySize(
            RBigSize object_num
        ) {
            using namespace world_signal_helper;
            return align(object_num * sizeof(RFloat));  // prismatic
        }

        HOST_DEVICE_INLINE_QUALIFIER RS_MemoryPtr
        initFromMemory(RS_MemoryPtr memory, RBigSize object_num) {
            using namespace world_signal_helper;

            RS_WorldObjectSignal::initFromMemory(
                memory.slice(0, getRequiredMemorySize(object_num)), object_num
            );

            setPtr(prismatic, memory.ptr(), 0);

            return memory + getRequiredMemorySize(object_num);
        }
    };
};

class RS_WorldStructureVoxelSignal : public RS_WorldStructureSignalBase {
   public:
    /// Structure global id.
    RIndex structure_gid = RS_NULL_INDEX;

    /// Expansion signals, one entry per signal index.
    Expansion expansion_signals;

    /// Hinge signals, one entry per signal index.
    Hinge hinge_signals;

    /// Prismatic signals, one entry per signal index.
    Prismatic prismatic_signals;

    RS_WorldStructureVoxelSignal() = default;

    [[nodiscard]] HOST_DEVICE_INLINE_QUALIFIER static RBigSize
    getRequiredMemorySize(RBigSize expansion_num, RBigSize hinge_num, RBigSize prismatic_num) {
        RBigSize base_size = RS_WorldRootSignal::getRequiredMemorySize();
        RBigSize expansion_size = Expansion::getRequiredMemorySize(expansion_num);
        RBigSize hinge_size = Hinge::getRequiredMemorySize(hinge_num);
        RBigSize prismatic_size = Prismatic::getRequiredMemorySize(prismatic_num);

        RBigSize total_size = base_size + expansion_size + hinge_size + prismatic_size;
#ifdef RS_DEBUG_ENABLE_WORLD_SIGNAL
        printf(
            "Required memory sizes for voxel structure signal:\n  Base: %u\n  Expansion: %u\n "
            " Hinge: %u\n  Prismatic: %u\nTotal required size: %u\n",
            static_cast<unsigned int>(base_size),
            static_cast<unsigned int>(expansion_size),
            static_cast<unsigned int>(hinge_size),
            static_cast<unsigned int>(prismatic_size),
            static_cast<unsigned int>(total_size)
        );
#endif

        return total_size;
    }

    HOST_DEVICE_INLINE_QUALIFIER RS_MemoryPtr initFromMemory(
        RS_MemoryPtr memory,
        RBigSize expansion_num,
        RBigSize hinge_num,
        RBigSize prismatic_num
    ) {
#ifdef RS_DEBUG_ENABLE_WORLD_SIGNAL
        RS_MemoryPtr start_memory = memory;
        RS_MemoryPtr base_start = memory;
        memory = RS_WorldRootSignal::initFromMemory(memory);
        RBigSize base_size = memory.as<char>() - base_start.as<char>();

        RS_MemoryPtr expansion_start = memory;
        memory = expansion_signals.initFromMemory(memory, expansion_num);
        RBigSize expansion_size = memory.as<char>() - expansion_start.as<char>();

        RS_MemoryPtr hinge_start = memory;
        memory = hinge_signals.initFromMemory(memory, hinge_num);
        RBigSize hinge_size = memory.as<char>() - hinge_start.as<char>();

        RS_MemoryPtr prismatic_start = memory;
        memory = prismatic_signals.initFromMemory(memory, prismatic_num);
        RBigSize prismatic_size = memory.as<char>() - prismatic_start.as<char>();

        RBigSize total_size = memory.as<char>() - start_memory.as<char>();

        printf(
            "Occupied memory sizes for voxel structure signal:\n  Base: %u\n  Expansion: %u\n "
            " Hinge: %u\n  Prismatic: %u\nTotal occupied size: %u\n",
            static_cast<unsigned int>(base_size),
            static_cast<unsigned int>(expansion_size),
            static_cast<unsigned int>(hinge_size),
            static_cast<unsigned int>(prismatic_size),
            static_cast<unsigned int>(total_size)
        );
#else
        memory = RS_WorldRootSignal::initFromMemory(memory);
        memory = expansion_signals.initFromMemory(memory, expansion_num);
        memory = hinge_signals.initFromMemory(memory, hinge_num);
        memory = prismatic_signals.initFromMemory(memory, prismatic_num);
#endif

        return memory;
    }
};

class RS_WorldCameraSignalBase : public RS_WorldRootSignal {
   public:
    /**
     * Camera position signals (3D vector position).
     */
    struct Position : public RS_WorldObjectSignal {
        /// Camera position per signal entry.
        RVec3rf* position = nullptr;

        Position() = default;

        [[nodiscard]] HOST_DEVICE_INLINE_QUALIFIER static RBigSize getRequiredMemorySize(
            RBigSize object_num = 1
        ) {
            using namespace world_signal_helper;
            return align(object_num * sizeof(RVec3rf));  // position
        }

        HOST_DEVICE_INLINE_QUALIFIER RS_MemoryPtr
        initFromMemory(RS_MemoryPtr memory, RBigSize object_num = 1) {
            using namespace world_signal_helper;

            RS_WorldObjectSignal::initFromMemory(
                memory.slice(0, getRequiredMemorySize(object_num)), object_num
            );

            setPtr(position, memory.ptr(), 0);

            return memory + getRequiredMemorySize(object_num);
        }
    };

    /**
     * Camera orientation signals (4D quaternion).
     */
    struct Orientation : public RS_WorldObjectSignal {
        /// Camera orientation per signal entry.
        RQuat3rf* orientation = nullptr;

        Orientation() = default;

        [[nodiscard]] HOST_DEVICE_INLINE_QUALIFIER static RBigSize getRequiredMemorySize(
            RBigSize object_num = 1
        ) {
            using namespace world_signal_helper;
            return align(object_num * sizeof(RQuat3rf));  // orientation
        }

        HOST_DEVICE_INLINE_QUALIFIER RS_MemoryPtr
        initFromMemory(RS_MemoryPtr memory, RBigSize object_num = 1) {
            using namespace world_signal_helper;

            RS_WorldObjectSignal::initFromMemory(
                memory.slice(0, getRequiredMemorySize(object_num)), object_num
            );

            setPtr(orientation, memory.ptr(), 0);

            return memory + getRequiredMemorySize(object_num);
        }
    };

    /**
     * Camera optics signals: scalar focus distance and field of view.
     */
    struct Optics : public RS_WorldObjectSignal {
        /// Scalar focus distance per signal entry.
        RFloat* focus_distance = nullptr;

        /// Scalar field of view per signal entry.
        RFloat* field_of_view = nullptr;

        Optics() = default;

        [[nodiscard]] HOST_DEVICE_INLINE_QUALIFIER static RBigSize
        getRequiredMemorySize(RBigSize focus_distance_num = 1, RBigSize field_of_view_num = 1) {
            using namespace world_signal_helper;
            return align(focus_distance_num * sizeof(RFloat)) +  // focus_distance
                   align(field_of_view_num * sizeof(RFloat));    // field_of_view
        }

        HOST_DEVICE_INLINE_QUALIFIER RS_MemoryPtr initFromMemory(
            RS_MemoryPtr memory,
            RBigSize focus_distance_num = 1,
            RBigSize field_of_view_num = 1
        ) {
            using namespace world_signal_helper;

            RS_WorldObjectSignal::initFromMemory(
                memory.slice(0, getRequiredMemorySize(focus_distance_num, field_of_view_num)),
                field_of_view_num
            );

            setPtr(focus_distance, memory.ptr(), 0);
            setPtr(field_of_view, focus_distance, focus_distance_num * sizeof(RFloat));

            return memory + getRequiredMemorySize(focus_distance_num, field_of_view_num);
        }
    };
};

class RS_WorldCameraPerspectiveSignal : public RS_WorldCameraSignalBase {
   public:
    /// Camera global id.
    RIndex camera_gid = RS_NULL_INDEX;

    /// Camera position signals.
    Position position_signals;

    /// Camera orientation signals.
    Orientation orientation_signals;

    /// Camera optics signals (focus distance and field of view).
    Optics optics_signals;

    RS_WorldCameraPerspectiveSignal() = default;

    [[nodiscard]] HOST_DEVICE_INLINE_QUALIFIER static RBigSize getRequiredMemorySize(
        RBigSize position_num = 1,
        RBigSize orientation_num = 1,
        RBigSize optics_num = 1
    ) {
        RBigSize base_size = RS_WorldRootSignal::getRequiredMemorySize();
        RBigSize position_size = Position::getRequiredMemorySize(position_num);
        RBigSize orientation_size = Orientation::getRequiredMemorySize(orientation_num);
        RBigSize optics_size = Optics::getRequiredMemorySize(optics_num, optics_num);

        RBigSize total_size = base_size + position_size + orientation_size + optics_size;
#ifdef RS_DEBUG_ENABLE_WORLD_SIGNAL
        printf(
            "Required memory sizes for perspective camera signal:\n  Base: %u\n  Position: %u\n  "
            "Orientation: %u\n  Optics: %u\nTotal required size: %u\n",
            static_cast<unsigned int>(base_size),
            static_cast<unsigned int>(position_size),
            static_cast<unsigned int>(orientation_size),
            static_cast<unsigned int>(optics_size),
            static_cast<unsigned int>(total_size)
        );
#endif

        return total_size;
    }

    HOST_DEVICE_INLINE_QUALIFIER RS_MemoryPtr initFromMemory(
        RS_MemoryPtr memory,
        RBigSize position_num = 1,
        RBigSize orientation_num = 1,
        RBigSize optics_num = 1
    ) {
#ifdef RS_DEBUG_ENABLE_WORLD_SIGNAL
        RS_MemoryPtr start_memory = memory;
        RS_MemoryPtr base_start = memory;
        memory = RS_WorldRootSignal::initFromMemory(memory);
        RBigSize base_size = memory.as<char>() - base_start.as<char>();

        RS_MemoryPtr position_start = memory;
        memory = position_signals.initFromMemory(memory, position_num);
        RBigSize position_size = memory.as<char>() - position_start.as<char>();

        RS_MemoryPtr orientation_start = memory;
        memory = orientation_signals.initFromMemory(memory, orientation_num);
        RBigSize orientation_size = memory.as<char>() - orientation_start.as<char>();

        RS_MemoryPtr optics_start = memory;
        memory = optics_signals.initFromMemory(memory, optics_num, optics_num);
        RBigSize optics_size = memory.as<char>() - optics_start.as<char>();

        RBigSize total_size = memory.as<char>() - start_memory.as<char>();

        printf(
            "Occupied memory sizes for perspective camera signal:\n  Base: %u\n  Position: %u\n  "
            "Orientation: %u\n  Optics: %u\nTotal occupied size: %u\n",
            static_cast<unsigned int>(base_size),
            static_cast<unsigned int>(position_size),
            static_cast<unsigned int>(orientation_size),
            static_cast<unsigned int>(optics_size),
            static_cast<unsigned int>(total_size)
        );
#else
        memory = RS_WorldRootSignal::initFromMemory(memory);
        memory = position_signals.initFromMemory(memory, position_num);
        memory = orientation_signals.initFromMemory(memory, orientation_num);
        memory = optics_signals.initFromMemory(memory, optics_num, optics_num);
#endif

        return memory;
    }
};

class RS_WorldCameraStereoSignal : public RS_WorldCameraSignalBase {
   public:
    /// Camera global id.
    RIndex camera_gid = RS_NULL_INDEX;

    /// Left eye position signals.
    Position left_position_signals;

    /// Right eye position signals.
    Position right_position_signals;

    /// Left eye orientation signals.
    Orientation left_orientation_signals;

    /// Right eye orientation signals.
    Orientation right_orientation_signals;

    /// Left eye frustum signals; the four field of view entries are ordered left, right, up, down.
    Optics left_optics_signals;

    /// Right eye frustum signals; the four field of view entries are ordered left, right, up, down.
    Optics right_optics_signals;

    RS_WorldCameraStereoSignal() = default;

    [[nodiscard]] HOST_DEVICE_INLINE_QUALIFIER static RBigSize getRequiredMemorySize(
        RBigSize position_num = 1,
        RBigSize orientation_num = 1,
        RBigSize field_of_view_num = 4
    ) {
        RBigSize base_size = RS_WorldRootSignal::getRequiredMemorySize();
        RBigSize position_size = Position::getRequiredMemorySize(position_num);
        RBigSize orientation_size = Orientation::getRequiredMemorySize(orientation_num);
        // A stereo eye stores no focus distance, only the four frustum angles.
        RBigSize optics_size = Optics::getRequiredMemorySize(0, field_of_view_num);
        // Two eyes: every arm is stored once per eye.
        return base_size + 2 * (position_size + orientation_size + optics_size);
    }

    HOST_DEVICE_INLINE_QUALIFIER RS_MemoryPtr initFromMemory(
        RS_MemoryPtr memory,
        RBigSize position_num = 1,
        RBigSize orientation_num = 1,
        RBigSize field_of_view_num = 4
    ) {
        memory = RS_WorldRootSignal::initFromMemory(memory);
        memory = left_position_signals.initFromMemory(memory, position_num);
        memory = right_position_signals.initFromMemory(memory, position_num);
        memory = left_orientation_signals.initFromMemory(memory, orientation_num);
        memory = right_orientation_signals.initFromMemory(memory, orientation_num);
        memory = left_optics_signals.initFromMemory(memory, 0, field_of_view_num);
        memory = right_optics_signals.initFromMemory(memory, 0, field_of_view_num);

        return memory;
    }
};

class RS_WorldRaySensorSignalBase : public RS_WorldRootSignal {
   public:
    /**
     * Ray sensor position signals (3D vector position).
     */
    struct Position : public RS_WorldObjectSignal {
        /// Sensor position per signal entry.
        RVec3rf* position = nullptr;

        Position() = default;

        [[nodiscard]] HOST_DEVICE_INLINE_QUALIFIER static RBigSize getRequiredMemorySize(
            RBigSize object_num = 1
        ) {
            using namespace world_signal_helper;
            return align(object_num * sizeof(RVec3rf));  // position
        }

        HOST_DEVICE_INLINE_QUALIFIER RS_MemoryPtr
        initFromMemory(RS_MemoryPtr memory, RBigSize object_num = 1) {
            using namespace world_signal_helper;
            RS_WorldObjectSignal::initFromMemory(
                memory.slice(0, getRequiredMemorySize(object_num)), object_num
            );
            setPtr(position, memory.ptr(), 0);
            return memory + getRequiredMemorySize(object_num);
        }
    };

    /**
     * Ray sensor orientation signals (4D quaternion).
     */
    struct Orientation : public RS_WorldObjectSignal {
        /// Sensor orientation per signal entry.
        RQuat3rf* orientation = nullptr;

        Orientation() = default;

        [[nodiscard]] HOST_DEVICE_INLINE_QUALIFIER static RBigSize getRequiredMemorySize(
            RBigSize object_num = 1
        ) {
            using namespace world_signal_helper;
            return align(object_num * sizeof(RQuat3rf));  // orientation
        }

        HOST_DEVICE_INLINE_QUALIFIER RS_MemoryPtr
        initFromMemory(RS_MemoryPtr memory, RBigSize object_num = 1) {
            using namespace world_signal_helper;
            RS_WorldObjectSignal::initFromMemory(
                memory.slice(0, getRequiredMemorySize(object_num)), object_num
            );
            setPtr(orientation, memory.ptr(), 0);
            return memory + getRequiredMemorySize(object_num);
        }
    };
};

class RS_WorldRaySensorSignal : public RS_WorldRaySensorSignalBase {
   public:
    /// Ray sensor global id.
    RIndex sensor_gid = RS_NULL_INDEX;

    /// Sensor position signals.
    Position position_signals;

    /// Sensor orientation signals.
    Orientation orientation_signals;

    RS_WorldRaySensorSignal() = default;

    [[nodiscard]] HOST_DEVICE_INLINE_QUALIFIER static RBigSize
    getRequiredMemorySize(RBigSize position_num = 1, RBigSize orientation_num = 1) {
        return RS_WorldRootSignal::getRequiredMemorySize() +
               Position::getRequiredMemorySize(position_num) +
               Orientation::getRequiredMemorySize(orientation_num);
    }

    HOST_DEVICE_INLINE_QUALIFIER RS_MemoryPtr
    initFromMemory(RS_MemoryPtr memory, RBigSize position_num = 1, RBigSize orientation_num = 1) {
        memory = RS_WorldRootSignal::initFromMemory(memory);
        memory = position_signals.initFromMemory(memory, position_num);
        memory = orientation_signals.initFromMemory(memory, orientation_num);
        return memory;
    }
};

class RS_WorldForceSignalBase : public RS_WorldRootSignal {
   public:
    /**
     * Force signals applied to a target (rigid body or soft voxel range).
     * One 3D force vector per signal entry; force memories select an entry
     * through their own per-object force_signal handle (currently always 0,
     * i.e. one entry per controller).
     */
    struct Force : public RS_WorldObjectSignal {
        /// 3D force vector per signal entry.
        RVec3rf* force = nullptr;

        Force() = default;

        [[nodiscard]] HOST_DEVICE_INLINE_QUALIFIER static RBigSize getRequiredMemorySize(
            RBigSize object_num
        ) {
            using namespace world_signal_helper;
            return align(object_num * sizeof(RVec3rf));  // force
        }

        HOST_DEVICE_INLINE_QUALIFIER RS_MemoryPtr
        initFromMemory(RS_MemoryPtr memory, RBigSize object_num) {
            using namespace world_signal_helper;

            RS_WorldObjectSignal::initFromMemory(
                memory.slice(0, getRequiredMemorySize(object_num)), object_num
            );

            setPtr(force, memory.ptr(), 0);

            return memory + getRequiredMemorySize(object_num);
        }
    };
};

class RS_WorldForceSignal : public RS_WorldForceSignalBase {
   public:
    /// Structure global id.
    RIndex structure_gid = RS_NULL_INDEX;

    /// Force signals, one 3D vector per signal index.
    Force force_signals;

    RS_WorldForceSignal() = default;

    [[nodiscard]] HOST_DEVICE_INLINE_QUALIFIER static RBigSize getRequiredMemorySize(
        RBigSize force_num = 1
    ) {
        RBigSize base_size = RS_WorldRootSignal::getRequiredMemorySize();
        RBigSize force_size = Force::getRequiredMemorySize(force_num);
        RBigSize total_size = base_size + force_size;
#ifdef RS_DEBUG_ENABLE_WORLD_SIGNAL
        printf(
            "Required memory sizes for force signal:\n  Base: %u\n  Force: %u\nTotal required "
            "size: %u\n",
            static_cast<unsigned int>(base_size),
            static_cast<unsigned int>(force_size),
            static_cast<unsigned int>(total_size)
        );
#endif

        return total_size;
    }

    HOST_DEVICE_INLINE_QUALIFIER RS_MemoryPtr
    initFromMemory(RS_MemoryPtr memory, RBigSize force_num = 1) {
#ifdef RS_DEBUG_ENABLE_WORLD_SIGNAL
        RS_MemoryPtr start_memory = memory;
        RS_MemoryPtr base_start = memory;
        memory = RS_WorldRootSignal::initFromMemory(memory);
        RBigSize base_size = memory.as<char>() - base_start.as<char>();

        RS_MemoryPtr force_start = memory;
        memory = force_signals.initFromMemory(memory, force_num);
        RBigSize force_size = memory.as<char>() - force_start.as<char>();

        RBigSize total_size = memory.as<char>() - start_memory.as<char>();

        printf(
            "Occupied memory sizes for force signal:\n  Base: %u\n  Force: %u\nTotal occupied "
            "size: %u\n",
            static_cast<unsigned int>(base_size),
            static_cast<unsigned int>(force_size),
            static_cast<unsigned int>(total_size)
        );
#else
        memory = RS_WorldRootSignal::initFromMemory(memory);
        memory = force_signals.initFromMemory(memory, force_num);
#endif

        return memory;
    }
};

class RS_WorldTorqueSignalBase : public RS_WorldRootSignal {
   public:
    /**
     * Torque signals applied to a rigid body target.
     * One 3D torque vector per signal entry; torque memories select an entry
     * through their own per-object torque_signal handle (currently always 0,
     * i.e. one entry per controller).
     */
    struct Torque : public RS_WorldObjectSignal {
        /// 3D torque vector per signal entry.
        RVec3rf* torque = nullptr;

        Torque() = default;

        [[nodiscard]] HOST_DEVICE_INLINE_QUALIFIER static RBigSize getRequiredMemorySize(
            RBigSize object_num
        ) {
            using namespace world_signal_helper;
            return align(object_num * sizeof(RVec3rf));  // torque
        }

        HOST_DEVICE_INLINE_QUALIFIER RS_MemoryPtr
        initFromMemory(RS_MemoryPtr memory, RBigSize object_num) {
            using namespace world_signal_helper;

            RS_WorldObjectSignal::initFromMemory(
                memory.slice(0, getRequiredMemorySize(object_num)), object_num
            );

            setPtr(torque, memory.ptr(), 0);

            return memory + getRequiredMemorySize(object_num);
        }
    };
};

class RS_WorldTorqueSignal : public RS_WorldTorqueSignalBase {
   public:
    /// Structure global id.
    RIndex structure_gid = RS_NULL_INDEX;

    /// Torque signals, one 3D vector per signal index.
    Torque torque_signals;

    RS_WorldTorqueSignal() = default;

    [[nodiscard]] HOST_DEVICE_INLINE_QUALIFIER static RBigSize getRequiredMemorySize(
        RBigSize torque_num = 1
    ) {
        RBigSize base_size = RS_WorldRootSignal::getRequiredMemorySize();
        RBigSize torque_size = Torque::getRequiredMemorySize(torque_num);
        RBigSize total_size = base_size + torque_size;
#ifdef RS_DEBUG_ENABLE_WORLD_SIGNAL
        printf(
            "Required memory sizes for torque signal:\n  Base: %u\n  Torque: %u\nTotal required "
            "size: %u\n",
            static_cast<unsigned int>(base_size),
            static_cast<unsigned int>(torque_size),
            static_cast<unsigned int>(total_size)
        );
#endif

        return total_size;
    }

    HOST_DEVICE_INLINE_QUALIFIER RS_MemoryPtr
    initFromMemory(RS_MemoryPtr memory, RBigSize torque_num = 1) {
#ifdef RS_DEBUG_ENABLE_WORLD_SIGNAL
        RS_MemoryPtr start_memory = memory;
        RS_MemoryPtr base_start = memory;
        memory = RS_WorldRootSignal::initFromMemory(memory);
        RBigSize base_size = memory.as<char>() - base_start.as<char>();

        RS_MemoryPtr torque_start = memory;
        memory = torque_signals.initFromMemory(memory, torque_num);
        RBigSize torque_size = memory.as<char>() - torque_start.as<char>();

        RBigSize total_size = memory.as<char>() - start_memory.as<char>();

        printf(
            "Occupied memory sizes for torque signal:\n  Base: %u\n  Torque: %u\nTotal occupied "
            "size: %u\n",
            static_cast<unsigned int>(base_size),
            static_cast<unsigned int>(torque_size),
            static_cast<unsigned int>(total_size)
        );
#else
        memory = RS_WorldRootSignal::initFromMemory(memory);
        memory = torque_signals.initFromMemory(memory, torque_num);
#endif

        return memory;
    }
};

class RS_WorldTransformSignalBase : public RS_WorldRootSignal {
   public:
    /**
     * Translation signals applied to the whole structure.
     * One 3D translation vector per signal entry; transform memories select an
     * entry through their own per-object transform_signal handle (currently
     * always 0, i.e. one entry per controller).
     */
    struct Translation : public RS_WorldObjectSignal {
        /// 3D translation vector per signal entry.
        RVec3rf* translation = nullptr;

        Translation() = default;

        [[nodiscard]] HOST_DEVICE_INLINE_QUALIFIER static RBigSize getRequiredMemorySize(
            RBigSize object_num = 1
        ) {
            using namespace world_signal_helper;
            return align(object_num * sizeof(RVec3rf));  // translation
        }

        HOST_DEVICE_INLINE_QUALIFIER RS_MemoryPtr
        initFromMemory(RS_MemoryPtr memory, RBigSize object_num = 1) {
            using namespace world_signal_helper;

            RS_WorldObjectSignal::initFromMemory(
                memory.slice(0, getRequiredMemorySize(object_num)), object_num
            );

            setPtr(translation, memory.ptr(), 0);

            return memory + getRequiredMemorySize(object_num);
        }
    };

    /**
     * Rotation signals applied to the whole structure: a quaternion and the
     * world pivot it turns about. One rotation and one pivot per signal entry.
     */
    struct Rotation : public RS_WorldObjectSignal {
        /// 4D rotation quaternion per signal entry.
        RQuat3rf* rotation = nullptr;

        /// 3D pivot position the rotation turns about per signal entry.
        RVec3rf* pivot = nullptr;

        Rotation() = default;

        [[nodiscard]] HOST_DEVICE_INLINE_QUALIFIER static RBigSize getRequiredMemorySize(
            RBigSize object_num = 1
        ) {
            using namespace world_signal_helper;
            return align(object_num * sizeof(RQuat3rf)) +  // rotation
                   align(object_num * sizeof(RVec3rf));    // pivot
        }

        HOST_DEVICE_INLINE_QUALIFIER RS_MemoryPtr
        initFromMemory(RS_MemoryPtr memory, RBigSize object_num = 1) {
            using namespace world_signal_helper;

            RS_WorldObjectSignal::initFromMemory(
                memory.slice(0, getRequiredMemorySize(object_num)), object_num
            );

            setPtr(rotation, memory.ptr(), 0);
            setPtr(pivot, rotation, object_num * sizeof(RQuat3rf));

            return memory + getRequiredMemorySize(object_num);
        }
    };
};

class RS_WorldTransformSignal : public RS_WorldTransformSignalBase {
   public:
    /// Structure global id.
    RIndex structure_gid = RS_NULL_INDEX;

    /// Translation signals, one 3D vector per signal index.
    Translation translation_signals;

    /// Rotation signals, one quaternion and pivot per signal index.
    Rotation rotation_signals;

    RS_WorldTransformSignal() = default;

    [[nodiscard]] HOST_DEVICE_INLINE_QUALIFIER static RBigSize
    getRequiredMemorySize(RBigSize translation_num = 1, RBigSize rotation_num = 1) {
        RBigSize base_size = RS_WorldRootSignal::getRequiredMemorySize();
        RBigSize translation_size = Translation::getRequiredMemorySize(translation_num);
        RBigSize rotation_size = Rotation::getRequiredMemorySize(rotation_num);

        RBigSize total_size = base_size + translation_size + rotation_size;
#ifdef RS_DEBUG_ENABLE_WORLD_SIGNAL
        printf(
            "Required memory sizes for transform signal:\n  Base: %u\n  Translation: %u\n  "
            "Rotation: %u\nTotal required size: %u\n",
            static_cast<unsigned int>(base_size),
            static_cast<unsigned int>(translation_size),
            static_cast<unsigned int>(rotation_size),
            static_cast<unsigned int>(total_size)
        );
#endif

        return total_size;
    }

    HOST_DEVICE_INLINE_QUALIFIER RS_MemoryPtr
    initFromMemory(RS_MemoryPtr memory, RBigSize translation_num = 1, RBigSize rotation_num = 1) {
#ifdef RS_DEBUG_ENABLE_WORLD_SIGNAL
        RS_MemoryPtr start_memory = memory;
        RS_MemoryPtr base_start = memory;
        memory = RS_WorldRootSignal::initFromMemory(memory);
        RBigSize base_size = memory.as<char>() - base_start.as<char>();

        RS_MemoryPtr translation_start = memory;
        memory = translation_signals.initFromMemory(memory, translation_num);
        RBigSize translation_size = memory.as<char>() - translation_start.as<char>();

        RS_MemoryPtr rotation_start = memory;
        memory = rotation_signals.initFromMemory(memory, rotation_num);
        RBigSize rotation_size = memory.as<char>() - rotation_start.as<char>();

        RBigSize total_size = memory.as<char>() - start_memory.as<char>();

        printf(
            "Occupied memory sizes for transform signal:\n  Base: %u\n  Translation: %u\n  "
            "Rotation: %u\nTotal occupied size: %u\n",
            static_cast<unsigned int>(base_size),
            static_cast<unsigned int>(translation_size),
            static_cast<unsigned int>(rotation_size),
            static_cast<unsigned int>(total_size)
        );
#else
        memory = RS_WorldRootSignal::initFromMemory(memory);
        memory = translation_signals.initFromMemory(memory, translation_num);
        memory = rotation_signals.initFromMemory(memory, rotation_num);
#endif

        return memory;
    }
};

}  // namespace rise

#endif  // RS_WORLD_SIGNAL_H
