// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_H
#define RS_WORLD_H

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <future>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "rise_origin/core/recorder/rs_world_recorder.h"
#include "rise_origin/core/rs_world_def.h"
#include "rise_origin/core/rs_world_handle.h"
#include "rise_origin/rsc/rs_rsc_validator.h"
#include "rise_origin/rsc/rsc_world.h"
#include "rise_origin/utils/math/rs_float.h"
#include "rise_origin/utils/memory/rs_device.h"
#include "user/rs_world_user_database.h"

namespace rise {

class RS_KernelManager;

class RS_World {
   public:
    std::mutex status_mutex;
    std::condition_variable status_cv;
    RSE_WorldStatus status{RSE_WORLD_UNINITIALIZED};
    std::string status_info;
    std::string name;
    RSE_FloatType simulation_memory_accuracy = RSE_FLOAT_32;

    RS_RSCValidator validator;
    std::shared_ptr<RS_KernelManager> kernel_manager;

    /// Serializes handle mutations and spans a begin/endModificationTransaction so its commands
    /// stay contiguous. Recursive so a mutator nests in an open transaction; reads and waits skip
    /// it.
    std::recursive_mutex api_mutex;

    /// Active recorders, keyed by name.
    std::unordered_map<
        std::string,
        std::pair<rsc::RSC_RecorderVariant, std::shared_ptr<RS_WorldRecorder>>>
        recorders;
    std::mutex recorders_mutex;
    std::unordered_map<std::string, RIndex> recorder_gids;
    RIndex recorder_counter = 0;

    /// Recorder sync management.
    bool is_recorder_sync_running = false;
    std::mutex recorder_sync_mutex;
    std::condition_variable recorder_sync_cv;

    /// Registered controllers, keyed by name.
    std::unordered_map<std::string, rsc::RSC_ControllerVariant> controllers;
    std::mutex controllers_mutex;
    std::unordered_map<std::string, RIndex> controller_gids;
    RIndex controller_counter = 0;

    /// Who may connect and what each of them holds, only made when the world serves clients.
    std::unique_ptr<RS_WorldUserDatabase> user_database;

    /// Bounded append-only message log; reads never remove and oldest entries evict past capacity.
    /// Guarded by message_mutex.
    std::mutex message_mutex;
    std::condition_variable message_cv;
    std::deque<RS_WorldMessage> messages;
    RBigIndex message_next_index = 0;
    RSize message_capacity = RS_WORLD_MESSAGE_BUFFER_DEFAULT_SIZE;

    /// Whether the world ended, so a message waiter stops instead of waiting on a closed log.
    bool is_message_log_closed = false;

    RS_World() = default;

    /*****************************************************************
     * State
     *****************************************************************/

    /**
     * @brief Read the current status and status info atomically.
     */
    [[nodiscard]] std::pair<RSE_WorldStatus, std::string> getStatusAndStatusInfo();

    /**
     * @brief Set the status and status info and wake all status waiters.
     */
    void setStatusAndStatusInfo(RSE_WorldStatus new_status, const std::string &new_status_info);

    /**
     * @brief Block until the status reaches expected_status or the world ends; true if it matched.
     */
    bool waitForStatus(const RSE_WorldStatus &expected_status);

    /**
     * @brief Block until the world is live, running or paused, or ends; true while it is live.
     */
    bool waitForLive();

    /**
     * @brief Block until the world ends.
     */
    void waitForEnd();

    /**
     * @brief Block until the status differs from last_status or the world ends, then return the
     *        status it reached.
     */
    RSE_WorldStatus waitForStatusChange(const RSE_WorldStatus &last_status);

    /*****************************************************************
     * Messages
     *****************************************************************/

    /**
     * @brief Index of the newest message in the log, or RS_NULL_BIG_INDEX when empty.
     */
    RBigIndex getNewestMessageIndex();

    /**
     * @brief Index of the oldest retained message, or RS_NULL_BIG_INDEX when empty.
     * @details A reader whose cursor is below this index has missed evicted entries.
     */
    RBigIndex getOldestMessageIndex();

