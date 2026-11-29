// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_SUPERVISOR_DATABASE_H
#define RS_WORLD_SUPERVISOR_DATABASE_H

#include <array>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "rise_origin/core/rs_world_def.h"
#include "rise_origin/rsc/rsc_simulation.h"
#include "rise_origin/rsc/rsc_world.h"
#include "rise_origin/utils/data/rs_any.h"
#include "rise_origin/utils/rs_def.h"

namespace rise {

/**
 * @brief The index of the world, as the supervisor last confirmed it: the world's name and
 *        simulation settings, every object's gid, the user holding it, whether it is frozen, and
 *        the names it is built on. The characterizations themselves live in the store service.
 * @details Written only by the supervisor for changes the workers confirmed, and by nobody on a
 * user's thread. Every read of the world's index is answered here, so a read never reaches a
 * worker. The root user is answered as an administrator.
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
     *         user is root. Root has no password.
     */
    [[nodiscard]] RSE_WorldUserType
    authenticate(const std::string &user_name, const std::string &password) const;

    /**
     * @brief Returns the user's type, administrator for the root user.
     * @throws RS_InvalidAccessException when the user is unknown.
     */
    [[nodiscard]] RSE_WorldUserType findUserType(const std::string &user_name) const;

    /**
     * @brief Returns every user the database admits.
     */
    [[nodiscard]] std::vector<std::string> getUserNames() const;

    /*****************************************************************
     * World
     *****************************************************************/
    void setWorldName(const std::string &name);
    [[nodiscard]] std::string getWorldName() const;
    void setSimulation(const rsc::RSC_Simulation &simulation);
    [[nodiscard]] rsc::RSC_Simulation getSimulation() const;

    /**
     * @brief Returns every recorded name, one list per kind.
     */
    [[nodiscard]] RS_WorldCharacterizationNames getObjectNames() const;

    /*****************************************************************
     * Objects
     *****************************************************************/
    /**
     * @brief Records an object: its gid and the user holding it.
     */
    void
    addObject(const RS_WorldCharacterizationName &name, const std::string &user_name, RGid gid);

    /**
     * @brief Forgets an object and every dependency recorded on it, in both directions.
     */
    void removeObject(const RS_WorldCharacterizationName &name);

    /**
     * @brief Marks an entity frozen or stepping again.
     */
    void setObjectFrozen(const RS_WorldCharacterizationName &name, bool is_frozen);

    /**
     * @brief Whether the object is recorded.
     */
    [[nodiscard]] bool hasObject(const RS_WorldCharacterizationName &name) const;

    /**
     * @brief Returns the object's gid, RS_NULL_GID when it is not recorded.
     */
    [[nodiscard]] RGid findObjectGID(const RS_WorldCharacterizationName &name) const;

    /**
     * @brief Returns the name of the object of the kind with the gid, empty when there is none.
     */
    [[nodiscard]] std::string findObjectName(RSE_WorldRSCType type, RGid gid) const;

    /**
     * @brief Returns the user holding the object, empty when nobody is.
     */
    [[nodiscard]] std::string findObjectOwner(const RS_WorldCharacterizationName &name) const;

    /**
     * @brief Returns everything a user holds, one list per kind.
     */
    [[nodiscard]] RS_WorldCharacterizationNames findObjectsOwnedBy(
        const std::string &user_name
    ) const;

    /**
     * @brief Whether the entity is frozen; false when it is not recorded.
     */
    [[nodiscard]] bool isObjectFrozen(const RS_WorldCharacterizationName &name) const;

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
        RGid gid = RS_NULL_GID;
        bool is_frozen = false;
    };

    static constexpr RSize _rsc_type_num = RSE_WORLD_RSC_CONTROLLER + 1;

    /// Guards every table.
    mutable std::mutex _table_mutex;

    /// Users the database admits, as the world characterized them.
    rsc::RSC_SimulationUserAuthenticationConstant _authentication;

    /// The world's name and its simulation settings as last set.
    std::string _world_name;
    rsc::RSC_Simulation _simulation;

    /// Every recorded object, keyed by name.
    std::map<RS_WorldCharacterizationName, ObjectRow> _objects;

    /// Each kind's gids to the name holding them.
    std::array<std::unordered_map<RGid, std::string>, _rsc_type_num> _gid_to_characterization_names;

    /// Each object to the names it is built on.
    std::map<RS_WorldCharacterizationName, std::set<RS_WorldCharacterizationName>> _dependencies;

    /// Each object to the names built on it.
    std::map<RS_WorldCharacterizationName, std::set<RS_WorldCharacterizationName>> _dependents;

    /**
     * @brief Put the name in the list of its kind.
     */
    static void
    _addName(RS_WorldCharacterizationNames &names, const RS_WorldCharacterizationName &name);
};

}  // namespace rise

#endif  // RS_WORLD_SUPERVISOR_DATABASE_H
