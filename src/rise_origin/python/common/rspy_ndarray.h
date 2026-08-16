// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RSPY_NDARRAY_H
#define RSPY_NDARRAY_H

#include <cstdint>
#include <functional>
#include <initializer_list>
#include <stdexcept>
#include <utility>
#include <vector>

#include "common/rspy_nanobind.h"
#include "rise_origin/utils/memory/rs_device.h"

/**
 * @brief A guarded, zero-copy view of an engine buffer, materialized on demand as numpy or pytorch.
 */
class RSPY_NdArray {
   public:
    /**
     * @brief Construct a view of the given shape over the buffer.
     * @param ptr The buffer start.
     * @param shape The extent along each dimension.
     * @param is_writable Whether Python may write through the view, true for signals.
     * @param device Where the buffer lives, host or a compute device.
     * @param validator Reports whether the owning callback is still running.
     */
    template <typename T>
    RSPY_NdArray(
        const T *ptr,
        std::initializer_list<size_t> shape,
        bool is_writable,
        const rise::RS_DeviceLocation &device,
        std::function<bool()> validator
    )
        : _ptr(const_cast<void *>(static_cast<const void *>(ptr))),
          _shape(shape),
          _dtype(nb::dtype<T>()),
          _is_writable(is_writable),
          _device(device),
          _validator(std::move(validator)) {}

    /**
     * @brief Materialize as a numpy array. Host buffers only.
     */
    [[nodiscard]] nb::object numpy() const {
        _check();
        if (_device.type != rise::RSE_DEVICE_TYPE_CPU) {
            throw std::runtime_error(
                "rise-origin: this is a device buffer; use .pytorch() to get a tensor, .numpy() is "
                "host only."
            );
        }
        return _materialize<nb::numpy>();
    }

    /**
     * @brief Materialize as a pytorch tensor, on whichever device the buffer lives.
     */
    [[nodiscard]] nb::object pytorch() const {
        _check();
        return _materialize<nb::pytorch>();
    }

   private:
    void *_ptr;
    std::vector<size_t> _shape;
    nb::dlpack::dtype _dtype;
    bool _is_writable;
    rise::RS_DeviceLocation _device;
    std::function<bool()> _validator;

    /// @brief Raise if the owning callback has already returned.
    void _check() const {
        if (!_validator()) {
            throw std::runtime_error(
                "rise-origin: this array view is only valid inside the callback it was passed to; "
                "it was invalidated when the callback returned. Copy it inside the callback "
                "(.numpy().copy() or .pytorch().clone()) to keep it."
            );
        }
    }

    /// @brief The dlpack device type for the buffer's location.
    [[nodiscard]] int _deviceType() const {
        return _device.type == rise::RSE_DEVICE_TYPE_CUDA ? nb::device::cuda::value
                                                          : nb::device::cpu::value;
    }

    /// @brief Build the framework array over the buffer, non-owning, read-only unless writable.
    template <typename Framework>
    [[nodiscard]] nb::object _materialize() const {
        static char empty;
        void *data = _ptr != nullptr ? _ptr : &empty;
        nb::capsule owner(data, [](void *) noexcept {});
        int device_type = _deviceType();
        int device_id = static_cast<int>(_device.id < 0 ? 0 : _device.id);
        if (_is_writable) {
            return nb::cast(
                nb::ndarray<Framework>(
                    data,
                    _shape.size(),
                    _shape.data(),
                    owner,
                    nullptr,
                    _dtype,
                    device_type,
                    device_id
                )
            );
        }
        return nb::cast(
            nb::ndarray<Framework, nb::ro>(
                data, _shape.size(), _shape.data(), owner, nullptr, _dtype, device_type, device_id
            )
        );
    }
};

/**
 * @brief Register the guarded ndarray view type. Called once during module init.
 * @param m The module to register into.
 */
inline void rspyRegisterNdArray(nb::module_ &m) {
    nb::class_<RSPY_NdArray>(m, "RS_NdArray")
        .def("numpy", &RSPY_NdArray::numpy)
        .def("pytorch", &RSPY_NdArray::pytorch);
}

#endif  // RSPY_NDARRAY_H
