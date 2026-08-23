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

/// Name of the core component, which every session builds and no other component may take.
inline const std::string RS_WORLD_SESSION_CORE_NAME = "core";

/**
 * @brief Throw unless a component's name begins with a letter or an underscore and carries only
 *        letters, digits and underscores.
 * @throws RS_InvalidArgumentException if the name is empty, begins with a digit, or carries
 *         anything else.
 */
inline void checkWorldSessionComponentName(const std::string &component_name) {
    if (component_name.empty()) {
        RS_THROW(RS_InvalidArgumentException("A session component name cannot be empty"));
    }
    char head = component_name.front();
    if (!((head >= 'a' && head <= 'z') || (head >= 'A' && head <= 'Z') || head == '_')) {
        RS_THROW(RS_InvalidArgumentException(
            "Session component name [{}] begins with [{}], which is outside a-z, A-Z and _",
            component_name,
            std::string(1, head)
        ));
    }
    for (char one : component_name) {
        if (!((one >= 'a' && one <= 'z') || (one >= 'A' && one <= 'Z') ||
              (one >= '0' && one <= '9') || one == '_')) {
            RS_THROW(RS_InvalidArgumentException(
                "Session component name [{}] carries [{}], which is outside a-z, A-Z, 0-9 and _",
                component_name,
                std::string(1, one)
            ));
        }
    }
}

/**
 * @brief Compose the name of a characterization a component makes, under the component's own name.
 * @throws RS_InvalidArgumentException if the component name is empty, begins with a digit, or
 *         carries anything outside a-z, A-Z, 0-9 and _.
 */
template <typename... Parts>
std::string makeWorldSessionName(const std::string &component_name, const Parts &...parts) {
    checkWorldSessionComponentName(component_name);
    std::vector<std::string> segments{component_name, std::string(parts)...};
    return join(RS_WORLD_SESSION_NAME_SEPARATOR, segments);
}

/**
 * @brief Compose the name of a characterization that sits under one already composed.
 */
template <typename... Parts>
std::string makeWorldSessionSubName(const std::string &name, const Parts &...parts) {
    std::vector<std::string> segments{name, std::string(parts)...};
    return join(RS_WORLD_SESSION_NAME_SEPARATOR, segments);
}

}  // namespace rise

#endif  // RS_WORLD_SESSION_NAME_H
