// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_USER_DATABASE_H
#define RS_WORLD_USER_DATABASE_H

#include <map>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "rise_origin/rsc/rsc_simulation.h"
#include "rise_origin/utils/rs_def.h"
#include "rise_origin/utils/rs_exception.h"

namespace rise {

/**
 * @brief Type of object a user holds.
 */
RS_ENUM(
    RSE_WorldUserObjectType,
    RIndex,
    (RSE_WORLD_USER_OBJECT_TYPE_RESOURCE, 0),
    (RSE_WORLD_USER_OBJECT_TYPE_ESSENCE, 1),
    (RSE_WORLD_USER_OBJECT_TYPE_ENTITY, 2),
    (RSE_WORLD_USER_OBJECT_TYPE_RECORD, 3),
    (RSE_WORLD_USER_OBJECT_TYPE_SIGNAL, 4),
    (RSE_WORLD_USER_OBJECT_TYPE_RECORDER, 5),
    (RSE_WORLD_USER_OBJECT_TYPE_CONTROLLER, 6)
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

/**
 * @brief Who may connect to a world, and what each of them holds.
 * @details One instance serves one world and outlives every connection to it, so a client that
 * comes back is given what it left behind. The accounts come from one profile: a constant one
 * written into the world today, and a connected one talking to a real database later, each its
 * own constructor.
 */
class RS_WorldUserDatabase {
   public:
    explicit RS_WorldUserDatabase(
        const rsc::RSC_SimulationUserAuthenticationConstant &authentication
    );

    RS_WorldUserDatabase(const RS_WorldUserDatabase &) = delete;
    RS_WorldUserDatabase &operator=(const RS_WorldUserDatabase &) = delete;

    /**
     * @brief Returns the account's type, throwing when the name is unknown or the password is
     *        wrong.
     */
    [[nodiscard]] rsc::RSE_SimulationUserType
    authenticate(const std::string &user_name, const std::string &password) const;

    /**
     * @brief Returns every account the database holds.
     */
    [[nodiscard]] std::vector<std::string> getUserNames() const;

    /**
     * @brief Forgets everything recorded for an account, leaving the account itself.
     */
    void dropUser(const std::string &user_name);

    /**
     * @brief Puts an object in a user's hands.
     */
    void setOwner(
        RSE_WorldUserObjectType type,
        const std::string &object_name,
        const std::string &user_name
    );

    /**
     * @brief Takes an object out of whoever's hands it is in.
     */
    void clearOwner(RSE_WorldUserObjectType type, const std::string &object_name);

    /**
     * @brief Returns the user holding an object, empty when nobody is.
     */
    [[nodiscard]] std::string
    findOwner(RSE_WorldUserObjectType type, const std::string &object_name) const;

    /**
     * @brief Returns everything a user holds, empty when it holds nothing.
     */
    [[nodiscard]] RS_WorldUserOwnership findOwnership(const std::string &user_name) const;

   private:
    /// Guards both directions.
    mutable std::mutex _mutex;

    /// Accounts the database admits, as the world characterized them.
    rsc::RSC_SimulationUserAuthenticationConstant _authentication;

    /// Object to the user holding it.
    std::map<std::pair<RSE_WorldUserObjectType, std::string>, std::string> _owner;

    /// User to everything it holds, so a returning client is seeded in one read.
    std::unordered_map<std::string, RS_WorldUserOwnership> _ownership;

    /**
     * @brief Returns the set of one ownership that holds objects of the given type.
     */
    static std::unordered_set<std::string> &
    _getOwnershipSet(RS_WorldUserOwnership &ownership, RSE_WorldUserObjectType type);
};

}  // namespace rise

#endif  // RS_WORLD_USER_DATABASE_H
