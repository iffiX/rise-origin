// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_SUPERVISOR_LOCK_TABLE_H
#define RS_WORLD_SUPERVISOR_LOCK_TABLE_H

#include <map>
#include <vector>

#include "rise_origin/core/rs_world_def.h"
#include "rise_origin/utils/rs_def.h"

namespace rise {

/**
 * @brief Which transaction may touch which name right now.
 * @details A row is any characterization name, whether or not it exists yet. A transaction takes
 * every row it needs or none, and while it waits it holds nothing, so no two transactions can
 * wait on each other. A waiting transaction is written down as the oldest waiter on each free
 * row, and a younger transaction cannot take a row an older one waits on, so no transaction waits
 * forever. Transaction ids are handed out in order and serve as age. No mutex of its own; it is
 * only used under the supervisor's.
 */
class RS_WorldSupervisorLockTable {
   public:
    /**
     * @brief Takes every row for the transaction, or none.
     * @details A row can be taken when its holder is empty or this transaction, and its oldest
     * waiter is empty, this transaction, or younger. On success the transaction holds every row
     * and leaves every waiter slot. On failure it takes nothing and becomes the oldest waiter on
     * every row whose waiter slot is empty or younger.
     * @return Whether every row was taken.
     */
    bool
    tryAcquireRows(RBigIndex transaction_id, const std::vector<RS_WorldCharacterizationName> &rows);

    /**
     * @brief Frees every row the transaction holds and every waiter slot it occupies.
     */
    void releaseRows(RBigIndex transaction_id);

    /**
     * @brief Clears the waiter slots of a transaction that will not try again.
     */
    void cancelWaitingRows(RBigIndex transaction_id);

   private:
    /// One row, erased once nobody holds it and nobody waits on it.
    struct Row {
        RBigIndex holder_transaction_id = RS_NULL_BIG_INDEX;
        RBigIndex oldest_waiter_transaction_id = RS_NULL_BIG_INDEX;
    };

    /// Every row somebody holds or waits on, keyed by name.
    std::map<RS_WorldCharacterizationName, Row> _rows;
};

}  // namespace rise

#endif  // RS_WORLD_SUPERVISOR_LOCK_TABLE_H
