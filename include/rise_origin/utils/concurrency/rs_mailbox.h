// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_MAILBOX_H
#define RS_MAILBOX_H

#include <condition_variable>
#include <deque>
#include <mutex>
#include <utility>
#include <vector>

namespace rise {

/**
 * @brief A mailbox that any thread posts values into. A thread takes them out in the order they
 *        arrived.
 * @details A mailbox only passes values between threads. Its mutex is locked only while a value
 * is put in or taken out, and nothing else is called while it is locked, so a mailbox cannot be
 * part of a deadlock.
 */
template <typename Value>
class RS_Mailbox {
   public:
    RS_Mailbox() = default;

    // The mailbox uses a mutex, which cannot be copied or moved.
    RS_Mailbox(const RS_Mailbox&) = delete;
    RS_Mailbox(RS_Mailbox&&) = delete;
    RS_Mailbox& operator=(const RS_Mailbox&) = delete;
    RS_Mailbox& operator=(RS_Mailbox&&) = delete;

    /**
     * @brief Put one value in and wake a waiting thread.
     * @return False when the mailbox is closed, and the value is dropped.
     */
    bool post(Value value) {
        {
            std::lock_guard lock(_value_mutex);
            if (_is_closed) return false;
            _values.push_back(std::move(value));
        }
        _value_cv.notify_one();
        return true;
    }

    /**
     * @brief Take every value posted so far, oldest first, without waiting.
     */
    [[nodiscard]] std::vector<Value> takeAll() {
        std::vector<Value> values;
        std::lock_guard lock(_value_mutex);
        values.reserve(_values.size());
        for (Value& value : _values) values.push_back(std::move(value));
        _values.clear();
        return values;
    }

    /**
     * @brief Block until a value is there or the mailbox is closed, then take the oldest value.
     * @return False when the mailbox is closed and empty.
     */
    bool waitAndTakeFirst(Value& value) {
        std::unique_lock lock(_value_mutex);
        _value_cv.wait(lock, [this]() { return !_values.empty() || _is_closed; });
        if (_values.empty()) return false;
        value = std::move(_values.front());
        _values.pop_front();
        return true;
    }

    /**
     * @brief Refuse every later post and wake every waiting thread.
     */
    void close() {
        {
            std::lock_guard lock(_value_mutex);
            _is_closed = true;
        }
        _value_cv.notify_all();
    }

   private:
    /// Mutex of the values and the closed flag.
    std::mutex _value_mutex = {};

    /// Condition variable a thread waits on for a value.
    std::condition_variable _value_cv = {};

    /// Values waiting to be taken, oldest first.
    std::deque<Value> _values = {};

    /// Whether later posts are refused.
    bool _is_closed = false;
};

}  // namespace rise

#endif  // RS_MAILBOX_H
