// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RSPY_OPTIONAL_H
#define RSPY_OPTIONAL_H

#include "common/rspy_nanobind.h"

/**
 * @brief Read an RS_Optional field as its value, or None when empty.
 * @param o The optional field.
 */
template <typename T>
nb::object rspyOptionalGet(const RS_Optional<T> &o) {
    return o.empty() ? nb::none() : nb::cast(o.get());
}

/**
 * @brief Assign a Python value to an RS_Optional field, clearing it when None.
 * @param o The optional field.
 * @param arg The Python value to assign, or None.
 */
template <typename T>
void rspyOptionalSet(RS_Optional<T> &o, nb::object arg) {
    if (arg.is_none()) {
        o.reset();
    } else {
        o = nb::cast<T>(arg);
    }
}

#endif  // RSPY_OPTIONAL_H
