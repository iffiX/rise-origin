// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_SERVICE_CHARACTERIZATION_STORE_H
#define RS_WORLD_SERVICE_CHARACTERIZATION_STORE_H

#include <map>
#include <mutex>

#include "rise_origin/core/common/rs_world_module.h"
#include "rise_origin/core/rs_world_def.h"
#include "rise_origin/utils/data/rs_any.h"

namespace rise {

/**
 * @brief Holds the characterization of every object the world has committed, keyed by kind and
 *        name.
 * @details A service: it holds no reference to another module, posts nothing, and answers
 * `RS_MODULE_SYNC` from anyone above it. The supervisor writes it where it writes its database,
 * after a transaction committed, so a reader sees the world as the workers confirmed it.
 */
class RS_WorldServiceCharacterizationStore
    : public RS_WorldModule<RS_WorldServiceCharacterizationStore> {
   public:
    RS_WorldServiceCharacterizationStore() = default;

    RS_WorldServiceCharacterizationStore(const RS_WorldServiceCharacterizationStore &) = delete;
    RS_WorldServiceCharacterizationStore &operator=(const RS_WorldServiceCharacterizationStore &) =
        delete;

    /*****************************************************************
     * Life methods
     *****************************************************************/
    /**
     * @brief Start empty.
     */
    void init();

    /**
     * @brief Take no reference and start no thread; the store answers from init on.
     */
    void start();

    /**
     * @brief Keep answering; there is no thread to end and no reference to give up.
     */
    void stop();

    /**
     * @brief Drop every characterization.
     */
    void free();

    /*****************************************************************
     * Actions
     *****************************************************************/
    /**
     * @brief Write a characterization under its name, replacing the one there.
     */
    void put(const RS_WorldCharacterizationName &name, RS_Any characterization);

    /**
     * @brief Drop the characterization under the name, if any.
     */
    void remove(const RS_WorldCharacterizationName &name);

    /**
     * @brief Returns the characterization under the name, empty when there is none.
     */
    RS_Any get(const RS_WorldCharacterizationName &name);

   private:
    std::map<RS_WorldCharacterizationName, RS_Any> _characterizations;
    std::mutex _characterization_mutex;
};

}  // namespace rise

#endif  // RS_WORLD_SERVICE_CHARACTERIZATION_STORE_H
