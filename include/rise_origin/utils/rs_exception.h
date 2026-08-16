// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_EXCEPTION_H
#define RS_EXCEPTION_H

#ifndef DISABLE_THROW
#define RS_THROW(exception) throw exception
#else
#define RS_THROW(exception) void()
#endif

#include <exception>
#include <string>

#include "rise_origin/utils/string/rs_format.h"

#define RS_MAKE_EXCEPTION(exception_name, exception_base)                              \
    class exception_name : public exception_base {                                     \
       private:                                                                        \
        std::string _message;                                                          \
                                                                                       \
       public:                                                                         \
        exception_name() = default;                                                    \
        explicit exception_name(const char* msg) : _message(msg) {}                    \
        explicit exception_name(std::string msg) : _message(std::move(msg)) {}         \
        explicit exception_name(const std::string_view& msg) : _message(msg) {}        \
        template <typename... Args>                                                    \
        explicit exception_name(fmt::format_string<Args...> formatter, Args&&... args) \
            : _message(fmt::format(formatter, std::forward<Args>(args)...)) {}         \
        virtual const char* name() const { return #exception_name; }                   \
        const char* what() const noexcept override { return _message.c_str(); }        \
    };

namespace rise {

/**
 *  @brief Base exception for all Rise exceptions.
 */
RS_MAKE_EXCEPTION(RS_BaseException, std::exception)

/*************************************************************************
 * Logic Exceptions
 *************************************************************************/

/**
 *  @brief Base exception for errors that live inside the code.
 *  @details The mistake is in the call itself, and every fact needed to avoid it was already in
 *  the caller's hands. Asking a vector holding 3 elements for index 5 is one: size() was readable
 *  on the line before, so the fix is to read it, not to try the call again. Nothing outside the
 *  program is involved, so a retry gives the same result and the code is what has to change.
 */
RS_MAKE_EXCEPTION(RS_LogicException, RS_BaseException)

/**
 *  @brief Exception thrown when a value passed to a call is wrong.
 */
RS_MAKE_EXCEPTION(RS_InvalidArgumentException, RS_LogicException)

/**
 *  @brief Exception thrown when an index or offset falls outside a container.
 */
RS_MAKE_EXCEPTION(RS_OutOfBoundsException, RS_InvalidArgumentException)

/**
 *  @brief Exception thrown when an object is not the requested type
 *         in a type-cast-like operation.
 */
RS_MAKE_EXCEPTION(RS_InvalidCastException, RS_InvalidArgumentException)

/**
 *  @brief Exception thrown when a value cannot become the target type
 *         in a value-conversion-like operation.
 */
RS_MAKE_EXCEPTION(RS_InvalidConversionException, RS_InvalidArgumentException)

/**
 *  @brief Exception thrown when a world characterization does not hold together,
 *         such as a constraint naming a body that was never added.
 */
RS_MAKE_EXCEPTION(RS_InvalidCharacterizationException, RS_LogicException)

/**
 *  @brief Exception thrown when a key or name is not present in a map-like
 *         or set-like container.
 */
RS_MAKE_EXCEPTION(RS_NotFoundException, RS_LogicException)

/**
 *  @brief Exception thrown when a key or name is already present in a map-like
 *         or set-like container.
 */
RS_MAKE_EXCEPTION(RS_DuplicateException, RS_LogicException)

/**
 *  @brief Exception thrown when the object is not in a state that allows the call.
 */
RS_MAKE_EXCEPTION(RS_InvalidOperationException, RS_LogicException)

/**
 *  @brief Exception thrown when an object is not in the initialized state
 *         but is being accessed.
 */
RS_MAKE_EXCEPTION(RS_UninitializedException, RS_InvalidOperationException)

/**
 *  @brief Exception thrown when an object is already in the initialized state
 *         but is being initialized again.
 */
RS_MAKE_EXCEPTION(RS_ReinitializedException, RS_InvalidOperationException)

/**
 *  @brief Exception thrown when an object has been freed, cancelled or finished
 *         but is being accessed.
 */
RS_MAKE_EXCEPTION(RS_ClosedException, RS_InvalidOperationException)

/**
 *  @brief Exception thrown when a call is made from a place that is not
 *         allowed to make it.
 */
RS_MAKE_EXCEPTION(RS_InvalidAccessException, RS_InvalidOperationException)

/**
 *  @brief Exception thrown when this build or this type never performs the call.
 */
RS_MAKE_EXCEPTION(RS_NotSupportedException, RS_LogicException)

/**
 *  @brief Exception thrown when a feature is not implemented.
 */
RS_MAKE_EXCEPTION(RS_NotImplementedException, RS_NotSupportedException)

/**
 *  @brief Exception thrown when a feature is deprecated and no longer supported.
 */
RS_MAKE_EXCEPTION(RS_DeprecatedFeatureException, RS_NotSupportedException)

/*************************************************************************
 * Runtime Exceptions
 *************************************************************************/

/**
 *  @brief Base exception for errors that live outside the code.
 *  @details The call was written correctly and failed because a system resource could not be
 *  taken or kept: memory from an allocator, a handle from the operating system, a socket from a
 *  peer, a context from the driver. Another process or the hardware decides these, so no amount
 *  of reading local state rules them out, and a retry or a fallback is a real answer.
 */
RS_MAKE_EXCEPTION(RS_RuntimeException, RS_BaseException)

/**
 *  @brief Exception thrown when a file or local device will not open, read or write.
 */
RS_MAKE_EXCEPTION(RS_IOException, RS_RuntimeException)

/**
 *  @brief Exception thrown when a host or device allocation fails.
 */
RS_MAKE_EXCEPTION(RS_MemoryException, RS_RuntimeException)

/**
 *  @brief Exception thrown when a host or device job fails.
 */
RS_MAKE_EXCEPTION(RS_ExecutionException, RS_RuntimeException)

/**
 *  @brief Exception thrown when a transfer across a network fails.
 */
RS_MAKE_EXCEPTION(RS_CommunicationException, RS_RuntimeException)

/**
 *  @brief Exception thrown when threads deadlock, will not start, or cannot take
 *         the requested affinity.
 */
RS_MAKE_EXCEPTION(RS_ConcurrencyException, RS_RuntimeException)

/**
 *  @brief Exception thrown when bytes or text read from outside will not decode.
 */
RS_MAKE_EXCEPTION(RS_SerializationException, RS_RuntimeException)

};  // namespace rise

#endif  // RS_EXCEPTION_H
