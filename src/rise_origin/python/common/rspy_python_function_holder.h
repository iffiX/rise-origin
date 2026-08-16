// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RSPY_PYTHON_FUNCTION_HOLDER_H
#define RSPY_PYTHON_FUNCTION_HOLDER_H

#include <memory>
#include <mutex>
#include <unordered_set>
#include <utility>

#include "common/rspy_nanobind.h"

/*****************************************************************
 * Python function holder.
 *****************************************************************/

/**
 * @brief A Python function C++ holds for as long as the engine may call it.
 * @details The engine holds one inside a std::function, an edge the Python collector cannot see, so
 * a held function keeps its module alive and nothing in that ring is ever collected. Every holder
 * registers here and is dropped when the interpreter leaves, which cuts that edge and lets the ring
 * collect as ordinary Python. A holder is shared, so dropping it empties it for every user at once.
 */
class RSPY_PythonFunctionHolder {
   public:
    explicit RSPY_PythonFunctionHolder(nb::object function) : _function(std::move(function)) {}

    RSPY_PythonFunctionHolder(const RSPY_PythonFunctionHolder &) = delete;
    RSPY_PythonFunctionHolder &operator=(const RSPY_PythonFunctionHolder &) = delete;

    ~RSPY_PythonFunctionHolder() {
        // A holder can outlive the interpreter, and releasing a function once Python is going or
        // gone reaches into state that is being torn down, so the reference is given up instead.
        if (!Py_IsInitialized() || _isPythonFinishing()) {
            _function.release();
            return;
        }
        {
            std::lock_guard lock(_getHoldersMutex());
            _getHolders().erase(this);
        }
        drop();
    }

    /**
     * @brief Whether the function is still held.
     */
    [[nodiscard]] bool isHeld() const {
        std::lock_guard lock(_mutex);
        return _function.is_valid();
    }

    /**
     * @brief Whether the function can still be called.
     * @details Python kills any thread that takes the GIL once it starts finishing, and it does so
     * by unwinding the thread through whatever C++ frame asked, which ends the process. An engine
     * thread must read this before it takes the GIL, and leave the step undone when it reads false.
     */
    [[nodiscard]] bool isCallable() const {
        if (_isPythonFinishing()) return false;
        std::lock_guard lock(_mutex);
        return _function.is_valid();
    }

    /**
     * @brief Get the held function, none once it is dropped.
     */
    [[nodiscard]] nb::object getFunction() const {
        std::lock_guard lock(_mutex);
        return _function.is_valid() ? _function : nb::none();
    }

    /**
     * @brief Call the held function, returning none once it is dropped.
     */
    template <typename... Args>
    nb::object call(Args &&...args) {
        std::lock_guard lock(_mutex);
        if (!_function.is_valid()) return nb::none();
        return nb::cast<nb::callable>(_function)(std::forward<Args>(args)...);
    }

    /**
     * @brief Release the function under the GIL, leaving the holder empty.
     */
    void drop() {
        if (!Py_IsInitialized() || _isPythonFinishing()) return;
        // 1. The GIL is taken before the lock, since a call takes them in that order and taking
        //    them the other way round here would let the two wait on each other.
        // 2. The function is swapped out and left to die at the end of this call, since releasing
        //    it runs Python teardown that can reach back through this holder and ask for the lock.
        nb::gil_scoped_acquire gil;
        nb::object function;
        {
            std::lock_guard lock(_mutex);
            function = std::move(_function);
            _function = nb::object();
        }
    }

    /**
     * @brief Hold a function, registered so the interpreter can drop it on its way out.
     */
    static std::shared_ptr<RSPY_PythonFunctionHolder> make(nb::object function) {
        auto holder = std::make_shared<RSPY_PythonFunctionHolder>(std::move(function));
        std::lock_guard lock(_getHoldersMutex());
        _getHolders().insert(holder.get());
        return holder;
    }

    /**
     * @brief Drop every holder, registered with atexit once when the module is made.
     */
    static void dropAll() {
        std::unordered_set<RSPY_PythonFunctionHolder *> holders;
        {
            std::lock_guard lock(_getHoldersMutex());
            holders = _getHolders();
        }
        for (RSPY_PythonFunctionHolder *one : holders) one->drop();
    }

   private:
    mutable std::mutex _mutex;
    nb::object _function;

    /// Every live holder, dropped from here as each is destroyed.
    static std::unordered_set<RSPY_PythonFunctionHolder *> &_getHolders() {
        static std::unordered_set<RSPY_PythonFunctionHolder *> holders;
        return holders;
    }

    /// Guards the live holders.
    static std::mutex &_getHoldersMutex() {
        static std::mutex mutex;
        return mutex;
    }

    /// Whether Python has begun finishing, which it only names publicly from 3.13 on.
    static bool _isPythonFinishing() {
#if PY_VERSION_HEX >= 0x030D0000
        return Py_IsFinalizing() != 0;
#else
        return _Py_IsFinalizing() != 0;
#endif
    }
};

#endif  // RSPY_PYTHON_FUNCTION_HOLDER_H
