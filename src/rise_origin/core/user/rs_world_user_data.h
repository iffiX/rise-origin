// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_USER_DATA_H
#define RS_WORLD_USER_DATA_H

#include <string>
#include <unordered_set>

#include "rise_origin/utils/rs_def.h"

namespace rise {

/**
 * @brief What an account may reach in the world.
 */
RS_ENUM(
    RSE_WorldUserType,
    RIndex,
    (RSE_WORLD_USER_TYPE_REGULAR, 0),
    (RSE_WORLD_USER_TYPE_ADMINISTRATOR, 1)
);

/**
 * @brief Kind of characterization a user holds.
 */
RS_ENUM(
    RSE_WorldUserRSCType,
    RIndex,
    (RSE_WORLD_USER_RSC_RESOURCE, 0),
    (RSE_WORLD_USER_RSC_ESSENCE, 1),
    (RSE_WORLD_USER_RSC_ENTITY, 2),
    (RSE_WORLD_USER_RSC_RECORD, 3),
    (RSE_WORLD_USER_RSC_SIGNAL, 4),
    (RSE_WORLD_USER_RSC_RECORDER, 5),
    (RSE_WORLD_USER_RSC_CONTROLLER, 6)
);

/**
 * @brief Everything one user holds in a world.
 */
struct RS_WorldUserOwnership {
    /// Resources the user holds.
    std::unordered_set<std::string> resources;

    /// Essences the user holds.
    std::unordered_set<std::string> essences;

    /// Entities the user holds.
    std::unordered_set<std::string> entities;

    /// Records the user holds.
    std::unordered_set<std::string> records;

    /// Signals the user holds.
    std::unordered_set<std::string> signals;

    /// Recorders the user holds.
    std::unordered_set<std::string> recorders;

    /// Controllers the user holds.
    std::unordered_set<std::string> controllers;
};

}  // namespace rise

#endif  // RS_WORLD_USER_DATA_H
