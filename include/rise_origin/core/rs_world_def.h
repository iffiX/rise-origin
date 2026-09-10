// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_DEF_H
#define RS_WORLD_DEF_H

#include <string>
#include <vector>

#include "rise_origin/utils/rs_def.h"

namespace rise {

/**
 * @brief Lifecycle status of a world.
 * @details Values at or above RSE_WORLD_MAX_NORMAL_STATE, plus RSE_WORLD_END_SUCCESS and
 * RSE_WORLD_END_TERMINATED, are terminal ends as reported by isWorldEnd.
 */
RS_ENUM(
    RSE_WorldStatus,
    unsigned int,
    (RSE_WORLD_END_SUCCESS, 0),
    (RSE_WORLD_END_TERMINATED, 1),
    (RSE_WORLD_END_FAILED_WITH_INVALID_CONFIG, 100),
    (RSE_WORLD_END_FAILED_WITH_SIMULATION_EXCEPTION, 101),
    (RSE_WORLD_END_FAILED_WITH_WORLD_COORDINATOR_EXCEPTION, 102),
    (RSE_WORLD_UNINITIALIZED, 10),
    (RSE_WORLD_INITIALIZING, 11),
    (RSE_WORLD_RUNNING, 12),
    (RSE_WORLD_PAUSED, 13),
    (RSE_WORLD_TERMINATING, 14),
    (RSE_WORLD_MAX_NORMAL_STATE, 99)
)

/**
 * @brief Kind of a named characterization.
 */
RS_ENUM(
    RSE_WorldRSCType,
    RIndex,
    (RSE_WORLD_RSC_RESOURCE, 0),
    (RSE_WORLD_RSC_ESSENCE, 1),
    (RSE_WORLD_RSC_ENTITY, 2),
    (RSE_WORLD_RSC_RECORD, 3),
    (RSE_WORLD_RSC_SIGNAL, 4),
    (RSE_WORLD_RSC_RECORDER, 5),
    (RSE_WORLD_RSC_CONTROLLER, 6)
)

/**
 * @brief Kind of a world entity.
 */
RS_ENUM(
    RSE_WorldEntityType,
    unsigned int,
    (RSE_WORLD_ENTITY_TYPE_COSMIC_BACKGROUND, 0),
    (RSE_WORLD_ENTITY_TYPE_FLOOR, 1),
    (RSE_WORLD_ENTITY_TYPE_STRUCTURE_VOXEL, 2)
)

/**
 * @brief What an account may reach in the world.
 */
RS_ENUM(
    RSE_WorldUserType,
    RIndex,
    (RSE_WORLD_USER_TYPE_REGULAR, 0),
    (RSE_WORLD_USER_TYPE_ADMINISTRATOR, 1)
)

/**
 * @brief One named characterization, its kind and its name.
 */
struct RS_WorldCharacterizationName {
    /// Kind of the characterization.
    RSE_WorldRSCType type = RSE_WORLD_RSC_ENTITY;

    /// Name of the characterization.
    std::string name;

    bool operator==(const RS_WorldCharacterizationName& other) const {
        return type == other.type && name == other.name;
    }

    bool operator<(const RS_WorldCharacterizationName& other) const {
        return type != other.type ? type < other.type : name < other.name;
    }

    template <typename Serializer>
    void serialize(Serializer& s) {
        s("type", type);
        s("name", name);
    }
};

/**
 * @brief Names of everything standing in a world, one list per kind.
 */
struct RS_WorldCharacterizationNames {
    /// Names of the resources.
    std::vector<std::string> resources;

    /// Names of the essences.
    std::vector<std::string> essences;

    /// Names of the entities.
    std::vector<std::string> entities;

    /// Names of the records.
    std::vector<std::string> records;

    /// Names of the signals.
    std::vector<std::string> signals;

    /// Names of the recorders.
    std::vector<std::string> recorders;

    /// Names of the controllers.
    std::vector<std::string> controllers;

    template <typename Serializer>
    void serialize(Serializer& s) {
        s("resources", resources);
        s("essences", essences);
        s("entities", entities);
        s("records", records);
        s("signals", signals);
        s("recorders", recorders);
        s("controllers", controllers);
    }
};

inline bool isWorldEnd(const RSE_WorldStatus& status) {
    return status == RSE_WORLD_END_SUCCESS || status == RSE_WORLD_END_TERMINATED ||
           status > RSE_WORLD_MAX_NORMAL_STATE;
}

}  // namespace rise

#endif  // RS_WORLD_DEF_H
