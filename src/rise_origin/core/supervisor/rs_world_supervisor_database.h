// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_SUPERVISOR_DATABASE_H
#define RS_WORLD_SUPERVISOR_DATABASE_H

#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "rise_origin/core/rs_world_def.h"
#include "rise_origin/rsc/rsc_simulation.h"
#include "rise_origin/utils/rs_def.h"

namespace rise {

/**
 * @brief What the world knows about each named characterization beyond the characterization
 *        itself: the user holding it, whether it is ephemeral, and the names it is built on.
 * @details Written only by the supervisor for changes the kernel confirmed, and by nobody on a
 * user's thread. The local user is the root and is answered as an administrator.
 */
class RS_WorldSupervisorDatabase {
   public:
    explicit RS_WorldSupervisorDatabase(
        const rsc::RSC_SimulationUserAuthenticationConstant &authentication
    );

    RS_WorldSupervisorDatabase(const RS_WorldSupervisorDatabase &) = delete;
    RS_WorldSupervisorDatabase &operator=(const RS_WorldSupervisorDatabase &) = delete;

    /*****************************************************************
     * Users
     *****************************************************************/
    /**
     * @brief Returns the user's type.
     * @throws RS_InvalidAccessException when the user is unknown, the password is wrong, or the
     *         user is the local one, which is never reached by password.
     */
    [[nodiscard]] RSE_WorldUserType
    authenticate(const std::string &user_name, const std::string &password) const;

    /**
     * @brief Returns the user's type, administrator for the local user.
     * @throws RS_InvalidAccessException when the user is unknown.
     */
    [[nodiscard]] RSE_WorldUserType findUserType(const std::string &user_name) const;

    /**
     * @brief Returns every user the database admits.
     */
    [[nodiscard]] std::vector<std::string> getUserNames() const;

    /*****************************************************************
     * Objects
     *****************************************************************/
    /**
     * @brief Records an object, the user holding it and whether it is ephemeral.
     */
    void addObject(
        const RS_WorldCharacterizationName &name,
        const std::string &user_name,
        bool is_ephemeral
    );

    /**
     * @brief Forgets an object and every dependency recorded on it, in both directions.
     */
    void removeObject(const RS_WorldCharacterizationName &name);

    /**
     * @brief Whether the object is recorded.
     */
    [[nodiscard]] bool hasObject(const RS_WorldCharacterizationName &name) const;

    /**
     * @brief Returns the user holding the object, empty when nobody is.
     */
    [[nodiscard]] std::string findObjectOwner(const RS_WorldCharacterizationName &name) const;

    /**
     * @brief Whether the object goes away with its session; false when it is not recorded.
     */
    [[nodiscard]] bool isObjectEphemeral(const RS_WorldCharacterizationName &name) const;

    /**
     * @brief Returns everything a user holds, one list per kind.
     */
    [[nodiscard]] RS_WorldCharacterizationNames findObjectsOwnedBy(const std::string &user_name
    ) const;

    /*****************************************************************
     * Dependencies
     *****************************************************************/
    /**
     * @brief Records that an object is built on another.
     */
    void addDependency(
        const RS_WorldCharacterizationName &name,
        const RS_WorldCharacterizationName &on_name
    );

    /**
     * @brief Forgets that an object is built on another.
     */
    void removeDependency(
        const RS_WorldCharacterizationName &name,
        const RS_WorldCharacterizationName &on_name
    );

    /**
     * @brief Whether an object is recorded as built on another.
     */
    [[nodiscard]] bool hasDependency(
        const RS_WorldCharacterizationName &name,
        const RS_WorldCharacterizationName &on_name
    ) const;

    /**
     * @brief Returns what an object is built on, one level.
     */
    [[nodiscard]] std::vector<RS_WorldCharacterizationName> findDependencies(
        const RS_WorldCharacterizationName &name
    ) const;

    /**
     * @brief Returns what is built on an object, one level.
     */
    [[nodiscard]] std::vector<RS_WorldCharacterizationName> findDependents(
        const RS_WorldCharacterizationName &name
    ) const;

    /**
     * @brief Returns the names and everything built on them, dependents before what they are
     *        built on, so removing in that order breaks nothing.
     * @throws RS_InvalidOperationException when the dependencies form a cycle.
     */
    [[nodiscard]] std::vector<RS_WorldCharacterizationName> findDependentsRecursively(
        const std::vector<RS_WorldCharacterizationName> &names
    ) const;

   private:
    /// One recorded object.
    struct ObjectRow {
        std::string owner;
        bool is_ephemeral = false;
    };

    /// Guards the three tables.
    mutable std::mutex _table_mutex;

    /// Users the database admits, as the world characterized them.
    rsc::RSC_SimulationUserAuthenticationConstant _authentication;

    /// Every recorded object, keyed by name.
    std::map<RS_WorldCharacterizationName, ObjectRow> _objects;

    /// Each object to the names it is built on.
    std::map<RS_WorldCharacterizationName, std::set<RS_WorldCharacterizationName>> _dependencies;

    /// Each object to the names built on it.
    std::map<RS_WorldCharacterizationName, std::set<RS_WorldCharacterizationName>> _dependents;
};

}  // namespace rise

#endif  // RS_WORLD_SUPERVISOR_DATABASE_H
