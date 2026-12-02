// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_FORWARD_HANDLE_H
#define RS_WORLD_FORWARD_HANDLE_H

#include <memory>
#include <string>
#include <type_traits>
#include <utility>

#include "rise_origin/core/rs_world_handle.h"

namespace rise {

/**
 * @brief A handle that passes every call down to the handle below it.
 * @details It holds no policy of its own, so a subclass overrides only the calls it acts on and
 * inherits the rest unchanged.
 */
class RS_WorldForwardHandle : public RS_WorldHandle {
   public:
    explicit RS_WorldForwardHandle(std::shared_ptr<RS_WorldHandle> raw);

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

   protected:
    /// Whether a characterization type carries a name member.
    template <typename, typename = void>
    struct HasName : std::false_type {};
    template <typename T>
    struct HasName<T, std::void_t<decltype(std::declval<const T &>().name)>> : std::true_type {};

    /// The handle below this one.
    std::shared_ptr<RS_WorldHandle> _raw;

    /**
     * @brief Returns the name a characterization variant carries, empty when it carries none.
     */
    template <typename Variant>
    static std::string _nameOf(const Variant &variant) {
        return variant.visit([](const auto &held) -> std::string {
            using Held = std::decay_t<decltype(held)>;
            if constexpr (HasName<Held>::value) {
                return held.name;
            } else {
                return {};
            }
        });
    }
};

}  // namespace rise

#endif  // RS_WORLD_FORWARD_HANDLE_H
