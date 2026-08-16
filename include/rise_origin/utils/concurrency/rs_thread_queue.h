// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_THREAD_QUEUE_H
#define RS_THREAD_QUEUE_H

#include <chrono>
#include <condition_variable>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <queue>
#include <thread>
#include <type_traits>
#include <utility>

#include "rise_origin/utils/rs_def.h"
#include "rise_origin/utils/rs_exception.h"
#include "rise_origin/utils/rs_logging.h"

namespace rise {

/**
 * @brief A task queue owning one thread, which runs what is submitted in the order it arrives.
 * @note A thread pool spreads tasks over many threads; this runs them one after another, which is
 * what a caller wants when the tasks share something that only one of them may touch at a time.
 */
class RS_ThreadQueue {
   public:
    /**
     * @brief Construct a new thread queue with no initialization function and no free function.
     */
    RS_ThreadQueue() : RS_ThreadQueue([] {}, [] {}) {}

    /**
     * @brief Construct a new thread queue with the specified initialization function and free
     * function.
     *
     * @param init_task An initialization function to run in the thread before it starts to execute
     * any submitted tasks.
     * @param free_task A free function to run in the thread before it terminates.
     */
    RS_ThreadQueue(const std::function<void()>& init_task, const std::function<void()>& free_task) {
        _createThread(init_task, free_task);
    }

    // The thread queue uses a mutex, which cannot be copied or moved.
    RS_ThreadQueue(const RS_ThreadQueue&) = delete;
    RS_ThreadQueue(RS_ThreadQueue&&) = delete;
    RS_ThreadQueue& operator=(const RS_ThreadQueue&) = delete;
    RS_ThreadQueue& operator=(RS_ThreadQueue&&) = delete;

    /**
     * @brief Destruct the thread queue. Waits for all tasks to complete, then destroys the thread.
     */
    ~RS_ThreadQueue() {
        wait();
        _destroyThread();
    }

    /**
     * @brief Get the number of tasks currently waiting in the queue to be executed by the thread.
     *
     * @return The number of queued tasks.
     */
    [[nodiscard]] RSize getTaskQueuedNum() const { return _task_queue.size(); }

    /**
     * @brief Get the number of tasks currently being executed by the thread.
     * @note Include init/free tasks.
     * @return The number of running tasks, which is at most one.
     */
    [[nodiscard]] RSize getTaskRunningNum() const { return _task_running_num; }

    /**
     * @brief Get the total number of tasks waiting in the queue or currently being executed
     * by the thread.
     * @note Include init/free tasks.
     * @return The total number of tasks.
     */
    [[nodiscard]] RSize getTaskTotalNum() const { return _task_running_num + _task_queue.size(); }

    /**
     * @brief Clear remaining tasks in the queue. will not affect the running task.
     */
    void clear() {
        std::lock_guard lock(_task_mutex);
        while (!_task_queue.empty()) _task_queue.pop();
    }

    /**
     * @brief Submit an asynchronous task with no arguments and no return value into the task queue.
     *
     * @tparam Function The type of the function.
     * @param task The function to push.
     */
    template <typename Function>
    void detachTask(Function&& task) {
        {
            // After submitting the task, we need to release lock
            // to handle it over to the worker thread
            std::lock_guard lock(_task_mutex);
            _task_queue.emplace(std::forward<Function>(task));
        }
        _task_available_cv.notify_one();
    }

    /**
     * @brief Submit an asynchronous task with no arguments into the task queue.
     * Returns a std::future<return_type> which can be used to get the returned value.
     *
     * @tparam Function The type of the function.
     * @param task The function to push.
     * @return A future to be used later to wait for the function to finish
     * executing and/or obtain result.
     */
    template <typename Function, typename ReturnType = std::invoke_result_t<std::decay_t<Function>>>
    [[nodiscard]] std::future<ReturnType> submitTask(Function&& task) {
        const std::shared_ptr<std::promise<ReturnType>> task_promise =
            std::make_shared<std::promise<ReturnType>>();
        detachTask([task = std::forward<Function>(task), task_promise] {
            try {
                if constexpr (std::is_void_v<ReturnType>) {
                    task();
                    task_promise->set_value();
                } else {
                    task_promise->set_value(task());
                }
            } catch (...) {
                try {
                    task_promise->set_exception(std::current_exception());
                } catch (...) {
                }
            }
        });
        return task_promise->get_future();
    }

    /**
     * @brief Wait for tasks to be completed. This function waits for all tasks, both the one that
     * is currently running in the thread and those that are still waiting in the queue.
     *
     * @throws RS_ConcurrencyException if called from within the thread of the same queue,
     * which would result in a deadlock.
     */
    void wait() {
        if (std::this_thread::get_id() == _thread.get_id()) RS_THROW(RS_ConcurrencyException());
        std::unique_lock lock(_task_mutex);
        _is_waiting = true;
        _task_done_cv.wait(lock, [this] { return _task_running_num == 0 && _task_queue.empty(); });
        _is_waiting = false;
    }

