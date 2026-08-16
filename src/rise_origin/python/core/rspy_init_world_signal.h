// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RSPY_INIT_WORLD_SIGNAL_H
#define RSPY_INIT_WORLD_SIGNAL_H

#include "common/rspy_common.h"
#include "core/rspy_world_view_base.h"

/*****************************************************************
 * Signal wrappers.
 *****************************************************************/

class RSPY_WorldStructureVoxelSignal : public RSPY_WorldSignalBase {
   public:
    RS_WorldStructureVoxelSignal signal;
    RSPY_WorldStructureVoxelSignal(
        const RS_WorldStructureVoxelSignal &sig,
        const rise::RS_DeviceLocation &device,
        std::shared_ptr<RSPY_WorldCallbackScope> scope
    )
        : RSPY_WorldSignalBase(device, std::move(scope)), signal(sig) {}

    class Expansion : public RSPY_WorldSignalBase {
       public:
        RS_WorldStructureVoxelSignal signal;
        Expansion(
            const RS_WorldStructureVoxelSignal &sig,
            const rise::RS_DeviceLocation &device,
            std::shared_ptr<RSPY_WorldCallbackScope> scope
        )
            : RSPY_WorldSignalBase(device, std::move(scope)), signal(sig) {}

        [[nodiscard]] RBigSize size() const { return signal.expansion_signals.object_num; }

        [[nodiscard]] RSPY_NdArray expansion() const {
            return _rw(signal.expansion_signals.expansion, size());
        }
    };

    class Hinge : public RSPY_WorldSignalBase {
       public:
        RS_WorldStructureVoxelSignal signal;
        Hinge(
            const RS_WorldStructureVoxelSignal &sig,
            const rise::RS_DeviceLocation &device,
            std::shared_ptr<RSPY_WorldCallbackScope> scope
        )
            : RSPY_WorldSignalBase(device, std::move(scope)), signal(sig) {}

        [[nodiscard]] RBigSize size() const { return signal.hinge_signals.object_num; }

        [[nodiscard]] RSPY_NdArray hinge() const { return _rw(signal.hinge_signals.hinge, size()); }
    };

    class Prismatic : public RSPY_WorldSignalBase {
       public:
        RS_WorldStructureVoxelSignal signal;
        Prismatic(
            const RS_WorldStructureVoxelSignal &sig,
            const rise::RS_DeviceLocation &device,
            std::shared_ptr<RSPY_WorldCallbackScope> scope
        )
            : RSPY_WorldSignalBase(device, std::move(scope)), signal(sig) {}

        [[nodiscard]] RBigSize size() const { return signal.prismatic_signals.object_num; }

        [[nodiscard]] RSPY_NdArray prismatic() const {
            return _rw(signal.prismatic_signals.prismatic, size());
        }
    };

    [[nodiscard]] Expansion expansion_signals() const { return Expansion(signal, _device, _scope); }
    [[nodiscard]] Hinge hinge_signals() const { return Hinge(signal, _device, _scope); }
    [[nodiscard]] Prismatic prismatic_signals() const { return Prismatic(signal, _device, _scope); }
};

class RSPY_WorldCameraPerspectiveSignal : public RSPY_WorldSignalBase {
   public:
    RS_WorldCameraPerspectiveSignal signal;
    RSPY_WorldCameraPerspectiveSignal(
        const RS_WorldCameraPerspectiveSignal &sig,
        const rise::RS_DeviceLocation &device,
        std::shared_ptr<RSPY_WorldCallbackScope> scope
    )
        : RSPY_WorldSignalBase(device, std::move(scope)), signal(sig) {}

    class Position : public RSPY_WorldSignalBase {
       public:
        RS_WorldCameraPerspectiveSignal signal;
        Position(
            const RS_WorldCameraPerspectiveSignal &sig,
            const rise::RS_DeviceLocation &device,
            std::shared_ptr<RSPY_WorldCallbackScope> scope
        )
            : RSPY_WorldSignalBase(device, std::move(scope)), signal(sig) {}

