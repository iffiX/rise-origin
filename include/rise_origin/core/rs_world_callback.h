// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_CALLBACK_H
#define RS_WORLD_CALLBACK_H

#include <functional>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "rise_origin/core/rs_world_controller.h"
#include "rise_origin/utils/math/rs_float.h"

namespace rise {

/**
 * @brief Rebindable holder for the function the engine invokes once per control step.
 * @details The engine owns the holder and calls it every step; the user (or a session) can
 * rebind the held function on a live world through setCallback/resetCallback. The function is
 * held behind a mutex so the engine thread can invoke it while a user or session rebinds it.
 * operator() snapshots the function under the lock and runs the snapshot unlocked, so a rebind
 * during a step takes effect on the next step instead of blocking the engine.
 *
 * An account reaches the controllers it holds and no others, whether it is the local account or a
 * connected user, so two callbacks never share a controller.
 */
class RS_WorldCallback {
   public:
    /**
     * @brief Callback function type.
     * @param time Current world time (s).
     * @param controllers Controllers of the world.
     */
    using Callback =
        std::function<void(RBigFloat time, std::vector<RS_WorldController> controllers)>;

    explicit RS_WorldCallback(std::string world_name) : _world_name(std::move(world_name)) {}

    /**
     * @brief Get the name of the world this callback is bound to.
     */
    [[nodiscard]] std::string getWorldName() const { return _world_name; }

    /**
     * @brief Set the held callback function.
     */
    void setCallback(Callback callback) {
        std::lock_guard lock(_callback_mutex);
        _callback = std::move(callback);
    }

    /**
     * @brief Reset the held callback function to none.
     */
    void resetCallback() {
        std::lock_guard lock(_callback_mutex);
        _callback = nullptr;
    }

    /**
     * @brief Get the currently held callback function (empty if none set).
     */
    [[nodiscard]] Callback getCallback() const {
        std::lock_guard lock(_callback_mutex);
        return _callback;
    }

    /**
     * @brief Invoke the currently held callback function, doing nothing if none is set.
     * @details Used by the engine to drive the callback each control step.
     */
    void operator()(RBigFloat time, std::vector<RS_WorldController> controllers) const {
        Callback callback;
        {
            std::lock_guard lock(_callback_mutex);
            callback = _callback;
        }
        if (callback) callback(time, std::move(controllers));
    }

   private:
    mutable std::mutex _callback_mutex;
    Callback _callback;
    std::string _world_name;
};

}  // namespace rise

#endif  // RS_WORLD_CALLBACK_H
