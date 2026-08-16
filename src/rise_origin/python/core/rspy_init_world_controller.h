// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RSPY_INIT_WORLD_CONTROLLER_H
#define RSPY_INIT_WORLD_CONTROLLER_H

#include "common/rspy_common.h"
#include "core/rspy_init_world_record.h"
#include "core/rspy_init_world_signal.h"
#include "core/rspy_world_view_base.h"

/*****************************************************************
 * Controller wrapper.
 *****************************************************************/

class RSPY_WorldController {
   public:
    RS_WorldController controller;
    std::shared_ptr<RSPY_WorldCallbackScope> scope;
    RSPY_WorldController(
        const RS_WorldController &ctrl,
        std::shared_ptr<RSPY_WorldCallbackScope> scope
    )
        : controller(ctrl), scope(std::move(scope)) {}

    [[nodiscard]] std::string name() const { return controller.name; }

    [[nodiscard]] nb::list records() const {
        nb::list result;
        for (const auto &record : controller.records) {
            record.visit([&](const auto &held) {
                using T = std::decay_t<decltype(held)>;
                if constexpr (std::is_same_v<T, RS_WorldStructureVoxelRecord>) {
                    result.append(
                        nb::cast(RSPY_WorldStructureVoxelRecord(held, held.root.device(), scope))
                    );
                } else if constexpr (std::is_same_v<T, RS_WorldCameraPerspectiveRecord>) {
                    result.append(
                        nb::cast(RSPY_WorldCameraPerspectiveRecord(held, held.root.device(), scope))
                    );
                } else if constexpr (std::is_same_v<T, RS_WorldCameraStereoRecord>) {
                    result.append(
                        nb::cast(RSPY_WorldCameraStereoRecord(held, held.root.device(), scope))
                    );
                } else if constexpr (std::is_same_v<T, RS_WorldRaySensorRecord>) {
                    result.append(
                        nb::cast(RSPY_WorldRaySensorRecord(held, held.root.device(), scope))
                    );
                } else if constexpr (std::is_same_v<T, RS_WorldIntersectRegionRecord>) {
                    result.append(
                        nb::cast(RSPY_WorldIntersectRegionRecord(held, held.root.device(), scope))
                    );
                }
            });
        }
        return result;
    }

    [[nodiscard]] nb::list signals() const {
        nb::list result;
        for (const auto &signal : controller.signals) {
            signal.visit([&](const auto &held) {
                using T = std::decay_t<decltype(held)>;
                if constexpr (std::is_same_v<T, RS_WorldStructureVoxelSignal>) {
                    result.append(
                        nb::cast(RSPY_WorldStructureVoxelSignal(held, held.root.device(), scope))
                    );
                } else if constexpr (std::is_same_v<T, RS_WorldCameraPerspectiveSignal>) {
                    result.append(
                        nb::cast(RSPY_WorldCameraPerspectiveSignal(held, held.root.device(), scope))
                    );
                } else if constexpr (std::is_same_v<T, RS_WorldCameraStereoSignal>) {
                    result.append(
                        nb::cast(RSPY_WorldCameraStereoSignal(held, held.root.device(), scope))
                    );
                } else if constexpr (std::is_same_v<T, RS_WorldRaySensorSignal>) {
                    result.append(
                        nb::cast(RSPY_WorldRaySensorSignal(held, held.root.device(), scope))
                    );
                } else if constexpr (std::is_same_v<T, RS_WorldForceSignal>) {
                    result.append(nb::cast(RSPY_WorldForceSignal(held, held.root.device(), scope)));
                } else if constexpr (std::is_same_v<T, RS_WorldTorqueSignal>) {
                    result.append(
                        nb::cast(RSPY_WorldTorqueSignal(held, held.root.device(), scope))
                    );
                } else if constexpr (std::is_same_v<T, RS_WorldTransformSignal>) {
                    result.append(
                        nb::cast(RSPY_WorldTransformSignal(held, held.root.device(), scope))
                    );
                }
            });
        }
        return result;
    }
};

/// Bind the runtime world controller view.
void initRSPYWorldController(nb::module_ &m);

#endif  // RSPY_INIT_WORLD_CONTROLLER_H
