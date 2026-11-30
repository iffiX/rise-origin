// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RSPY_VARIANT_H
#define RSPY_VARIANT_H

#include <stdexcept>

#include "common/rspy_nanobind.h"

/**
 * @brief Read an RS_Variant field as its held alternative by reference, or None when empty. The
 * returned object references memory of the field's owner, so the getter that returns it is bound
 * with nb::keep_alive<0, 1>.
 * @param v The variant field.
 */
template <typename... Alternatives>
nb::object rspyVariantGet(RS_Variant<Alternatives...> &v) {
    if (v.index() == RS_NULL_INDEX) {
        return nb::none();
    }
    nb::object result = nb::none();
    v.visit([&](auto &held) { result = nb::cast(&held, nb::rv_policy::reference); });
    return result;
}

/**
 * @brief Assign arg to the variant when it matches alternative Alt.
 * @param v The variant field.
 * @param arg The Python value to assign.
 * @return True when arg matched Alt and was assigned.
 */
template <typename Alt, typename... Alternatives>
bool rspyVariantTryAssign(RS_Variant<Alternatives...> &v, nb::object arg) {
    if (nb::isinstance<Alt>(arg)) {
        v = nb::cast<Alt>(arg);
        return true;
    }
    return false;
}

/**
 * @brief Assign a Python value to a variant field, dispatching on the concrete alternative type.
 * @param v The variant field.
 * @param arg The Python value to assign.
 */
template <typename... Alternatives>
void rspyVariantSet(RS_Variant<Alternatives...> &v, nb::object arg) {
    bool ok = false;
    ((ok = ok || rspyVariantTryAssign<Alternatives, Alternatives...>(v, arg)), ...);
    if (!ok) {
        throw std::runtime_error("Unsupported type assigned to variant field");
    }
}

/**
 * @brief Register each alternative as implicitly convertible to its variant, so a builder can be
 * passed wherever the variant is expected, such as handle.add_entity(StructureVoxel(...)).
 */
template <typename... Alternatives>
void rspyRegisterVariantConversions(const RS_Variant<Alternatives...> *) {
    (nb::implicitly_convertible<Alternatives, RS_Variant<Alternatives...>>(), ...);
}

#endif  // RSPY_VARIANT_H
