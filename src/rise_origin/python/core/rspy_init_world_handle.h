// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RSPY_INIT_WORLD_HANDLE_H
#define RSPY_INIT_WORLD_HANDLE_H

#include "common/rspy_common.h"

/*****************************************************************
 * World handle wrapper.
 *****************************************************************/
/// The one task type Python sees, whatever the call produces.
using RSPY_WorldTask = RS_WorldTask<>;

class RSPY_WorldHandle {
   public:
    std::shared_ptr<RS_WorldHandle> handle;

    explicit RSPY_WorldHandle(std::shared_ptr<RS_WorldHandle> handle) : handle(std::move(handle)) {}

    // Handle
    [[nodiscard]] bool is_local() const { return handle->isLocal(); }
    [[nodiscard]] bool is_valid() const { return handle->isValid(); }

    // World info
    [[nodiscard]] std::string name() const { return handle->name(); }
    [[nodiscard]] std::string get_info(const std::string &info_name) const {
        return handle->getInfo(info_name);
    }

    // State
    [[nodiscard]] bool is_pending() const { return handle->isPending(); }
    [[nodiscard]] bool is_running() const { return handle->isRunning(); }
    [[nodiscard]] bool is_paused() const { return handle->isPaused(); }
    [[nodiscard]] bool is_end() const { return handle->isEnd(); }
    RSPY_WorldTask pause() const { return RSPY_WorldTask(handle->pause()); }
    RSPY_WorldTask resume() const { return RSPY_WorldTask(handle->resume()); }
    RSPY_WorldTask terminate() const { return RSPY_WorldTask(handle->terminate()); }
    [[nodiscard]] RSE_WorldStatus get_status() const { return handle->getStatus(); }
    bool wait_for_running() const { return handle->waitForRunning(); }
    bool wait_for_end() const { return handle->waitForEnd(); }
    [[nodiscard]] RSE_WorldStatus wait_for_status_change(RSE_WorldStatus last_status) const {
        return handle->waitForStatusChange(last_status);
    }

    // Messages
    [[nodiscard]] RBigIndex get_newest_message_index() const {
        return handle->getNewestMessageIndex();
    }
    [[nodiscard]] RBigIndex get_oldest_message_index() const {
        return handle->getOldestMessageIndex();
    }
    [[nodiscard]] std::vector<RS_WorldMessage> get_messages_matching(
        RSize max_count = RS_MAX_SIZE,
        RBigIndex oldest_index = 0,
        RBigIndex newest_index = RS_NULL_BIG_INDEX,
        RSE_WorldMessageLevel level = RSE_WORLD_MESSAGE_INFO
    ) const {
        return handle->getMessagesMatching(max_count, oldest_index, newest_index, level);
    }
    RS_WorldMessage wait_for_message(RSE_WorldMessageLevel level = RSE_WORLD_MESSAGE_INFO) const {
        return handle->waitForMessage(level);
    }
    [[nodiscard]] RSize get_message_buffer_size() const { return handle->getMessageBufferSize(); }
    void set_message_buffer_size(RSize max_messages) const {
        handle->setMessageBufferSize(max_messages);
    }

    // Modification transactions
    void begin_modification_transaction() const { handle->beginModificationTransaction(); }
    void end_modification_transaction() const { handle->endModificationTransaction(); }

    // Whole world
    RSPY_WorldTask get_world() const { return RSPY_WorldTask(handle->getWorld()); }
    RSPY_WorldTask get_world_characterization_names() const {
        return RSPY_WorldTask(handle->getWorldCharacterizationNames());
    }
    RSPY_WorldTask get_modifiable_characterization_names() const {
        return RSPY_WorldTask(handle->getModifiableCharacterizationNames());
    }
    RSPY_WorldTask get_owned_characterization_names() const {
        return RSPY_WorldTask(handle->getOwnedCharacterizationNames());
    }
    RSPY_WorldTask find_direct_dependencies(const RS_WorldCharacterizationName &name) const {
        return RSPY_WorldTask(handle->findDirectDependencies(name));
    }
    RSPY_WorldTask find_direct_dependents(const RS_WorldCharacterizationName &name) const {
        return RSPY_WorldTask(handle->findDirectDependents(name));
    }
    RSPY_WorldTask remove_with_dependents(const RS_WorldCharacterizationName &name) const {
        return RSPY_WorldTask(handle->removeWithDependents(name));
    }
    RSPY_WorldTask set_simulation(const rsc::RSC_Simulation &simulation) const {
        return RSPY_WorldTask(handle->setSimulation(simulation));
    }

    // Resource
    RSPY_WorldTask add_resource(const rsc::RSC_ResourceVariant &resource) const {
        return RSPY_WorldTask(handle->addResource(resource));
    }
    RSPY_WorldTask remove_resource(const std::string &name) const {
        return RSPY_WorldTask(handle->removeResource(name));
    }
    RSPY_WorldTask find_resource(const std::string &name) const {
        return RSPY_WorldTask(handle->findResource(name));
    }
    RSPY_WorldTask find_resource_gid(const std::string &name) const {
        return RSPY_WorldTask(handle->findResourceGID(name));
    }
    RSPY_WorldTask find_resource_name(RGid gid) const {
        return RSPY_WorldTask(handle->findResourceName(gid));
    }

