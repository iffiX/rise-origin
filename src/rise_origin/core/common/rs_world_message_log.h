// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_MESSAGE_LOG_H
#define RS_WORLD_MESSAGE_LOG_H

#include <condition_variable>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

#include "rise_origin/core/rs_world_handle.h"
#include "rise_origin/utils/rs_conf.h"
#include "rise_origin/utils/rs_def.h"

namespace rise {

/**
 * @brief The bounded message log of a world.
 * @details Reads never remove an entry; the oldest entries are dropped past the capacity. A
 * closed log wakes every waiter and no wait blocks on it again.
 */
class RS_WorldMessageLog {
   public:
    /**
     * @brief Whether the log is closed.
     */
    bool isClosed();

    /**
     * @brief Close the log, so every waiter stops instead of waiting on an ended world.
     */
    void close();

    /**
     * @brief Append a message at the given level and wake every waiter.
     * @throws RS_OutOfBoundsException when the index space is exhausted.
     */
    void postMessage(RSE_WorldMessageLevel level, std::string text);

    /**
     * @brief Append a message delivered from another log, keeping its time and level, under an
     *        index of this log, and wake every waiter.
     * @throws RS_OutOfBoundsException when the index space is exhausted.
     */
    void postMessage(RS_WorldMessage message);

    /**
     * @brief Wake every waiter without posting, so a reader can check its own stop condition.
     */
    void notifyWaiters();

    /**
     * @brief Index of the newest message, or RS_NULL_BIG_INDEX when empty.
     */
    RBigIndex getNewestMessageIndex();

    /**
     * @brief Index of the oldest retained message, or RS_NULL_BIG_INDEX when empty.
     * @details A reader whose cursor is below this index has missed dropped entries.
     */
    RBigIndex getOldestMessageIndex();

    /**
     * @brief Return up to max_count messages in [oldest_index, newest_index) at severity >= level.
     * @details Results run oldest to newest; when capped, the newest are kept.
     */
    std::vector<RS_WorldMessage> getMessagesMatching(
        RSize max_count = RS_MAX_SIZE,
        RBigIndex oldest_index = 0,
        RBigIndex newest_index = RS_NULL_BIG_INDEX,
        RSE_WorldMessageLevel level = RSE_WORLD_MESSAGE_INFO
    );

    /**
     * @brief Block until the next message at severity >= level posted after this call, then return
     *        it. A message with index RS_NULL_BIG_INDEX once the log is closed.
     */
    RS_WorldMessage waitForMessage(RSE_WorldMessageLevel level = RSE_WORLD_MESSAGE_INFO);

    /**
     * @brief Block until a message from next_index on is posted, the log closes or a waiter is
     *        woken, then return every message from next_index on. Empty when none was posted.
     */
    std::vector<RS_WorldMessage> waitForMessagesFrom(RBigIndex next_index);

    /**
     * @brief Number of entries the log retains.
     */
    RSize getMessageBufferSize();

    /**
     * @brief Set the number of entries the log retains; shrinking drops the oldest.
     */
    void setMessageBufferSize(RSize max_messages);

   private:
    /// Retained messages, oldest first.
    std::deque<RS_WorldMessage> _messages;
    RBigIndex _next_message_index = 0;
    RSize _message_capacity = RS_WORLD_MESSAGE_BUFFER_DEFAULT_SIZE;
    bool _is_closed = false;
    std::mutex _message_mutex;
    std::condition_variable _message_cv;
};

}  // namespace rise

#endif  // RS_WORLD_MESSAGE_LOG_H
