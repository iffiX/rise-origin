// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rs_world_supervisor_user.h"

#include <utility>

#include "rs_world_supervisor.h"

namespace rise {

RS_WorldSupervisorUser::RS_WorldSupervisorUser(
    std::shared_ptr<RS_WorldSupervisor> supervisor,
    std::string user_name,
    RSE_WorldUserType user_type
)
    : _supervisor(std::move(supervisor)), _user_name(std::move(user_name)), _user_type(user_type) {}

/*****************************************************************
 * Identity
 *****************************************************************/
const std::string &RS_WorldSupervisorUser::getUserName() const { return _user_name; }

RSE_WorldUserType RS_WorldSupervisorUser::getUserType() const { return _user_type; }

bool RS_WorldSupervisorUser::isAdministrator() const {
    return _user_type == RSE_WORLD_USER_TYPE_ADMINISTRATOR;
}

std::string RS_WorldSupervisorUser::getWorldName() { return _supervisor->getWorldName(_user_name); }

/*****************************************************************
 * Info
 *****************************************************************/
std::string RS_WorldSupervisorUser::getWorldInfo(const std::string &info_name) {
    return _supervisor->getWorldInfo(_user_name, info_name);
}

/*****************************************************************
 * State
 *****************************************************************/
RSE_WorldStatus RS_WorldSupervisorUser::getWorldStatus() {
    return _supervisor->getWorldStatus(_user_name);
}

RSE_WorldStatus RS_WorldSupervisorUser::waitForWorldStatusChange(RSE_WorldStatus last_status) {
    return _supervisor->waitForWorldStatusChange(_user_name, last_status);
}

void RS_WorldSupervisorUser::controlWorld(RSE_WorldSupervisorControlType control_type) {
    _supervisor->controlWorld(_user_name, control_type);
}

/*****************************************************************
 * Messages
 *****************************************************************/
RS_WorldMessageLog &RS_WorldSupervisorUser::getMessageLog() {
    return _supervisor->getMessageLog(_user_name);
}

/*****************************************************************
 * Modification transactions
 *****************************************************************/
void RS_WorldSupervisorUser::submitTransaction(RS_WorldSupervisorTransaction transaction) {
    _supervisor->submitTransaction(_user_name, std::move(transaction));
}

/*****************************************************************
 * Root
 *****************************************************************/
rsc::RSC_World RS_WorldSupervisorUser::getWorldRSC() {
    return _supervisor->getWorldRSC(_user_name);
}

RS_WorldCharacterizationNames RS_WorldSupervisorUser::getCharacterizationNames(
    RSE_WorldSupervisorNameScope name_scope
) {
    return _supervisor->getCharacterizationNames(_user_name, name_scope);
}

std::vector<RS_WorldCharacterizationName> RS_WorldSupervisorUser::findDirectDependencies(
    const RS_WorldCharacterizationName &characterization_name
) {
    return _supervisor->findDirectDependencies(_user_name, characterization_name);
}

std::vector<RS_WorldCharacterizationName> RS_WorldSupervisorUser::findDirectDependents(
    const RS_WorldCharacterizationName &characterization_name
) {
    return _supervisor->findDirectDependents(_user_name, characterization_name);
}

std::vector<RS_WorldCharacterizationName> RS_WorldSupervisorUser::findRemovalOrder(
    const RS_WorldCharacterizationName &characterization_name
) {
    return _supervisor->findRemovalOrder(_user_name, characterization_name);
}

/*****************************************************************
 * Characterizations
 *****************************************************************/
RS_Any RS_WorldSupervisorUser::findCharacterization(
    const RS_WorldCharacterizationName &characterization_name
) {
    return _supervisor->findCharacterization(_user_name, characterization_name);
}

RIndex RS_WorldSupervisorUser::findCharacterizationGID(
    const RS_WorldCharacterizationName &characterization_name
) {
    return _supervisor->findCharacterizationGID(_user_name, characterization_name);
}

std::string
RS_WorldSupervisorUser::findCharacterizationName(RSE_WorldRSCType rsc_type, RIndex gid) {
    return _supervisor->findCharacterizationName(_user_name, rsc_type, gid);
}

bool RS_WorldSupervisorUser::isEntityFrozen(const std::string &name) {
    return _supervisor->isEntityFrozen(_user_name, name);
}

}  // namespace rise