    // Essence
    RSPY_WorldTask add_essence(const rsc::RSC_EssenceVariant &essence) const {
        return RSPY_WorldTask(handle->addEssence(essence));
    }
    RSPY_WorldTask
    update_essence(const std::string &name, const rsc::RSC_EssenceVariant &essence) const {
        return RSPY_WorldTask(handle->updateEssence(name, essence));
    }
    RSPY_WorldTask remove_essence(const std::string &name) const {
        return RSPY_WorldTask(handle->removeEssence(name));
    }
    RSPY_WorldTask find_essence(const std::string &name) const {
        return RSPY_WorldTask(handle->findEssence(name));
    }
    RSPY_WorldTask find_essence_gid(const std::string &name) const {
        return RSPY_WorldTask(handle->findEssenceGID(name));
    }
    RSPY_WorldTask find_essence_name(RGid gid) const {
        return RSPY_WorldTask(handle->findEssenceName(gid));
    }

    // Entity
    RSPY_WorldTask add_entity(const rsc::RSC_EntityVariant &entity) const {
        return RSPY_WorldTask(handle->addEntity(entity));
    }
    RSPY_WorldTask remove_entity(const std::string &name) const {
        return RSPY_WorldTask(handle->removeEntity(name));
    }
    RSPY_WorldTask freeze_entity(const std::string &name) const {
        return RSPY_WorldTask(handle->freezeEntity(name));
    }
    RSPY_WorldTask unfreeze_entity(const std::string &name) const {
        return RSPY_WorldTask(handle->unfreezeEntity(name));
    }
    RSPY_WorldTask is_entity_frozen(const std::string &name) const {
        return RSPY_WorldTask(handle->isEntityFrozen(name));
    }
    RSPY_WorldTask find_entity(const std::string &name) const {
        return RSPY_WorldTask(handle->findEntity(name));
    }
    RSPY_WorldTask find_entity_gid(const std::string &name) const {
        return RSPY_WorldTask(handle->findEntityGID(name));
    }
    RSPY_WorldTask find_entity_name(RGid gid) const {
        return RSPY_WorldTask(handle->findEntityName(gid));
    }

    // Record
    RSPY_WorldTask add_record(const rsc::RSC_RecordVariant &record) const {
        return RSPY_WorldTask(handle->addRecord(record));
    }
    RSPY_WorldTask remove_record(const std::string &name) const {
        return RSPY_WorldTask(handle->removeRecord(name));
    }
    RSPY_WorldTask find_record(const std::string &name) const {
        return RSPY_WorldTask(handle->findRecord(name));
    }
    RSPY_WorldTask find_record_gid(const std::string &name) const {
        return RSPY_WorldTask(handle->findRecordGID(name));
    }
    RSPY_WorldTask find_record_name(RGid gid) const {
        return RSPY_WorldTask(handle->findRecordName(gid));
    }

    // Signal
    RSPY_WorldTask add_signal(const rsc::RSC_SignalVariant &signal) const {
        return RSPY_WorldTask(handle->addSignal(signal));
    }
    RSPY_WorldTask remove_signal(const std::string &name) const {
        return RSPY_WorldTask(handle->removeSignal(name));
    }
    RSPY_WorldTask find_signal(const std::string &name) const {
        return RSPY_WorldTask(handle->findSignal(name));
    }
    RSPY_WorldTask find_signal_gid(const std::string &name) const {
        return RSPY_WorldTask(handle->findSignalGID(name));
    }
    RSPY_WorldTask find_signal_name(RGid gid) const {
        return RSPY_WorldTask(handle->findSignalName(gid));
    }

    // Recorder
    RSPY_WorldTask add_recorder(const rsc::RSC_RecorderVariant &recorder) const {
        return RSPY_WorldTask(handle->addRecorder(recorder));
    }
    RSPY_WorldTask remove_recorder(const std::string &name) const {
        return RSPY_WorldTask(handle->removeRecorder(name));
    }
    RSPY_WorldTask find_recorder(const std::string &name) const {
        return RSPY_WorldTask(handle->findRecorder(name));
    }
    RSPY_WorldTask find_recorder_gid(const std::string &name) const {
        return RSPY_WorldTask(handle->findRecorderGID(name));
    }
    RSPY_WorldTask find_recorder_name(RGid gid) const {
        return RSPY_WorldTask(handle->findRecorderName(gid));
    }

    // Controller
    RSPY_WorldTask add_controller(const rsc::RSC_ControllerVariant &controller) const {
        return RSPY_WorldTask(handle->addController(controller));
    }
    RSPY_WorldTask remove_controller(const std::string &name) const {
        return RSPY_WorldTask(handle->removeController(name));
    }
    RSPY_WorldTask find_controller(const std::string &name) const {
        return RSPY_WorldTask(handle->findController(name));
    }
    RSPY_WorldTask find_controller_gid(const std::string &name) const {
        return RSPY_WorldTask(handle->findControllerGID(name));
    }
    RSPY_WorldTask find_controller_name(RGid gid) const {
        return RSPY_WorldTask(handle->findControllerName(gid));
    }
};

/// Bind world messages, tasks, and the world handle.
void initRSPYWorldHandle(nb::module_ &m);

#endif  // RSPY_INIT_WORLD_HANDLE_H
