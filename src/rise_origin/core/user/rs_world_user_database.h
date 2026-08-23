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
#include "rs_world_user_data.h"

namespace rise {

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
     * @brief Returns the account's type.
     * @throws RS_InvalidAccessException when the name is unknown or the password is wrong.
     */
    [[nodiscard]] RSE_WorldUserType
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
     * @brief Set ownership of a characterization.
     */
    void setOwner(
        RSE_WorldUserRSCType type,
        const std::string &rsc_name,
        const std::string &user_name
    );

    /**
     * @brief Remove user's ownership of a characterization.
     */
    void clearOwner(RSE_WorldUserRSCType type, const std::string &rsc_name);

    /**
     * @brief Returns the user owning a characterization, empty when nobody is.
     */
    [[nodiscard]] std::string
    findOwner(RSE_WorldUserRSCType type, const std::string &rsc_name) const;

    /**
     * @brief Returns everything a user owns, empty when it owns nothing.
     */
    [[nodiscard]] RS_WorldUserOwnership findOwnership(const std::string &user_name) const;

   private:
    /// Guards both directions.
    mutable std::mutex _mutex;

    /// Accounts the database admits, as the world characterized them.
    rsc::RSC_SimulationUserAuthenticationConstant _authentication;

    /// Characterization to the user owning it.
    std::map<std::pair<RSE_WorldUserRSCType, std::string>, std::string> _owner;

    /// User to everything it owns, so a returning client is seeded in one read.
    std::unordered_map<std::string, RS_WorldUserOwnership> _ownership;

    /**
     * @brief Returns the set of one ownership of the given characterization kind.
     */
    static std::unordered_set<std::string> &
    _getOwnershipSet(RS_WorldUserOwnership &ownership, RSE_WorldUserRSCType type);
};

}  // namespace rise

#endif  // RS_WORLD_USER_DATABASE_H