        [[nodiscard]] RBigSize size() const { return signal.position_signals.object_num; }

        [[nodiscard]] RSPY_NdArray position() const {
            return _rw(reinterpret_cast<RFloat *>(signal.position_signals.position), size(), 3);
        }
    };

    class Orientation : public RSPY_WorldSignalBase {
       public:
        RS_WorldCameraPerspectiveSignal signal;
        Orientation(
            const RS_WorldCameraPerspectiveSignal &sig,
            const rise::RS_DeviceLocation &device,
            std::shared_ptr<RSPY_WorldCallbackScope> scope
        )
            : RSPY_WorldSignalBase(device, std::move(scope)), signal(sig) {}

        [[nodiscard]] RBigSize size() const { return signal.orientation_signals.object_num; }

        [[nodiscard]] RSPY_NdArray orientation() const {
            return _rw(
                reinterpret_cast<RFloat *>(signal.orientation_signals.orientation), size(), 4
            );
        }
    };

    class Optics : public RSPY_WorldSignalBase {
       public:
        RS_WorldCameraPerspectiveSignal signal;
        Optics(
            const RS_WorldCameraPerspectiveSignal &sig,
            const rise::RS_DeviceLocation &device,
            std::shared_ptr<RSPY_WorldCallbackScope> scope
        )
            : RSPY_WorldSignalBase(device, std::move(scope)), signal(sig) {}

        [[nodiscard]] RBigSize size() const { return signal.optics_signals.object_num; }

        [[nodiscard]] RSPY_NdArray focus_distance() const {
            return _rw(signal.optics_signals.focus_distance, size());
        }
        [[nodiscard]] RSPY_NdArray field_of_view() const {
            return _rw(signal.optics_signals.field_of_view, size());
        }
    };

    [[nodiscard]] Position position_signals() const { return Position(signal, _device, _scope); }
    [[nodiscard]] Orientation orientation_signals() const {
        return Orientation(signal, _device, _scope);
    }
    [[nodiscard]] Optics optics_signals() const { return Optics(signal, _device, _scope); }
};

class RSPY_WorldCameraStereoSignal : public RSPY_WorldSignalBase {
   public:
    RS_WorldCameraStereoSignal signal;
    RSPY_WorldCameraStereoSignal(
        const RS_WorldCameraStereoSignal &sig,
        const rise::RS_DeviceLocation &device,
        std::shared_ptr<RSPY_WorldCallbackScope> scope
    )
        : RSPY_WorldSignalBase(device, std::move(scope)), signal(sig) {}

    class Position : public RSPY_WorldSignalBase {
       public:
        RS_WorldCameraSignalBase::Position position;
        Position(
            const RS_WorldCameraSignalBase::Position &p,
            const rise::RS_DeviceLocation &device,
            std::shared_ptr<RSPY_WorldCallbackScope> scope
        )
            : RSPY_WorldSignalBase(device, std::move(scope)), position(p) {}

        [[nodiscard]] RBigSize size() const { return position.object_num; }

        [[nodiscard]] RSPY_NdArray position_array() const {
            return _rw(reinterpret_cast<RFloat *>(position.position), size(), 3);
        }
    };

    class Orientation : public RSPY_WorldSignalBase {
       public:
        RS_WorldCameraSignalBase::Orientation orientation;
        Orientation(
            const RS_WorldCameraSignalBase::Orientation &o,
            const rise::RS_DeviceLocation &device,
            std::shared_ptr<RSPY_WorldCallbackScope> scope
        )
            : RSPY_WorldSignalBase(device, std::move(scope)), orientation(o) {}

        [[nodiscard]] RBigSize size() const { return orientation.object_num; }

        [[nodiscard]] RSPY_NdArray orientation_array() const {
            return _rw(reinterpret_cast<RFloat *>(orientation.orientation), size(), 4);
        }
    };