    /**
     * @brief Wait for tasks to be completed, but stop waiting after the specified duration has
     * passed.
     *
     * @tparam Rep An arithmetic type representing the number of ticks to wait.
     * @tparam Period An `std::ratio` representing the length of each tick in seconds.
     * @param duration The amount of time to wait.
     * @return `true` if all tasks finished running, `false` if the duration expired but some tasks
     * are still running.
     *
     * @throws RS_ConcurrencyException if called from within the thread of the same queue,
     * which would result in a deadlock.
     */
    template <typename Rep, typename Period>
    bool waitFor(const std::chrono::duration<Rep, Period>& duration) {
        if (std::this_thread::get_id() == _thread.get_id()) RS_THROW(RS_ConcurrencyException());
        std::unique_lock lock(_task_mutex);
        _is_waiting = true;
        const bool status = _task_done_cv.wait_for(lock, duration, [this] {
            return _task_running_num == 0 && _task_queue.empty();
        });
        _is_waiting = false;
        return status;
    }

    /**
     * @brief Wait for tasks to be completed, but stop waiting after the specified time point has
     * been reached.
     *
     * @tparam Clock The type of the clock used to measure time.
     * @tparam Duration An `std::chrono::duration` type used to indicate the time point.
     * @param timeout_time The time point at which to stop waiting.
     * @return `true` if all tasks finished running, `false` if the time point was reached but some
     * tasks are still running.
     *
     * @throws RS_ConcurrencyException if called from within the thread of the same queue,
     * which would result in a deadlock.
     */
    template <typename Clock, typename Duration>
    bool waitUntil(const std::chrono::time_point<Clock, Duration>& timeout_time) {
        if (std::this_thread::get_id() == _thread.get_id()) RS_THROW(RS_ConcurrencyException());
        std::unique_lock lock(_task_mutex);
        _is_waiting = true;
        const bool status = _task_done_cv.wait_until(lock, timeout_time, [this] {
            return _task_running_num == 0 && _task_queue.empty();
        });
        _is_waiting = false;
        return status;
    }

   private:
    /// Guards the task queue and the flags below.
    std::mutex _task_mutex = {};

    /// Wakes the worker when a task arrives.
    std::condition_variable _task_available_cv = {};

    /// Wakes a waiter when nothing is left to run.
    std::condition_variable _task_done_cv = {};

    /// Tasks waiting to run, in the order they arrived.
    std::queue<std::function<void()>> _task_queue = {};

    /// Tasks running, which is one at most.
    RSize _task_running_num = 0;

    /// Thread the tasks run on.
    std::thread _thread = {};

    /// True while `wait()`/`waitFor()`/`waitUntil()` is blocking.
    bool _is_waiting = false;

    /// Whether the worker keeps running.
    bool _is_running = false;

    /**
     * @brief Create the thread of the queue and assign the worker to it.
     *
     * @param init_task An initialization function to run in the thread before it starts to
     * execute any submitted tasks.
     * @param free_task A free function to run in the thread before it terminates.
     */
    void
    _createThread(const std::function<void()>& init_task, const std::function<void()>& free_task) {
        {
            std::lock_guard lock(_task_mutex);
            _is_running = true;
        }
        _task_running_num = 1;
        _thread = std::thread(&RS_ThreadQueue::_worker, this, init_task, free_task);
    }

    /**
     * @brief Destroy the thread of the queue.
     */
    void _destroyThread() {
        {
            // After setting the _is_running to false, we need to release lock
            // to handle it over to the worker thread
            std::lock_guard lock(_task_mutex);
            _is_running = false;
        }
        _task_available_cv.notify_one();
        _thread.join();
    }

    /**
     * @brief A worker function to be assigned to the thread of the queue.
     *
     * @param init_task An initialization function to run in this thread before it starts to
     * execute any submitted tasks.
     * @param free_task A free function to run in this thread before it terminates.
     */
    void _worker(const std::function<void()>& init_task, const std::function<void()>& free_task) {
        init_task();

        std::unique_lock lock(_task_mutex);
        while (true) {
            --_task_running_num;
            lock.unlock();
            if (_is_waiting && _task_running_num == 0 && _task_queue.empty())
                _task_done_cv.notify_all();

            lock.lock();
            _task_available_cv.wait(lock, [this] { return !_is_running || !_task_queue.empty(); });
            if (!_is_running) {
                lock.unlock();
                break;
            }
            auto task = std::move(_task_queue.front());
            _task_queue.pop();
            ++_task_running_num;
            lock.unlock();

            // A detached task carries its failure nowhere, so one that throws would leave the
            // thread and end the process. It is written down here and the queue goes on.
            try {
                task();
            } catch (const std::exception& e) {
                if (auto logger = logging::get("root"))
                    logger->error("Exception in thread queue task: {}.", e.what());
            } catch (...) {
                if (auto logger = logging::get("root"))
                    logger->error("Unknown exception in thread queue task.");
            }

            lock.lock();
        }
        lock.lock();
        ++_task_running_num;
        lock.unlock();
        free_task();
        lock.lock();
        --_task_running_num;
        lock.unlock();
    }
};

}  // namespace rise

#endif  // RS_THREAD_QUEUE_H
