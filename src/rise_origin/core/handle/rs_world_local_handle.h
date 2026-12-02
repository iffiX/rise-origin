// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_LOCAL_HANDLE_H
#define RS_WORLD_LOCAL_HANDLE_H

#include <memory>
#include <string>
#include <vector>

#include "rise_origin/core/common/rs_world_message_log.h"
#include "rise_origin/core/common/rs_world_status_receiver.h"
#include "rise_origin/core/rs_world_handle.h"
#include "rise_origin/core/supervisor/rs_world_supervisor.h"

namespace rise {

class RS_WorldLocalServer;

/**
 * @brief The world as the local user sees it. Every call that reaches the world runs on the local
 *        server.
 * @details The handle shares the status receiver and the message log with the server and holds
 * the server weakly, so the status, the info and the messages stay readable once the engine has
 * let the server go. The receiver counts every call inside the server, and the server's stop
 * waits for that count to reach zero.
 */
class RS_WorldLocalHandle : public RS_WorldHandle {
   public:
    RS_WorldLocalHandle(
        std::weak_ptr<RS_WorldLocalServer> server,
        std::shared_ptr<RS_WorldStatusReceiver> status_receiver,
        std::shared_ptr<RS_WorldMessageLog> message_log,
        std::string world_name
    );

    // Handle.
    bool isLocal() override;
    bool isValid() override;

    // World info.
    std::string name() override;
    std::string getInfo(const std::string &info_name) override;

    // State.
    bool isPending() override;
    bool isRunning() override;
    bool isPaused() override;
    bool isEnd() override;
    RS_WorldTask<void> pause() override;
    RS_WorldTask<void> resume() override;
    RS_WorldTask<void> terminate() override;
    RSE_WorldStatus getStatus() override;
    bool waitForRunning() override;
    bool waitForEnd() override;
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

    // Whole world.
    RS_WorldTask<rsc::RSC_World> getWorld() override;
    RS_WorldTask<RS_WorldCharacterizationNames> getWorldCharacterizationNames() override;
    RS_WorldTask<RS_WorldCharacterizationNames> getModifiableCharacterizationNames() override;
    RS_WorldTask<RS_WorldCharacterizationNames> getOwnedCharacterizationNames() override;
    RS_WorldTask<std::vector<RS_WorldCharacterizationName>> findDirectDependencies(
        const RS_WorldCharacterizationName &name
    ) override;
    RS_WorldTask<std::vector<RS_WorldCharacterizationName>> findDirectDependents(
        const RS_WorldCharacterizationName &name
    ) override;
    RS_WorldTask<void> removeWithDependents(const RS_WorldCharacterizationName &name) override;
    RS_WorldTask<void> setSimulation(const rsc::RSC_Simulation &simulation) override;

    // Resource.
    RS_WorldTask<RGid> addResource(const rsc::RSC_ResourceVariant &resource) override;
    RS_WorldTask<void> removeResource(const std::string &name) override;
    RS_WorldTask<rsc::RSC_ResourceVariant> findResource(const std::string &name) override;
    RS_WorldTask<RGid> findResourceGID(const std::string &name) override;
    RS_WorldTask<std::string> findResourceName(RGid gid) override;

    // Essence.
    RS_WorldTask<RGid> addEssence(const rsc::RSC_EssenceVariant &essence) override;
    RS_WorldTask<RGid>
    updateEssence(const std::string &name, const rsc::RSC_EssenceVariant &essence) override;
    RS_WorldTask<void> removeEssence(const std::string &name) override;
    RS_WorldTask<rsc::RSC_EssenceVariant> findEssence(const std::string &name) override;
    RS_WorldTask<RGid> findEssenceGID(const std::string &name) override;
    RS_WorldTask<std::string> findEssenceName(RGid gid) override;

    // Entity.
    RS_WorldTask<RGid> addEntity(const rsc::RSC_EntityVariant &entity) override;
    RS_WorldTask<void> removeEntity(const std::string &name) override;
    RS_WorldTask<void> freezeEntity(const std::string &name) override;
    RS_WorldTask<void> unfreezeEntity(const std::string &name) override;
    RS_WorldTask<bool> isEntityFrozen(const std::string &name) override;
    RS_WorldTask<rsc::RSC_EntityVariant> findEntity(const std::string &name) override;
    RS_WorldTask<RGid> findEntityGID(const std::string &name) override;
    RS_WorldTask<std::string> findEntityName(RGid gid) override;