    class Optics : public RSPY_WorldSignalBase {
       public:
        RS_WorldCameraSignalBase::Optics optics;
        Optics(
            const RS_WorldCameraSignalBase::Optics &o,
            const rise::RS_DeviceLocation &device,
            std::shared_ptr<RSPY_WorldCallbackScope> scope
        )
            : RSPY_WorldSignalBase(device, std::move(scope)), optics(o) {}

        [[nodiscard]] RBigSize size() const { return optics.object_num; }

        [[nodiscard]] RSPY_NdArray field_of_view() const {
            return _rw(optics.field_of_view, size());
        }
    };

    [[nodiscard]] Position left_position_signals() const {
        return Position(signal.left_position_signals, _device, _scope);
    }
    [[nodiscard]] Position right_position_signals() const {
        return Position(signal.right_position_signals, _device, _scope);
    }
    [[nodiscard]] Orientation left_orientation_signals() const {
        return Orientation(signal.left_orientation_signals, _device, _scope);
    }
    [[nodiscard]] Orientation right_orientation_signals() const {
        return Orientation(signal.right_orientation_signals, _device, _scope);
    }
    [[nodiscard]] Optics left_optics_signals() const {
        return Optics(signal.left_optics_signals, _device, _scope);
    }
    [[nodiscard]] Optics right_optics_signals() const {
        return Optics(signal.right_optics_signals, _device, _scope);
    }
};

class RSPY_WorldRaySensorSignal : public RSPY_WorldSignalBase {
   public:
    RS_WorldRaySensorSignal signal;
    RSPY_WorldRaySensorSignal(
        const RS_WorldRaySensorSignal &sig,
        const rise::RS_DeviceLocation &device,
        std::shared_ptr<RSPY_WorldCallbackScope> scope
    )
        : RSPY_WorldSignalBase(device, std::move(scope)), signal(sig) {}

    class Position : public RSPY_WorldSignalBase {
       public:
        RS_WorldRaySensorSignal signal;
        Position(
            const RS_WorldRaySensorSignal &sig,
            const rise::RS_DeviceLocation &device,
            std::shared_ptr<RSPY_WorldCallbackScope> scope
        )
            : RSPY_WorldSignalBase(device, std::move(scope)), signal(sig) {}

        [[nodiscard]] RBigSize size() const { return signal.position_signals.object_num; }

        [[nodiscard]] RSPY_NdArray position() const {
            return _rw(reinterpret_cast<RFloat *>(signal.position_signals.position), size(), 3);
        }
    };

    class Orientation : public RSPY_WorldSignalBase {
       public:
        RS_WorldRaySensorSignal signal;
        Orientation(
            const RS_WorldRaySensorSignal &sig,
            const rise::RS_DeviceLocation &device,
            std::shared_ptr<RSPY_WorldCallbackScope> scope
        )
            : RSPY_WorldSignalBase(device, std::move(scope)), signal(sig) {}

        [[nodiscard]] RBigSize size() const { return signal.orientation_signals.object_num; }

        [[nodiscard]] RSPY_NdArray orientation() const {
            return _rw(
                reinterpret_cast<RFloat *>(signal.orientation_signals.orientation), size(), 4
            );
        }
    };

    [[nodiscard]] Position position_signals() const { return Position(signal, _device, _scope); }
    [[nodiscard]] Orientation orientation_signals() const {
        return Orientation(signal, _device, _scope);
    }
};

class RSPY_WorldForceSignal : public RSPY_WorldSignalBase {
   public:
    RS_WorldForceSignal signal;
    RSPY_WorldForceSignal(
        const RS_WorldForceSignal &sig,
        const rise::RS_DeviceLocation &device,
        std::shared_ptr<RSPY_WorldCallbackScope> scope
    )
        : RSPY_WorldSignalBase(device, std::move(scope)), signal(sig) {}

    class Force : public RSPY_WorldSignalBase {
       public:
        RS_WorldForceSignal signal;
        Force(
            const RS_WorldForceSignal &sig,
            const rise::RS_DeviceLocation &device,
            std::shared_ptr<RSPY_WorldCallbackScope> scope
        )
            : RSPY_WorldSignalBase(device, std::move(scope)), signal(sig) {}

