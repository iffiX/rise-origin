// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_SERVICE_ID_GENERATOR_H
#define RS_WORLD_SERVICE_ID_GENERATOR_H

#include <mutex>

#include "rise_origin/core/common/rs_world_module.h"
#include "rise_origin/core/rs_world_def.h"
#include "rise_origin/utils/rs_def.h"

namespace rise {

/**
 * @brief Hands out every characterization's gid from one 64-bit counter, never reusing one.
 * @details A service: it holds no reference to another module, posts nothing, and answers
 * `RS_MODULE_SYNC` from anyone above it. The supervisor is its only caller today. Nothing
 * outside this class derives a gid from another.
 */
class RS_WorldServiceIdGenerator : public RS_WorldModule<RS_WorldServiceIdGenerator> {
   public:
    RS_WorldServiceIdGenerator() = default;

    RS_WorldServiceIdGenerator(const RS_WorldServiceIdGenerator &) = delete;
    RS_WorldServiceIdGenerator &operator=(const RS_WorldServiceIdGenerator &) = delete;

    /*****************************************************************
     * Life methods
     *****************************************************************/
    /**
     * @brief Set the counter to its start.
     */
    void init();

    /**
     * @brief Take no reference and start no thread; the counter answers from init on.
     */
    void start();

    /**
     * @brief Keep answering; there is no thread to end and no reference to give up.
     */
    void stop();

    /**
     * @brief Keep the counter as init left it; there is nothing to give back.
     */
    void free();

    /*****************************************************************
     * Actions
     *****************************************************************/
    /**
     * @brief Returns the next unused gid and moves past it.
     */
    RGid getNext();

    /**
     * @brief Returns the gid handed out next, without moving.
     */
    RGid getCurrent();

   private:
    RGid _next_gid = 0;
    std::mutex _gid_mutex;
};

}  // namespace rise

#endif  // RS_WORLD_SERVICE_ID_GENERATOR_H
