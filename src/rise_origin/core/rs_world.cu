// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include <chrono>
#include <filesystem>

#include "kernel/rs_kernel_manager.h"
#include "rise_origin/core/recorder/rs_world_hdf5_recorder.h"
#include "rise_origin/utils/rs_exception.h"
#include "rs_world.h"

namespace fs = std::filesystem;

namespace rise {

/*****************************************************************
 * State
 *****************************************************************/
std::pair<RSE_WorldStatus, std::string> RS_World::getStatusAndStatusInfo() {
    std::lock_guard lock(status_mutex);
    return std::make_pair(status, status_info);
}

void RS_World::setStatusAndStatusInfo(
    RSE_WorldStatus new_status,
    const std::string &new_status_info
) {
    {
        std::lock_guard lock(status_mutex);
        status = new_status;
        status_info = new_status_info;
        status_cv.notify_all();
    }
    if (isWorldEnd(new_status)) {
        std::lock_guard lock(message_mutex);
        is_message_log_closed = true;
        message_cv.notify_all();
    }
}

bool RS_World::waitForStatus(const RSE_WorldStatus &expected_status) {
    std::unique_lock lock(status_mutex);
    status_cv.wait(lock, [this, expected_status] {
        return status == expected_status || isWorldEnd(status);
    });
    return expected_status == status;
}

bool RS_World::waitForLive() {
    std::unique_lock lock(status_mutex);
    status_cv.wait(lock, [this] {
        return status == RSE_WORLD_RUNNING || status == RSE_WORLD_PAUSED || isWorldEnd(status);
    });
    return status == RSE_WORLD_RUNNING || status == RSE_WORLD_PAUSED;
}

void RS_World::waitForEnd() {
    std::unique_lock lock(status_mutex);
    status_cv.wait(lock, [this] { return isWorldEnd(status); });
}

RSE_WorldStatus RS_World::waitForStatusChange(const RSE_WorldStatus &last_status) {
    std::unique_lock lock(status_mutex);
    status_cv.wait(lock, [this, last_status] {
        return status != last_status || isWorldEnd(status);
    });
    return status;
}

/*****************************************************************
 * Messages
 *****************************************************************/
RBigIndex RS_World::getNewestMessageIndex() {
    std::lock_guard lock(message_mutex);
    if (messages.empty()) return RS_NULL_BIG_INDEX;
    return messages.back().index;
}

RBigIndex RS_World::getOldestMessageIndex() {
    std::lock_guard lock(message_mutex);
    if (messages.empty()) return RS_NULL_BIG_INDEX;
    return messages.front().index;
}

std::vector<RS_WorldMessage> RS_World::getMessagesMatching(
    RSize max_count,
    RBigIndex oldest_index,
    RBigIndex newest_index,
    RSE_WorldMessageLevel level
) {
    std::lock_guard lock(message_mutex);
    std::vector<RS_WorldMessage> result;
    for (const auto &message : messages) {
        if (message.index < oldest_index) continue;
        if (message.index >= newest_index) break;
        if (message.level < level) continue;
        result.push_back(message);
    }
    if (result.size() > max_count)
        result.erase(result.begin(), result.end() - static_cast<std::ptrdiff_t>(max_count));
    return result;
}

RS_WorldMessage RS_World::waitForMessage(RSE_WorldMessageLevel level) {
    std::unique_lock lock(message_mutex);
    RBigIndex since = message_next_index;
    while (true) {
        for (const auto &message : messages) {
            if (message.index < since) continue;
            if (message.level >= level) return message;
        }
        message_cv.wait(lock);
    }
}

std::vector<RS_WorldMessage> RS_World::waitForMessagesFrom(RBigIndex next_index) {
    std::unique_lock lock(message_mutex);
    message_cv.wait(lock, [this, next_index] {
        return is_message_log_closed || (!messages.empty() && messages.back().index >= next_index);
    });
    std::vector<RS_WorldMessage> result;
    for (const auto &message : messages) {
        if (message.index >= next_index) result.push_back(message);
    }
    return result;
}

RSize RS_World::getMessageBufferSize() {
    std::lock_guard lock(message_mutex);
    return message_capacity;
}

void RS_World::setMessageBufferSize(RSize max_messages) {
    std::lock_guard lock(message_mutex);
    message_capacity = max_messages;
    while (messages.size() > message_capacity) messages.pop_front();
}

void RS_World::postMessage(RSE_WorldMessageLevel level, std::string text) {
    {
        std::lock_guard lock(message_mutex);
        if (message_next_index == RS_NULL_BIG_INDEX)
            RS_THROW(RS_OutOfBoundsException("World message log index space exhausted"));
        messages.push_back(
            {message_next_index++, std::chrono::system_clock::now(), level, std::move(text)}
        );
        while (messages.size() > message_capacity) messages.pop_front();
    }
    message_cv.notify_all();
}

/*****************************************************************
 * Recorder sync
 *****************************************************************/
void RS_World::beginRecorderSync() {
    std::lock_guard lock(recorder_sync_mutex);
    is_recorder_sync_running = true;
}

void RS_World::endRecorderSync() {
    {
        std::lock_guard lock(recorder_sync_mutex);
        is_recorder_sync_running = false;
    }
    recorder_sync_cv.notify_all();
}

void RS_World::waitForRecorderSync() {
    std::unique_lock lock(recorder_sync_mutex);
    recorder_sync_cv.wait(lock, [this] { return !is_recorder_sync_running; });
}

/*****************************************************************
 * Recorder ops
 *****************************************************************/
void RS_World::addRecorder(const rsc::RSC_RecorderVariant &recorder) {
    recorder.visit([&](auto &cfg) {
        using T = std::decay_t<decltype(cfg)>;
        validator.validate(cfg);

        std::lock_guard lock(recorders_mutex);
        if (recorders.count(cfg.name)) {
            RS_THROW(RS_DuplicateException("Recorder name '{}' already in use", cfg.name));
        }

        std::shared_ptr<RS_WorldRecorder> instance;
        if constexpr (std::is_same_v<T, rsc::RSC_RecorderHDF5>) {
            auto parent_dir = fs::path(cfg.path).parent_path();
            if (!parent_dir.empty() && !fs::exists(parent_dir)) {
                fs::create_directories(parent_dir);
            }
            try {
                instance = std::make_shared<RS_WorldHDF5Recorder>(cfg.name, cfg.path);
            } catch (const RS_IOException &failure) {
                RS_THROW(RS_InvalidCharacterizationException(
                    "Recorder '{}' cannot record: {}", cfg.name, failure.what()
                ));
            }
        } else {
            RS_THROW(RS_InvalidCharacterizationException(
                "Recorder '{}' carries a variant this build has no recorder for", cfg.name
            ));
        }

        instance->start();
        recorders.emplace(cfg.name, std::make_pair(recorder, std::move(instance)));
        recorder_gids.emplace(cfg.name, recorder_counter++);
    });
}

void RS_World::removeRecorder(const std::string &name) {
    std::shared_ptr<RS_WorldRecorder> to_finish;
    {
        std::lock_guard lock(recorders_mutex);
        auto it = recorders.find(name);
        if (it == recorders.end()) RS_THROW(RS_NotFoundException("Recorder '{}' not found", name));
        to_finish = std::move(it->second.second);
        recorders.erase(it);
        recorder_gids.erase(name);
    }
    // When coordinator calls sync recorder it only writes those recorders that it copied out of the
    // map, so dropping the recorder first means no new sync can reach it, and the wait then covers
    // the sync already writing it.
    waitForRecorderSync();
    to_finish->finish();
}

rsc::RSC_RecorderVariant RS_World::findRecorder(const std::string &name) {
    std::lock_guard lock(recorders_mutex);
    auto it = recorders.find(name);
    if (it == recorders.end()) RS_THROW(RS_NotFoundException("Recorder '{}' not found", name));
    return it->second.first;
}

RIndex RS_World::findRecorderGID(const std::string &name) {
    std::lock_guard lock(recorders_mutex);
    auto it = recorder_gids.find(name);
    return it == recorder_gids.end() ? RS_NULL_INDEX : it->second;
}

std::string RS_World::findRecorderName(RIndex gid) {
    std::lock_guard lock(recorders_mutex);
    for (const auto &[name, one] : recorder_gids) {
        if (one == gid) return name;
    }
    return {};
}

/*****************************************************************
 * Controller ops
 *****************************************************************/
void RS_World::addController(const rsc::RSC_ControllerVariant &controller) {
    controller.visit([&](auto &cfg) {
        validator.validate(cfg);
        std::lock_guard lock(controllers_mutex);
        if (controllers.count(cfg.name)) {
            RS_THROW(RS_DuplicateException("Controller name '{}' already in use", cfg.name));
        }
        controllers.emplace(cfg.name, controller);
        controller_gids.emplace(cfg.name, controller_counter++);
    });
}

void RS_World::removeController(const std::string &name) {
    std::lock_guard lock(controllers_mutex);
    if (controllers.erase(name) == 0) {
        RS_THROW(RS_NotFoundException("Controller '{}' not found", name));
    }
    controller_gids.erase(name);
}

rsc::RSC_ControllerVariant RS_World::findController(const std::string &name) {
    std::lock_guard lock(controllers_mutex);
    auto it = controllers.find(name);
    if (it == controllers.end()) RS_THROW(RS_NotFoundException("Controller '{}' not found", name));
    return it->second;
}

RIndex RS_World::findControllerGID(const std::string &name) {
    std::lock_guard lock(controllers_mutex);
    auto it = controller_gids.find(name);
    return it == controller_gids.end() ? RS_NULL_INDEX : it->second;
}

std::string RS_World::findControllerName(RIndex gid) {
    std::lock_guard lock(controllers_mutex);
    for (const auto &[name, one] : controller_gids) {
        if (one == gid) return name;
    }
    return {};
}

std::unordered_map<std::string, RS_DeviceLocation> RS_World::getControllerDevices() {
    std::lock_guard lock(controllers_mutex);
    RS_DeviceLocation run_device = kernel_manager->getDeviceProvider()->device;
    std::unordered_map<std::string, RS_DeviceLocation> devices;
    devices.reserve(controllers.size());
    for (auto &[name, controller] : controllers) {
        // Only a local controller can ask for a device readout, since a socket cannot carry
        // device memory, so every other controller stays on the CPU.
        bool is_host = true;
        if (controller.is<rsc::RSC_ControllerLocal>()) {
            is_host = controller.as<rsc::RSC_ControllerLocal>().is_host;
        }
        devices[name] = is_host ? RS_DeviceLocation(RSE_DEVICE_TYPE_CPU, 0) : run_device;
    }
    return devices;
}

std::unordered_set<std::string> RS_World::getRemoteControllerNames() {
    std::lock_guard lock(controllers_mutex);
    std::unordered_set<std::string> names;
    for (auto &[name, controller] : controllers) {
        if (controller.is<rsc::RSC_ControllerRemote>()) names.insert(name);
    }
    return names;
}

}  // namespace rise