    // Record.
    RS_WorldTask<RGid> addRecord(const rsc::RSC_RecordVariant &record) override;
    RS_WorldTask<void> removeRecord(const std::string &name) override;
    RS_WorldTask<rsc::RSC_RecordVariant> findRecord(const std::string &name) override;
    RS_WorldTask<RGid> findRecordGID(const std::string &name) override;
    RS_WorldTask<std::string> findRecordName(RGid gid) override;

    // Signal.
    RS_WorldTask<RGid> addSignal(const rsc::RSC_SignalVariant &signal) override;
    RS_WorldTask<void> removeSignal(const std::string &name) override;
    RS_WorldTask<rsc::RSC_SignalVariant> findSignal(const std::string &name) override;
    RS_WorldTask<RGid> findSignalGID(const std::string &name) override;
    RS_WorldTask<std::string> findSignalName(RGid gid) override;

    // Recorder.
    RS_WorldTask<RGid> addRecorder(const rsc::RSC_RecorderVariant &recorder) override;
    RS_WorldTask<void> removeRecorder(const std::string &name) override;
    RS_WorldTask<rsc::RSC_RecorderVariant> findRecorder(const std::string &name) override;
    RS_WorldTask<RGid> findRecorderGID(const std::string &name) override;
    RS_WorldTask<std::string> findRecorderName(RGid gid) override;

    // Controller.
    RS_WorldTask<RGid> addController(const rsc::RSC_ControllerVariant &controller) override;
    RS_WorldTask<void> removeController(const std::string &name) override;
    RS_WorldTask<rsc::RSC_ControllerVariant> findController(const std::string &name) override;
    RS_WorldTask<RGid> findControllerGID(const std::string &name) override;
    RS_WorldTask<std::string> findControllerName(RGid gid) override;

   private:
    /**
     * @brief The server for one call, counted as inside the server until it is destroyed.
     */
    class ServerCall {
       public:
        ServerCall(
            std::shared_ptr<RS_WorldLocalServer> server,
            std::shared_ptr<RS_WorldStatusReceiver> status_receiver
        );
        ServerCall(const ServerCall &) = delete;
        ServerCall &operator=(const ServerCall &) = delete;
        ~ServerCall();

        RS_WorldLocalServer *operator->() const;

       private:
        std::shared_ptr<RS_WorldLocalServer> _server;
        std::shared_ptr<RS_WorldStatusReceiver> _status_receiver;
    };

    std::weak_ptr<RS_WorldLocalServer> _server;

    /// The world's status and info as the server last delivered them.
    std::shared_ptr<RS_WorldStatusReceiver> _status_receiver;

    /// The local user's copy of the world's messages.
    std::shared_ptr<RS_WorldMessageLog> _message_log;

    /// Name of the world.
    std::string _world_name;

    /**
     * @brief The server, for one call, which the status receiver counts until the call leaves.
     * @throws RS_ClosedException when the handle is no longer valid.
     */
    ServerCall _lockServer();

    /**
     * @brief Pause, resume or terminate the world, and return the finished task.
     */
    RS_WorldTask<void> _controlWorld(RSE_WorldSupervisorControlType control_type);

    /**
     * @brief Find the characterization of a name, and return the result or the refusal.
     */
    RS_WorldTaskData _findCharacterization(const RS_WorldCharacterizationName &name);

    /**
     * @brief Find the gid of a name, and return the result or the refusal.
     */
    RS_WorldTaskData _findCharacterizationGID(const RS_WorldCharacterizationName &name);

    /**
     * @brief Find the name of a gid of the kind, and return the result or the refusal.
     */
    RS_WorldTaskData _findCharacterizationName(RSE_WorldRSCType rsc_type, RGid gid);
};

}  // namespace rise

#endif  // RS_WORLD_LOCAL_HANDLE_H
