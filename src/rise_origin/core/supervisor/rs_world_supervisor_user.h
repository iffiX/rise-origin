// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_SUPERVISOR_USER_H
#define RS_WORLD_SUPERVISOR_USER_H

#include <memory>
#include <string>

#include "rise_origin/core/rs_world_def.h"
#include "rise_origin/core/rs_world_handle.h"
#include "rise_origin/core/common/rs_world_message_log.h"
#include "rise_origin/rsc/rsc_world.h"
#include "rise_origin/utils/data/rs_any.h"
#include "rise_origin/utils/rs_def.h"
#include "rs_world_supervisor_transaction.h"

namespace rise {

class RS_WorldSupervisor;

/**
 * @brief What a user may do to the world as a whole.
 */
RS_ENUM(
    RSE_WorldSupervisorControlType,
    RIndex,
    (RSE_WORLD_SUPERVISOR_CONTROL_PAUSE, 0),
    (RSE_WORLD_SUPERVISOR_CONTROL_RESUME, 1),
    (RSE_WORLD_SUPERVISOR_CONTROL_TERMINATE, 2)
)

/**
 * @brief Which names a user asks for: every name, the names it may modify, or the names it holds.
 */
RS_ENUM(
    RSE_WorldSupervisorNameScope,
    RIndex,
    (RSE_WORLD_SUPERVISOR_NAME_SCOPE_WORLD, 0),
    (RSE_WORLD_SUPERVISOR_NAME_SCOPE_MODIFIABLE, 1),
    (RSE_WORLD_SUPERVISOR_NAME_SCOPE_OWNED, 2)
)

/**
 * @brief One admitted user: who it is, and every call it may make, each run by the supervisor
 *        under the user's name.
 * @details Made only by the supervisor, one live user per name. It holds nothing of the world,
 * so the supervisor behind it can be a remote one without the user changing.
 */
class RS_WorldSupervisorUser {
   public:
    RS_WorldSupervisorUser(
        std::shared_ptr<RS_WorldSupervisor> supervisor,
        std::string user_name,
        RSE_WorldUserType user_type
    );

    RS_WorldSupervisorUser(const RS_WorldSupervisorUser &) = delete;
    RS_WorldSupervisorUser &operator=(const RS_WorldSupervisorUser &) = delete;

    /*****************************************************************
     * Identity
     *****************************************************************/
    [[nodiscard]] const std::string &getUserName() const;
    [[nodiscard]] RSE_WorldUserType getUserType() const;
    [[nodiscard]] bool isAdministrator() const;
    std::string getWorldName();

    /*****************************************************************
     * Info
     *****************************************************************/
    /**
     * @brief Returns the named piece of kernel information, empty when the world is not live.
     */
    std::string getWorldInfo(const std::string &info_name);

    /*****************************************************************
     * State
     *****************************************************************/
    RSE_WorldStatus getWorldStatus();

    /**
     * @brief Block until the status differs from last_status or the world ends, then return it.
     */
    RSE_WorldStatus waitForWorldStatusChange(RSE_WorldStatus last_status);

    /**
     * @brief Pause, resume or terminate the world.
     * @throws RS_InvalidAccessException when the user is not an administrator.
     */
    void controlWorld(RSE_WorldSupervisorControlType control_type);

    /*****************************************************************
     * Messages
     *****************************************************************/
    RS_WorldMessageLog &getMessageLog();

    /*****************************************************************
     * Modification transactions
     *****************************************************************/
    /**
     * @brief Hand a transaction to the supervisor as this user. Every task it owes is answered
     *        once the transaction is finished, never before.
     */
    void submitTransaction(RS_WorldSupervisorTransaction transaction);

    /*****************************************************************
     * Root
     *****************************************************************/
    /**
     * @brief Snapshot the world as a characterization, its recorders and controllers among them.
     * @throws RS_InvalidAccessException when the user is not an administrator.
     */
    rsc::RSC_World getWorldRSC();

    /**
     * @brief List the names in the scope: every name, the names this user may modify, or the
     *        names it holds.
     */
    RS_WorldCharacterizationNames getCharacterizationNames(RSE_WorldSupervisorNameScope name_scope);

    /**
     * @brief What the named characterization is built on, one level.
     * @throws RS_NotFoundException when no characterization carries the name.
     * @throws RS_InvalidAccessException when the user neither holds the name nor administers.
     */
    std::vector<RS_WorldCharacterizationName> findDirectDependencies(
        const RS_WorldCharacterizationName &characterization_name
    );

    /**
     * @brief What is built on the named characterization, one level.
     * @throws RS_NotFoundException when no characterization carries the name.
     * @throws RS_InvalidAccessException when the user neither holds the name nor administers.
     */
    std::vector<RS_WorldCharacterizationName> findDirectDependents(
        const RS_WorldCharacterizationName &characterization_name
    );

    /**
     * @brief The named characterization and everything built on it, dependents first.
     * @throws RS_NotFoundException when no characterization carries the name.
     * @throws RS_InvalidAccessException when the user neither holds the name nor administers.
     */
    std::vector<RS_WorldCharacterizationName> findRemovalOrder(
        const RS_WorldCharacterizationName &characterization_name
    );

    /*****************************************************************
     * Characterizations
     *****************************************************************/
    /**
     * @brief Returns the characterization variant of the name's kind, empty when the world is not
     *        live.
     * @throws RS_NotFoundException when no characterization carries the name.
     */
    RS_Any findCharacterization(const RS_WorldCharacterizationName &characterization_name);

    /**
     * @brief Returns the global id of the name, RS_NULL_INDEX when absent.
     */
    RIndex findCharacterizationGID(const RS_WorldCharacterizationName &characterization_name);

    /**
     * @brief Returns the name of a global id of the kind, empty when absent.
     */
    std::string findCharacterizationName(RSE_WorldRSCType rsc_type, RIndex gid);

    /**
     * @brief Whether the entity is frozen, false when the world is not live.
     */
    bool isEntityFrozen(const std::string &name);

   private:
    std::shared_ptr<RS_WorldSupervisor> _supervisor;
    std::string _user_name;
    RSE_WorldUserType _user_type = RSE_WORLD_USER_TYPE_REGULAR;
};

}  // namespace rise

#endif  // RS_WORLD_SUPERVISOR_USER_H
