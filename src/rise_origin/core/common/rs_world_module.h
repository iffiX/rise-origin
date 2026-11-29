// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_MODULE_H
#define RS_WORLD_MODULE_H

#include <exception>
#include <memory>
#include <type_traits>
#include <utility>

#include "rise_origin/utils/meta/rs_constexpr.h"
#include "rise_origin/utils/rs_exception.h"

namespace rise {

template <typename T>
class RS_WorldModuleWeakReference;

/**
 * @brief Strong reference to a module, held by its spawner only.
 */
template <typename T>
class RS_WorldModuleReference {
   public:
    RS_WorldModuleReference() = default;

    explicit RS_WorldModuleReference(std::shared_ptr<T> module) : _module(std::move(module)) {}

    T *operator->() const { return _module.get(); }

    T &operator*() const { return *_module; }

    explicit operator bool() const { return _module != nullptr; }

    [[nodiscard]] const std::shared_ptr<T> &get() const { return _module; }

    /**
     * @brief Give the module up.
     */
    void reset() { _module.reset(); }

   private:
    std::shared_ptr<T> _module;
};

/**
 * @brief Weak reference to a module, the only kind a module holds on another.
 */
template <typename T>
class RS_WorldModuleWeakReference {
   public:
    RS_WorldModuleWeakReference() = default;

    RS_WorldModuleWeakReference(const RS_WorldModuleReference<T> &reference)
        : _module(reference.get()) {}

    RS_WorldModuleWeakReference(const std::shared_ptr<T> &module) : _module(module) {}

    RS_WorldModuleWeakReference(std::weak_ptr<T> module) : _module(std::move(module)) {}

    /**
     * @brief The module, empty when it is gone.
     */
    [[nodiscard]] std::shared_ptr<T> lock() const { return _module.lock(); }

    /**
     * @brief Give the module up.
     */
    void reset() { _module.reset(); }

   private:
    std::weak_ptr<T> _module;
};

/**
 * @brief Base of every module, the classes that become Distributed Modules of rise-world when
 *        the world is distributed.
 */
template <typename Derived>
class RS_WorldModule : public std::enable_shared_from_this<Derived> {
   public:
    virtual ~RS_WorldModule() = default;

    /**
     * @brief Weak reference to this module.
     */
    RS_WorldModuleWeakReference<Derived> self() {
        return RS_WorldModuleWeakReference<Derived>(this->weak_from_this());
    }
};

/**
 * @brief Result of a call on a module, already finished when it is made. get() returns the value
 *        or rethrows what the method threw.
 */
template <typename T>
class RS_WorldModuleFuture {
   public:
    using ReturnType = T;

    RS_WorldModuleFuture() = default;

    explicit RS_WorldModuleFuture(T value) : _value(std::move(value)), _is_valid(true) {}

    explicit RS_WorldModuleFuture(std::exception_ptr exception)
        : _exception(std::move(exception)), _is_valid(true) {}

    [[nodiscard]] bool isValid() const { return _is_valid; }

    [[nodiscard]] bool isFinished() const { return _is_valid; }

    void wait() const {}

    T get() {
        if (!_is_valid) RS_THROW(RS_UninitializedException("Module future not initialized"));
        if (_exception) std::rethrow_exception(_exception);
        return std::move(_value);
    }

   private:
    T _value{};
    std::exception_ptr _exception;
    bool _is_valid = false;
};

template <>
class RS_WorldModuleFuture<void> {
   public:
    using ReturnType = void;

    RS_WorldModuleFuture() = default;

    explicit RS_WorldModuleFuture(bool) : _is_valid(true) {}

    explicit RS_WorldModuleFuture(std::exception_ptr exception)
        : _exception(std::move(exception)), _is_valid(true) {}

    [[nodiscard]] bool isValid() const { return _is_valid; }

    [[nodiscard]] bool isFinished() const { return _is_valid; }

    void wait() const {}

    void get() {
        if (!_is_valid) RS_THROW(RS_UninitializedException("Module future not initialized"));
        if (_exception) std::rethrow_exception(_exception);
    }

   private:
    std::exception_ptr _exception;
    bool _is_valid = false;
};

/**
 * @brief Lock a weak reference for one call.
 * @throws RS_CommunicationException when the module is gone.
 */
template <typename T>
std::shared_ptr<T> rsLockModule(const RS_WorldModuleWeakReference<T> &reference) {
    std::shared_ptr<T> locked = reference.lock();
    if (!locked) RS_THROW(RS_CommunicationException("Module is gone"));
    return locked;
}

/**
 * @brief Run the method on the locked module and put its value or its exception in a future.
 */
template <typename R, typename T, typename Method, typename... Params>
RS_WorldModuleFuture<R>
rsRunLockedMethod(const std::shared_ptr<T> &module, Method method, Params &&...args) {
    try {
        if constexpr (std::is_void_v<R>) {
            ((*module).*method)(std::forward<Params>(args)...);
            return RS_WorldModuleFuture<void>(true);
        } else {
            return RS_WorldModuleFuture<R>(((*module).*method)(std::forward<Params>(args)...));
        }
    } catch (...) {
        return RS_WorldModuleFuture<R>(std::current_exception());
    }
}

/**
 * @brief Run the method on the locked module, taking the arguments in the method's own parameter
 *        types.
 */
template <typename T, typename U, typename R, typename... Params>
RS_WorldModuleFuture<R> rsRunModuleMethod(
    const std::shared_ptr<T> &module,
    R (U::*method)(Params...),
    typename RS_TypeIdentity<Params>::type... args
) {
    return rsRunLockedMethod<R, T, decltype(method), Params...>(
        module, method, std::forward<Params>(args)...
    );
}

template <typename T, typename U, typename R, typename... Params>
RS_WorldModuleFuture<R> rsRunModuleMethod(
    const std::shared_ptr<T> &module,
    R (U::*method)(Params...) const,
    typename RS_TypeIdentity<Params>::type... args
) {
    return rsRunLockedMethod<R, T, decltype(method), Params...>(
        module, method, std::forward<Params>(args)...
    );
}

/// Call a method on a module and return a future of its result. Throws RS_CommunicationException
/// if the module is gone.
#define RS_MODULE_ASYNC(reference, method, ...)                               \
    rsRunModuleMethod(                                                        \
        rsLockModule(reference),                                              \
        &std::remove_reference_t<decltype(*rsLockModule(reference))>::method, \
        ##__VA_ARGS__                                                         \
    )

/// Post a report to a module and drop the future. Throws RS_CommunicationException if the module
/// is gone.
#define RS_MODULE_POST(reference, method, ...) \
    static_cast<void>(RS_MODULE_ASYNC(reference, method, ##__VA_ARGS__))

/// Call a method on a module and return its result. Throws RS_CommunicationException if the
/// module is gone.
#define RS_MODULE_SYNC(reference, method, ...) \
    RS_MODULE_ASYNC(reference, method, ##__VA_ARGS__).get()

}  // namespace rise

#endif  // RS_WORLD_MODULE_H
