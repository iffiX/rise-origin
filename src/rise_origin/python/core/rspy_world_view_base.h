// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RSPY_WORLD_VIEW_BASE_H
#define RSPY_WORLD_VIEW_BASE_H

#include <cstddef>
#include <functional>
#include <initializer_list>
#include <memory>
#include <utility>

#include "common/rspy_ndarray.h"
#include "rise_origin/utils/memory/rs_device.h"

/**
 * @brief A per-callback validity flag, invalidated when the callback returns so stale views raise.
 */
class RSPY_WorldCallbackScope {
   public:
    [[nodiscard]] bool isValid() const { return _is_valid; }
    void invalidate() { _is_valid = false; }

   private:
    bool _is_valid = true;
};

/**
 * @brief Shared guarded-view state for the record and signal wrappers: the buffer device and scope.
 */
class RSPY_WorldViewBase {
   protected:
    rise::RS_DeviceLocation _device;
    std::shared_ptr<RSPY_WorldCallbackScope> _scope;

    RSPY_WorldViewBase(
        const rise::RS_DeviceLocation &device,
        std::shared_ptr<RSPY_WorldCallbackScope> scope
    )
        : _device(device), _scope(std::move(scope)) {}

    template <typename T>
    [[nodiscard]] RSPY_NdArray
    _view(const T *ptr, std::initializer_list<size_t> shape, bool is_writable) const {
        return RSPY_NdArray(ptr, shape, is_writable, _device, _makeValidator());
    }

    template <typename T>
    [[nodiscard]] RSPY_NdArray _empty() const {
        return _view(static_cast<const T *>(nullptr), {0}, false);
    }

   private:
    [[nodiscard]] std::function<bool()> _makeValidator() const {
        return [scope = _scope]() { return scope->isValid(); };
    }
};

/**
 * @brief Base for record wrappers, whose fields hand out read-only views.
 */
class RSPY_WorldRecordBase : public RSPY_WorldViewBase {
   protected:
    using RSPY_WorldViewBase::RSPY_WorldViewBase;

    template <typename T>
    [[nodiscard]] RSPY_NdArray _ro(const T *ptr, size_t size) const {
        return _view(ptr, {size}, false);
    }

    template <typename T>
    [[nodiscard]] RSPY_NdArray _ro(const T *ptr, size_t n, size_t dim) const {
        return _view(ptr, {n, dim}, false);
    }

    template <typename T>
    [[nodiscard]] RSPY_NdArray _ro(const T *ptr, std::initializer_list<size_t> shape) const {
        return _view(ptr, shape, false);
    }
};

/**
 * @brief Base for signal wrappers, whose fields hand out writable views.
 */
class RSPY_WorldSignalBase : public RSPY_WorldViewBase {
   protected:
    using RSPY_WorldViewBase::RSPY_WorldViewBase;

    template <typename T>
    [[nodiscard]] RSPY_NdArray _rw(const T *ptr, size_t size) const {
        return _view(ptr, {size}, true);
    }

    template <typename T>
    [[nodiscard]] RSPY_NdArray _rw(const T *ptr, size_t n, size_t dim) const {
        return _view(ptr, {n, dim}, true);
    }

    template <typename T>
    [[nodiscard]] RSPY_NdArray _rw(const T *ptr, std::initializer_list<size_t> shape) const {
        return _view(ptr, shape, true);
    }
};

#endif  // RSPY_WORLD_VIEW_BASE_H
