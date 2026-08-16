// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RSPY_RSC_SERIALIZE_H
#define RSPY_RSC_SERIALIZE_H

#include <cstdint>
#include <stdexcept>
#include <utility>

#include "common/rspy_nanobind.h"
#include "common/rspy_traits.h"

/**
 * @brief The pickle __getstate__ state, the archive bytes as an owning numpy array.
 */
template <typename T>
nb::ndarray<nb::numpy, uint8_t, nb::ndim<1>> rspySerializeRSC(const T &rsc) {
    RS_Bytes bytes;
    if constexpr (RSPY_IsVariant<T>::value) {
        rsc.visit([&bytes](const auto &held) { bytes = RS_RSCArchive::toBytesAny(held); });
    } else {
        bytes = RS_RSCArchive::toBytes(rsc);
    }
    auto *owner = new RS_Bytes(std::move(bytes));
    size_t size = static_cast<size_t>(owner->size());
    nb::capsule deleter(owner, [](void *pointer) noexcept {
        delete static_cast<RS_Bytes *>(pointer);
    });
    return nb::ndarray<nb::numpy, uint8_t, nb::ndim<1>>(owner->ptr(), {size}, deleter);
}

/**
 * @brief Deserialize an RSC node or variant from the pickle state, read zero copy.
 */
template <typename T>
T rspyDeserializeRSC(nb::ndarray<const uint8_t, nb::ndim<1>, nb::c_contig> state) {
    RS_BytesView view(
        reinterpret_cast<const RByte *>(state.data()), static_cast<RBigSize>(state.size())
    );
    if constexpr (RSPY_IsVariant<T>::value) {
        auto node = RS_RSCArchive::fromBytesAny(view);
        T variant;
        if (!RS_RSCRegistry::tryAssign(variant, node)) {
            throw std::runtime_error("Pickled RSC type is not valid for this variant");
        }
        return variant;
    } else {
        return RS_RSCArchive::fromBytes<T>(view);
    }
}

#endif  // RSPY_RSC_SERIALIZE_H