        [[nodiscard]] RBigSize size() const { return signal.force_signals.object_num; }

        [[nodiscard]] RSPY_NdArray force() const {
            return _rw(reinterpret_cast<RFloat *>(signal.force_signals.force), size(), 3);
        }
    };

    [[nodiscard]] Force force_signals() const { return Force(signal, _device, _scope); }
};

class RSPY_WorldTorqueSignal : public RSPY_WorldSignalBase {
   public:
    RS_WorldTorqueSignal signal;
    RSPY_WorldTorqueSignal(
        const RS_WorldTorqueSignal &sig,
        const rise::RS_DeviceLocation &device,
        std::shared_ptr<RSPY_WorldCallbackScope> scope
    )
        : RSPY_WorldSignalBase(device, std::move(scope)), signal(sig) {}

    class Torque : public RSPY_WorldSignalBase {
       public:
        RS_WorldTorqueSignal signal;
        Torque(
            const RS_WorldTorqueSignal &sig,
            const rise::RS_DeviceLocation &device,
            std::shared_ptr<RSPY_WorldCallbackScope> scope
        )
            : RSPY_WorldSignalBase(device, std::move(scope)), signal(sig) {}

        [[nodiscard]] RBigSize size() const { return signal.torque_signals.object_num; }

        [[nodiscard]] RSPY_NdArray torque() const {
            return _rw(reinterpret_cast<RFloat *>(signal.torque_signals.torque), size(), 3);
        }
    };

    [[nodiscard]] Torque torque_signals() const { return Torque(signal, _device, _scope); }
};

class RSPY_WorldTransformSignal : public RSPY_WorldSignalBase {
   public:
    RS_WorldTransformSignal signal;
    RSPY_WorldTransformSignal(
        const RS_WorldTransformSignal &sig,
        const rise::RS_DeviceLocation &device,
        std::shared_ptr<RSPY_WorldCallbackScope> scope
    )
        : RSPY_WorldSignalBase(device, std::move(scope)), signal(sig) {}

    class Translation : public RSPY_WorldSignalBase {
       public:
        RS_WorldTransformSignal signal;
        Translation(
            const RS_WorldTransformSignal &sig,
            const rise::RS_DeviceLocation &device,
            std::shared_ptr<RSPY_WorldCallbackScope> scope
        )
            : RSPY_WorldSignalBase(device, std::move(scope)), signal(sig) {}

        [[nodiscard]] RBigSize size() const { return signal.translation_signals.object_num; }

        [[nodiscard]] RSPY_NdArray translation() const {
            return _rw(
                reinterpret_cast<RFloat *>(signal.translation_signals.translation), size(), 3
            );
        }
    };

    class Rotation : public RSPY_WorldSignalBase {
       public:
        RS_WorldTransformSignal signal;
        Rotation(
            const RS_WorldTransformSignal &sig,
            const rise::RS_DeviceLocation &device,
            std::shared_ptr<RSPY_WorldCallbackScope> scope
        )
            : RSPY_WorldSignalBase(device, std::move(scope)), signal(sig) {}

        [[nodiscard]] RBigSize size() const { return signal.rotation_signals.object_num; }

        [[nodiscard]] RSPY_NdArray rotation() const {
            return _rw(reinterpret_cast<RFloat *>(signal.rotation_signals.rotation), size(), 4);
        }

        [[nodiscard]] RSPY_NdArray pivot() const {
            return _rw(reinterpret_cast<RFloat *>(signal.rotation_signals.pivot), size(), 3);
        }
    };

    [[nodiscard]] Translation translation_signals() const {
        return Translation(signal, _device, _scope);
    }

    [[nodiscard]] Rotation rotation_signals() const { return Rotation(signal, _device, _scope); }
};

/// Bind the runtime world signal slot types.
void initRSPYWorldSignal(nb::module_ &m);

#endif  // RSPY_INIT_WORLD_SIGNAL_H
