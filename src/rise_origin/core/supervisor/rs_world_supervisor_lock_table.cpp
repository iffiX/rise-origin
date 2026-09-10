// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rs_world_supervisor_lock_table.h"

namespace rise {

bool RS_WorldSupervisorLockTable::tryAcquireRows(
    RBigIndex transaction_id,
    const std::vector<RS_WorldCharacterizationName> &rows
) {
    bool is_every_row_free = true;
    for (const auto &name : rows) {
        auto it = _rows.find(name);
        if (it == _rows.end()) continue;
        const Row &row = it->second;
        const bool is_held_by_other = row.holder_transaction_id != RS_NULL_BIG_INDEX &&
                                      row.holder_transaction_id != transaction_id;
        const bool is_waited_by_older = row.oldest_waiter_transaction_id != RS_NULL_BIG_INDEX &&
                                        row.oldest_waiter_transaction_id < transaction_id;
        if (is_held_by_other || is_waited_by_older) {
            is_every_row_free = false;
            break;
        }
    }

    if (is_every_row_free) {
        for (const auto &name : rows) {
            Row &row = _rows[name];
            row.holder_transaction_id = transaction_id;
            if (row.oldest_waiter_transaction_id == transaction_id) {
                row.oldest_waiter_transaction_id = RS_NULL_BIG_INDEX;
            }
        }
        return true;
    }

    for (const auto &name : rows) {
        Row &row = _rows[name];
        if (row.oldest_waiter_transaction_id == RS_NULL_BIG_INDEX ||
            row.oldest_waiter_transaction_id > transaction_id) {
            row.oldest_waiter_transaction_id = transaction_id;
        }
    }
    return false;
}

void RS_WorldSupervisorLockTable::releaseRows(RBigIndex transaction_id) {
    for (auto it = _rows.begin(); it != _rows.end();) {
        Row &row = it->second;
        if (row.holder_transaction_id == transaction_id) {
            row.holder_transaction_id = RS_NULL_BIG_INDEX;
        }
        if (row.oldest_waiter_transaction_id == transaction_id) {
            row.oldest_waiter_transaction_id = RS_NULL_BIG_INDEX;
        }
        const bool is_empty = row.holder_transaction_id == RS_NULL_BIG_INDEX &&
                              row.oldest_waiter_transaction_id == RS_NULL_BIG_INDEX;
        it = is_empty ? _rows.erase(it) : std::next(it);
    }
}

void RS_WorldSupervisorLockTable::cancelWaitingRows(RBigIndex transaction_id) {
    for (auto it = _rows.begin(); it != _rows.end();) {
        Row &row = it->second;
        if (row.oldest_waiter_transaction_id == transaction_id) {
            row.oldest_waiter_transaction_id = RS_NULL_BIG_INDEX;
        }
        const bool is_empty = row.holder_transaction_id == RS_NULL_BIG_INDEX &&
                              row.oldest_waiter_transaction_id == RS_NULL_BIG_INDEX;
        it = is_empty ? _rows.erase(it) : std::next(it);
    }
}

}  // namespace rise
