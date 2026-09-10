// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_REMOTE_HANDLE_H
#define RS_WORLD_REMOTE_HANDLE_H

#include <memory>
#include <string>
#include <vector>

#include "rise_origin/core/remote/rs_world_remote_client.h"
#include "rise_origin/core/rs_world_handle.h"
#include "rise_origin/rsc/rs_rsc_archive.h"
#include "rise_origin/utils/data/rs_bytes.h"
#include "rise_origin/utils/rs_def.h"
#include "rise_origin/utils/serialization/rs_fast_serialization.h"

namespace rise {

/**
 * @brief Drives a world running on a remote server, one call at a time over its client.
 */
class RS_WorldRemoteHandle : public RS_WorldHandle {
   public:
    explicit RS_WorldRemoteHandle(std::shared_ptr<RS_WorldRemoteClient> client);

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
    RS_WorldTask
    updateEssence(const std::string &name, const rsc::RSC_EssenceVariant &essence) override;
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
    /// Connection every call travels over.
    std::shared_ptr<RS_WorldRemoteClient> _client;

    /**
     * @brief Calls one method that takes nothing, and returns its result bytes.
     */
    RS_Bytes _call(const std::string &method);

    /**
     * @brief Calls one method with its argument, and returns its result bytes.
     */
    template <typename Argument>
    RS_Bytes _call(const std::string &method, Argument &argument) {
        RS_WorldRemoteHandleRequest request;
        request.method = method;
        RS_FastSerializer serializer{RS_FastSerializationContainer(request.argument)};
        serializer("argument", argument);
        return _call(request);
    }

    /**
     * @brief Calls one command that takes nothing, and returns the task that finishes with it.
     */
    RS_WorldTask _callTask(const std::string &method);

    /**
     * @brief Calls one command with its argument, and returns the task that finishes with it.
     */
    template <typename Argument>
    RS_WorldTask _callTask(const std::string &method, Argument &argument) {
        RS_WorldRemoteHandleRequest request;
        request.method = method;
        RS_FastSerializer serializer{RS_FastSerializationContainer(request.argument)};
        serializer("argument", argument);
        return _client->callHandleTask(request);
    }

    /**
     * @brief Sends one call and returns its result bytes.
     */
    RS_Bytes _call(const RS_WorldRemoteHandleRequest &request);

    /**
     * @brief Calls one command that adds a characterization.
     */
    template <typename Variant>
    RS_WorldTask _callAddTask(const std::string &method, const Variant &variant) {
        RS_WorldRemoteHandleRSCArgument argument;
        argument.rsc = rsc::RS_RSCArchive::toBytesVariant(variant);
        return _callTask(method, argument);
    }

    /**
     * @brief Calls one method that finds a characterization by name.
     */
    template <typename Variant>
    Variant _callFind(const std::string &method, const std::string &name) {
        RS_WorldRemoteHandleNameArgument argument;
        argument.name = name;
        RS_WorldRemoteHandleRSCResult result =
            _getResult<RS_WorldRemoteHandleRSCResult>(_call(method, argument));
        Variant variant;
        rsc::RS_RSCArchive::fromBytesVariant(result.rsc.toView(), variant);
        return variant;
    }

    /**
     * @brief Reads a result out of its bytes.
     */
    template <typename Result>
    static Result _getResult(const RS_Bytes &bytes) {
        Result result;
        RS_FastDeserializer deserializer;
        deserializer.setData(bytes.toView());
        deserializer("result", result);
        return result;
    }

    /**
     * @brief Throws what the handle threw on the server.
     * @throws The kind the answer names, or RS_CommunicationException when it names none, which is
     *         what a connection that failed leaves behind.
     */
    static void _rethrowHandleException(
        const std::string &method,
        const RS_WorldRemoteHandleResponse &response
    );
};

}  // namespace rise

#endif  // RS_WORLD_REMOTE_HANDLE_H
