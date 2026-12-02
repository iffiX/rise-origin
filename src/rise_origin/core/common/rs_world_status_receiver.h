// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_STATUS_RECEIVER_H
#define RS_WORLD_STATUS_RECEIVER_H

#include <condition_variable>
#include <mutex>
#include <string>
#include <unordered_map>

#include "rise_origin/core/rs_world_def.h"
#include "rise_origin/utils/rs_def.h"

namespace rise {

/**
 * @brief The receiving end of the status and the info a world sends to one handle.
 * @details It keeps the status and the info last heard, and whether the handle is still valid.
 * The handle stops being valid when the world's end is delivered, when the receiver is closed or
 * when it is failed, and never turns valid again.
 */
class RS_WorldStatusReceiver {
   public:
    /*****************************************************************
     * Delivery methods
     *****************************************************************/
    /**
     * @brief Set the status and wake every waiter. A status after the world's end is dropped.
     */
    void deliverStatus(RSE_WorldStatus status);

    /**
     * @brief Replace the info.
     */
    void deliverInfo(std::unordered_map<std::string, std::string> info);

    /**
     * @brief Mark the handle closed by its holder and wake every waiter. Does nothing once the
     *        receiver is failed.
     */
    void close();

    /**
     * @brief Mark the connection failed for the given reason and wake every waiter. Does nothing
     *        once the receiver is closed or failed.
     */
    void fail(std::string reason);

    /*****************************************************************
     * Read methods
     *****************************************************************/
    /**
     * @brief Whether the handle is still valid.
     */
    bool isValid();

    /**
     * @brief Throw what a call on a handle that is no longer valid throws. Does nothing while the
     *        handle is valid.
     * @throws RS_ClosedException when the world ended or the receiver was closed.
     * @throws RS_CommunicationException when the receiver was failed.
     */
    void requireValid();

    /**
     * @brief Count one call entering the server.
     * @throws RS_ClosedException when the world ended or the receiver was closed.
     * @throws RS_CommunicationException when the receiver was failed.
     */
    void beginCall();

    /**
     * @brief Count one call leaving the server and wake the thread waiting for the calls.
     */
    void endCall();

    /**
     * @brief Block until no call is inside the server. Called once the handle is no longer valid,
     *        so no new call enters.
     */
    void waitForCalls();

    /**
     * @brief The status last delivered.
     */
    RSE_WorldStatus getStatus();

    /**
     * @brief The named piece of info last delivered, empty when it was never delivered.
     */
    std::string getInfo(const std::string &info_name);

    /**
     * @brief Block until the world is running, the world ended or the handle is no longer valid.
     * @return Whether the world is running and the handle is valid.
     */
    bool waitForRunning();

    /**
     * @brief Block until the world ended or the handle is no longer valid.
     * @return Whether the world ended.
     */
    bool waitForEnd();

    /**
     * @brief Block until the status differs from last_status or the handle is no longer valid, then
     *        return the status.
     */
    RSE_WorldStatus waitForStatusChange(RSE_WorldStatus last_status);

   private:
    /// Status last delivered.
    RSE_WorldStatus _status = RSE_WORLD_PENDING;

    /// Info last delivered, keyed by info name.
    std::unordered_map<std::string, std::string> _info;

    /// Whether the handle was closed by its holder.
    bool _is_closed = false;

    /// Whether the connection failed.
    bool _is_failed = false;

    /// Why the connection failed.
    std::string _failure_reason;

    /// How many calls are inside the server.
    RSize _call_num = 0;

    /// Guards every member above.
    std::mutex _mutex;

    /// Wakes the waiters on a status, a close, a failure or the last call leaving.
    std::condition_variable _cv;

    /**
     * @brief Whether the handle is still valid, read with the mutex held.
     */
    [[nodiscard]] bool _isValidLocked() const;

    /**
     * @brief Throw what requireValid throws, with the mutex held.
     */
    void _requireValidLocked() const;
};

}  // namespace rise

#endif  // RS_WORLD_STATUS_RECEIVER_H
