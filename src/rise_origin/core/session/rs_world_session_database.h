// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_SESSION_DATABASE_H
#define RS_WORLD_SESSION_DATABASE_H

#include <map>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "rise_origin/core/rs_world_session_access.h"

namespace rise {

/**
 * @brief Everything one component owns in a session.
 */
struct RS_WorldSessionOwnership {
    /// Resources the component owns.
    std::unordered_set<std::string> resources;

    /// Essences the component owns.
    std::unordered_set<std::string> essences;

    /// Entities the component owns.
    std::unordered_set<std::string> entities;

    /// Records the component owns.
    std::unordered_set<std::string> records;

    /// Signals the component owns.
    std::unordered_set<std::string> signals;

    /// Recorders the component owns.
    std::unordered_set<std::string> recorders;

    /// Controllers the component owns.
    std::unordered_set<std::string> controllers;
};

/**
 * @brief What each component in a session owns.
 * @details One instance serves one session. It is a table: it knows nothing about tasks, threads
 * or the world, and RS_WorldSession is the only thing that writes it.
 */
class RS_WorldSessionDatabase {
   public:
    RS_WorldSessionDatabase() = default;

    RS_WorldSessionDatabase(const RS_WorldSessionDatabase &) = delete;
    RS_WorldSessionDatabase &operator=(const RS_WorldSessionDatabase &) = delete;

    /**
     * @brief Returns every component with a row.
     */
    [[nodiscard]] std::vector<std::string> getComponentNames() const;

    /**
     * @brief Forgets everything recorded for a component.
     */
    void dropComponent(const std::string &component_name);

    /**
     * @brief Set ownership of a characterization.
     */
    void setOwner(
        RSE_WorldSessionRSCType type,
        const std::string &rsc_name,
        const std::string &component_name
    );

    /**
     * @brief Remove the component's ownership of a characterization.
     */
    void clearOwner(RSE_WorldSessionRSCType type, const std::string &rsc_name);

    /**
     * @brief Returns the component owning a characterization, empty when nobody is.
     */
    [[nodiscard]] std::string
    findOwner(RSE_WorldSessionRSCType type, const std::string &rsc_name) const;

    /**
     * @brief Returns everything a component owns, empty when it owns nothing.
     */
    [[nodiscard]] RS_WorldSessionOwnership findOwnership(const std::string &component_name) const;

    /**
     * @brief Returns every owned name of one characterization kind.
     */
    [[nodiscard]] std::vector<std::string> findNames(RSE_WorldSessionRSCType type) const;

    /**
     * @brief Returns the whole table as json.
     */
    [[nodiscard]] std::string toJson() const;

    /**
     * @brief Replaces the whole table with what the json says.
     * @throws RS_InvalidArgumentException when the json is not a table this class wrote.
     */
    void fromJson(const std::string &text);

   private:
    /// Guards both directions.
    mutable std::mutex _mutex;

    /// Characterization to the component owning it.
    std::map<std::pair<RSE_WorldSessionRSCType, std::string>, std::string> _owner;

    /// Component to everything it owns, so a handle is seeded in one read.
    std::unordered_map<std::string, RS_WorldSessionOwnership> _ownership;

    /**
     * @brief Returns the set of one ownership of the given characterization kind.
     */
    static std::unordered_set<std::string> &
    _getOwnershipSet(RS_WorldSessionOwnership &ownership, RSE_WorldSessionRSCType type);
};

}  // namespace rise

#endif  // RS_WORLD_SESSION_DATABASE_H
