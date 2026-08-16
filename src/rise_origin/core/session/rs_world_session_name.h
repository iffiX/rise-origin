// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_SESSION_NAME_H
#define RS_WORLD_SESSION_NAME_H

#include <string>
#include <vector>

#include "rise_origin/utils/rs_exception.h"
#include "rise_origin/utils/string/rs_string.h"

namespace rise {

/// Separator between a component's name and the names of the characterizations it makes.
inline constexpr const char *RS_WORLD_SESSION_NAME_SEPARATOR = "#";

/// Marks a name whose characterization the session removes when it starts.
inline constexpr const char *RS_WORLD_SESSION_EPHEMERAL_MARK = "(ephemeral)";

/// Marks a name whose characterization outlives the session that made it.
inline constexpr const char *RS_WORLD_SESSION_PERSISTENT_MARK = "(persistent)";

/// Name of the core component, which every session builds and no other component may take.
inline const std::string RS_WORLD_SESSION_CORE_NAME = "core";

/**
 * @brief Throw unless a component's name carries only letters and underscores.
 * @throws RS_InvalidArgumentException if the name is empty or carries anything else.
 */
inline void checkWorldSessionComponentName(const std::string &component_name) {
    if (component_name.empty()) {
        RS_THROW(RS_InvalidArgumentException("A session component name cannot be empty"));
    }
    for (char one : component_name) {
        if (!((one >= 'a' && one <= 'z') || (one >= 'A' && one <= 'Z') || one == '_')) {
            RS_THROW(RS_InvalidArgumentException(
                "Session component name [{}] carries [{}], which is outside a-z, A-Z and _",
                component_name,
                std::string(1, one)
            ));
        }
    }
}

/**
 * @brief Compose the name of a characterization the session removes when it starts.
 * @throws RS_InvalidArgumentException if the component name is empty or carries anything outside
 *         a-z, A-Z and _.
 */
template <typename... Parts>
std::string
makeWorldSessionEphemeralName(const std::string &component_name, const Parts &...parts) {
    checkWorldSessionComponentName(component_name);
    std::vector<std::string> segments{
        component_name, RS_WORLD_SESSION_EPHEMERAL_MARK, std::string(parts)...
    };
    return join(RS_WORLD_SESSION_NAME_SEPARATOR, segments);
}

/**
 * @brief Compose the name of a characterization that outlives the session that made it.
 * @throws RS_InvalidArgumentException if the component name is empty or carries anything outside
 *         a-z, A-Z and _.
 */
template <typename... Parts>
std::string
makeWorldSessionPersistentName(const std::string &component_name, const Parts &...parts) {
    checkWorldSessionComponentName(component_name);
    std::vector<std::string> segments{
        component_name, RS_WORLD_SESSION_PERSISTENT_MARK, std::string(parts)...
    };
    return join(RS_WORLD_SESSION_NAME_SEPARATOR, segments);
}

/**
 * @brief Compose the name of a characterization that sits under one already composed, which
 *        carries the component and the status in its head.
 */
template <typename... Parts>
std::string makeWorldSessionSubName(const std::string &name, const Parts &...parts) {
    std::vector<std::string> segments{name, std::string(parts)...};
    return join(RS_WORLD_SESSION_NAME_SEPARATOR, segments);
}

/**
 * @brief Read the component's name out of a composed characterization name, empty when the name
 *        carries none.
 */
inline std::string readWorldSessionComponentName(const std::string &name) {
    if (name.empty()) return {};
    std::vector<std::string> segments = split(name, RS_WORLD_SESSION_NAME_SEPARATOR);
    if (segments.size() < 2) return {};
    if (segments[1] != RS_WORLD_SESSION_EPHEMERAL_MARK &&
        segments[1] != RS_WORLD_SESSION_PERSISTENT_MARK) {
        return {};
    }
    return segments.front();
}

/**
 * @brief Whether a characterization name is one the session removes when it starts.
 */
inline bool isWorldSessionEphemeralName(const std::string &name) {
    if (name.empty()) return false;
    std::vector<std::string> segments = split(name, RS_WORLD_SESSION_NAME_SEPARATOR);
    return segments.size() >= 2 && segments[1] == RS_WORLD_SESSION_EPHEMERAL_MARK;
}

/**
 * @brief Whether a characterization name belongs to the named component.
 */
inline bool isWorldSessionNameOf(const std::string &name, const std::string &component_name) {
    return !component_name.empty() && readWorldSessionComponentName(name) == component_name;
}

}  // namespace rise

#endif  // RS_WORLD_SESSION_NAME_H
