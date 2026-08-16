// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RSPY_RSC_VEC_H
#define RSPY_RSC_VEC_H

#include <algorithm>
#include <cstddef>

#include "common/rspy_nanobind.h"
#include "common/rspy_traits.h"
#include "common/rspy_variant.h"

/**
 * @brief Register an RSCVec specialization as an opaque, write through, list like Python type.
 * Variant elements unwrap to their held alternative; concrete RSC elements share by object
 * identity.
 * @param scope The scope to register the type into.
 * @param name The Python type name.
 */
template <typename T>
nb::class_<rise::rsc::RSC_Base::RSCVec<T>> rspyBindRSCVec(nb::handle scope, const char *name) {
    using Vec = rise::rsc::RSC_Base::RSCVec<T>;
    using Ref = rise::rsc::RSC_Base::RSCRef<T>;
    // Variant elements store by value, concrete RSC elements store the wrapper's shared pointer.
    auto push = [](Vec &v, const nb::object &value) {
        if constexpr (RSPY_IsVariant<T>::value) {
            if (nb::isinstance<T>(value)) {
                v.push_back(nb::cast<T>(value));
            } else {
                T held;
                rspyVariantSet(held, value);
                v.push_back(held);
            }
        } else {
            v.push_back(Ref(nb::cast<std::shared_ptr<T>>(value)));
        }
    };
    auto set = [](Vec &v, std::size_t i, const nb::object &value) {
        if constexpr (RSPY_IsVariant<T>::value) {
            if (nb::isinstance<T>(value)) {
                v[i] = nb::cast<T>(value);
            } else {
                T held;
                rspyVariantSet(held, value);
                v[i] = held;
            }
        } else {
            v.setRef(i, Ref(nb::cast<std::shared_ptr<T>>(value)));
        }
    };
    auto read = [](nb::handle parent, Vec &v, std::size_t i) -> nb::object {
        if constexpr (RSPY_IsVariant<T>::value) {
            return rspyVariantGet(v[i]);
        } else {
            return nb::cast(v.ref(i).shared());
        }
    };
    auto norm = [](nb::ssize_t i, std::size_t n) -> std::size_t {
        if (i < 0) {
            i += static_cast<nb::ssize_t>(n);
        }
        if (i < 0 || static_cast<std::size_t>(i) >= n) {
            throw nb::index_error();
        }
        return static_cast<std::size_t>(i);
    };
    auto insertAt = [](Vec &v, std::size_t i, const nb::object &value) {
        if constexpr (RSPY_IsVariant<T>::value) {
            if (nb::isinstance<T>(value)) {
                v.insert(i, nb::cast<T>(value));
            } else {
                T held;
                rspyVariantSet(held, value);
                v.insert(i, held);
            }
        } else {
            v.insertRef(i, Ref(nb::cast<std::shared_ptr<T>>(value)));
        }
    };

    nb::class_<Vec> cls(scope, name);
    cls.def(nb::init<>());
    cls.def("__init__", [push](Vec *self, const nb::iterable &items) {
        new (self) Vec();
        for (nb::handle item : items) {
            push(*self, nb::borrow<nb::object>(item));
        }
    });
    cls.def("__len__", [](const Vec &v) { return v.size(); });
    cls.def("__getitem__", [read, norm](nb::object self, nb::ssize_t i) {
        Vec &v = nb::cast<Vec &>(self);
        return read(self, v, norm(i, v.size()));
    });
    cls.def("__setitem__", [set, norm](Vec &v, nb::ssize_t i, const nb::object &value) {
        set(v, norm(i, v.size()), value);
    });
    cls.def("__delitem__", [norm](Vec &v, nb::ssize_t i) { v.erase(norm(i, v.size())); });
    cls.def("__iter__", [read](nb::object self) {
        Vec &v = nb::cast<Vec &>(self);
        nb::list out;
        for (std::size_t i = 0; i < v.size(); i++) {
            out.append(read(self, v, i));
        }
        return nb::iter(out);
    });
    cls.def("append", [push](Vec &v, const nb::object &value) { push(v, value); });
    cls.def("extend", [push](Vec &v, const nb::iterable &items) {
        for (nb::handle item : items) {
            push(v, nb::borrow<nb::object>(item));
        }
    });
    cls.def("insert", [insertAt](Vec &v, nb::ssize_t i, const nb::object &value) {
        insertAt(v, i < 0 ? 0 : std::min<std::size_t>(i, v.size()), value);
    });
    cls.def("clear", [](Vec &v) { v.clear(); });
    nb::implicitly_convertible<nb::iterable, Vec>();
    return cls;
}

#endif  // RSPY_RSC_VEC_H