    /**
     * @brief Return up to max_count messages in [oldest_index, newest_index) at severity >= level.
     * @details Reads never remove. Results run oldest to newest; when capped, the newest are kept.
     */
    std::vector<RS_WorldMessage> getMessagesMatching(
        RSize max_count = RS_MAX_SIZE,
        RBigIndex oldest_index = 0,
        RBigIndex newest_index = RS_NULL_BIG_INDEX,
        RSE_WorldMessageLevel level = RSE_WORLD_MESSAGE_INFO
    );

    /**
     * @brief Block until the next message at severity >= level posted after this call, then return
     * it.
     */
    RS_WorldMessage waitForMessage(RSE_WorldMessageLevel level = RSE_WORLD_MESSAGE_INFO);

    /**
     * @brief Block until a message from next_index on is posted or the world ends, then return
     * every message from next_index on.
     */
    std::vector<RS_WorldMessage> waitForMessagesFrom(RBigIndex next_index);

    /**
     * @brief Number of entries the message log retains.
     */
    RSize getMessageBufferSize();

    /**
     * @brief Set the number of entries the message log retains; shrinking evicts the oldest.
     */
    void setMessageBufferSize(RSize max_messages);

    /**
     * @brief Append a message at the given level and wake all message waiters.
     */
    void postMessage(RSE_WorldMessageLevel level, std::string text);

    /*****************************************************************
     * Recorder sync
     *****************************************************************/

    /**
     * @brief Mark a recorder flush in flight, before it is handed to the pool.
     */
    void beginRecorderSync();

    /**
     * @brief Mark the in-flight recorder flush done and wake all its waiters.
     */
    void endRecorderSync();

    /**
     * @brief Block until any in-flight recorder flush completes.
     */
    void waitForRecorderSync();

    /*****************************************************************
     * Recorder ops
     *****************************************************************/

    /**
     * @brief Construct a recorder from the variant, call start(), push.
     * @throws RS_InvalidCharacterizationException if the characterization is not valid.
     * @throws RS_DuplicateException if a recorder already carries the name.
     */
    void addRecorder(const rsc::RSC_RecorderVariant &recorder);

    /**
     * @brief Wait for any in-flight sync, call finish() on the matching recorder, erase.
     * @throws RS_NotFoundException if no recorder carries the name.
     */
    void removeRecorder(const std::string &name);

    /**
     * @brief Re-emit the originating variant for the named recorder.
     * @throws RS_NotFoundException if no recorder carries the name.
     */
    rsc::RSC_RecorderVariant findRecorder(const std::string &name);

    /**
     * @brief Resolve a recorder name to its global id, or RS_NULL_INDEX if absent.
     */
    RIndex findRecorderGID(const std::string &name);

    /**
     * @brief Resolve a global id to its recorder name, or empty if absent.
     */
    std::string findRecorderName(RIndex gid);

    /*****************************************************************
     * Controller ops
     *****************************************************************/

    /**
     * @brief Register a controller from the variant.
     * @throws RS_InvalidCharacterizationException if the characterization is not valid.
     * @throws RS_DuplicateException if a controller already carries the name.
     */
    void addController(const rsc::RSC_ControllerVariant &controller);

    /**
     * @brief Unregister the named controller.
     * @throws RS_NotFoundException if no controller carries the name.
     */
    void removeController(const std::string &name);

    /**
     * @brief Re-emit the originating variant for the named controller.
     * @throws RS_NotFoundException if no controller carries the name.
     */
    rsc::RSC_ControllerVariant findController(const std::string &name);

    /**
     * @brief Resolve a controller name to its global id, or RS_NULL_INDEX if absent.
     */
    RIndex findControllerGID(const std::string &name);

    /**
     * @brief Resolve a global id to its controller name, or empty if absent.
     */
    std::string findControllerName(RIndex gid);

    /**
     * @brief Snapshot the registered controller names and their devices.
     */
    std::unordered_map<std::string, RS_DeviceLocation> getControllerDevices();

    /**
     * @brief Snapshot the names of the controllers routed to the remote sink.
     */
    std::unordered_set<std::string> getRemoteControllerNames();
};

}  // namespace rise

#endif  // RS_WORLD_H
