// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_USER_HANDLE_H
#define RS_WORLD_USER_HANDLE_H

#include <memory>
#include <mutex>
#include <string>

#include "rise_origin/core/rs_world_handle.h"
#include "rise_origin/core/supervisor/rs_world_supervisor_transaction.h"
#include "rise_origin/core/supervisor/rs_world_supervisor_user.h"

namespace rise {

/**
 * @brief The world as one user sees it. Every call goes to the user's door into the supervisor.
 * @details A modification transaction is assembled here and handed to the supervisor whole at
 * its end; a modification outside one is a transaction of its own. The handle's own mutex keeps
 * one thread's begin to end together, so another thread's modification waits for the end.
 */
class RS_WorldUserHandle : public RS_WorldHandle {
   public:
    explicit RS_WorldUserHandle(std::shared_ptr<RS_WorldSupervisorUser> user);

    // Identity.
    std::string name() override;

    // Info.
    std::string getInfo(const std::string &info_name) override;
    bool isLocal() override;

    // State.
    bool isPending() override;
    bool isRunning() override;
    bool isPaused() override;
    bool isEnd() override;
    void pause() override;
    void resume() override;
    void terminate() override;
    RSE_WorldStatus getStatus() override;
    bool waitForRunning() override;
    void waitForEnd() override;
    RSE_WorldStatus waitForStatusChange(RSE_WorldStatus last_status) override;

    // Messages.
    RBigIndex getNewestMessageIndex() override;
    RBigIndex getOldestMessageIndex() override;
    std::vector<RS_WorldMessage> getMessagesMatching(
        RSize max_count = RS_MAX_SIZE,
        RBigIndex oldest_index = 0,
        RBigIndex newest_index = RS_NULL_BIG_INDEX,
        RSE_WorldMessageLevel level = RSE_WORLD_MESSAGE_INFO
    ) override;
    RS_WorldMessage waitForMessage(RSE_WorldMessageLevel level = RSE_WORLD_MESSAGE_INFO) override;
    RSize getMessageBufferSize() override;
    void setMessageBufferSize(RSize max_messages) override;

    // Modification transactions.
    void beginModificationTransaction() override;
    void endModificationTransaction() override;

    // Root.
    rsc::RSC_World getWorld() override;
    RS_WorldCharacterizationNames getWorldCharacterizationNames() override;
    RS_WorldCharacterizationNames getModifiableCharacterizationNames() override;
    RS_WorldCharacterizationNames getOwnedCharacterizationNames() override;
    std::vector<RS_WorldCharacterizationName> findDirectDependencies(
        const RS_WorldCharacterizationName &name
    ) override;
    std::vector<RS_WorldCharacterizationName> findDirectDependents(
        const RS_WorldCharacterizationName &name
    ) override;
    RS_WorldTask removeWithDependents(const RS_WorldCharacterizationName &name) override;
    RS_WorldTask setSimulation(const rsc::RSC_Simulation &simulation) override;

    // Resource.
    RS_WorldTask addResource(const rsc::RSC_ResourceVariant &resource) override;
    RS_WorldTask removeResource(const std::string &name) override;
    rsc::RSC_ResourceVariant findResource(const std::string &name) override;
    RIndex findResourceGID(const std::string &name) override;
    std::string findResourceName(RIndex gid) override;

    // Essence.
    RS_WorldTask addEssence(const rsc::RSC_EssenceVariant &essence) override;
    RS_WorldTask updateEssence(const std::string &name, const rsc::RSC_EssenceVariant &essence)
        override;
    RS_WorldTask removeEssence(const std::string &name) override;
    rsc::RSC_EssenceVariant findEssence(const std::string &name) override;
    RIndex findEssenceGID(const std::string &name) override;
    std::string findEssenceName(RIndex gid) override;

    // Entity.
    RS_WorldTask addEntity(const rsc::RSC_EntityVariant &entity) override;
    RS_WorldTask removeEntity(const std::string &name) override;
    RS_WorldTask freezeEntity(const std::string &name) override;
    RS_WorldTask unfreezeEntity(const std::string &name) override;
    bool isEntityFrozen(const std::string &name) override;
    rsc::RSC_EntityVariant findEntity(const std::string &name) override;
    RIndex findEntityGID(const std::string &name) override;
    std::string findEntityName(RIndex gid) override;

    // Record.
    RS_WorldTask addRecord(const rsc::RSC_RecordVariant &record) override;
    RS_WorldTask removeRecord(const std::string &name) override;
    rsc::RSC_RecordVariant findRecord(const std::string &name) override;
    RIndex findRecordGID(const std::string &name) override;
    std::string findRecordName(RIndex gid) override;

    // Signal.
    RS_WorldTask addSignal(const rsc::RSC_SignalVariant &signal) override;
    RS_WorldTask removeSignal(const std::string &name) override;
    rsc::RSC_SignalVariant findSignal(const std::string &name) override;
    RIndex findSignalGID(const std::string &name) override;
    std::string findSignalName(RIndex gid) override;

    // Recorder.
    RS_WorldTask addRecorder(const rsc::RSC_RecorderVariant &recorder) override;
    RS_WorldTask removeRecorder(const std::string &name) override;
    rsc::RSC_RecorderVariant findRecorder(const std::string &name) override;
    RIndex findRecorderGID(const std::string &name) override;
    std::string findRecorderName(RIndex gid) override;

    // Controller.
    RS_WorldTask addController(const rsc::RSC_ControllerVariant &controller) override;
    RS_WorldTask removeController(const std::string &name) override;
    rsc::RSC_ControllerVariant findController(const std::string &name) override;
    RIndex findControllerGID(const std::string &name) override;
    std::string findControllerName(RIndex gid) override;

   private:
    std::shared_ptr<RS_WorldSupervisorUser> _user;

    /// Transaction between beginModificationTransaction() and endModificationTransaction().
    std::unique_ptr<RS_WorldSupervisorTransaction> _open_transaction;

    /// Held from begin to end, and by every modification, so a transaction is one thread's.
    std::recursive_mutex _open_transaction_mutex;

    /**
     * @brief Append the command to the open transaction, or submit it as a transaction of its
     *        own, and return its task.
     */
    RS_WorldTask _queueCommand(RSE_WorldCommandType type, RS_Any argument);

    /**
     * @brief The command that removes a characterization of the kind.
     */
    static RSE_WorldCommandType _getRemoveCommandType(RSE_WorldRSCType type);
};

}  // namespace rise

#endif  // RS_WORLD_USER_HANDLE_H
