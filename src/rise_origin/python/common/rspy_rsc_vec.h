// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RSPY_RSC_VEC_H
#define RSPY_RSC_VEC_H

#include <algorithm>
#include <cstddef>

#include "common/rspy_nanobind.h"

/**
 * @brief Register an RSCVec specialization as an opaque, write through, list like Python type. An
 * element is its node. Appending or assigning a Python object shares that object's node, and a
 * read returns the Python object of the node.
 * @tparam T The element type, the abstract base of the allowed types when Allowed is given.
 * @tparam Allowed The variant listing the types the vector accepts, void for a vector of one type.
 * @param scope The scope to register the type into.
 * @param name The Python type name.
 */
template <typename T, typename Allowed = void>
nb::class_<rise::rsc::RSC_Base::RSCVec<T, Allowed>>
rspyBindRSCVec(nb::handle scope, const char *name) {
    using Vec = rise::rsc::RSC_Base::RSCVec<T, Allowed>;
    using Ref = rise::rsc::RSC_Base::RSCRef<T>;
    auto push = [](Vec &v, const nb::object &value) {
        v.push_back(Ref(nb::cast<std::shared_ptr<T>>(value)));
    };
    auto set = [](Vec &v, std::size_t i, const nb::object &value) {
        v.setRef(i, Ref(nb::cast<std::shared_ptr<T>>(value)));
    };
    auto read = [](Vec &v, std::size_t i) -> nb::object { return nb::cast(v.ref(i).shared()); };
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
        v.insertRef(i, Ref(nb::cast<std::shared_ptr<T>>(value)));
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
    cls.def("__getitem__", [read, norm](Vec &v, nb::ssize_t i) {
        return read(v, norm(i, v.size()));
    });
    cls.def("__setitem__", [set, norm](Vec &v, nb::ssize_t i, const nb::object &value) {
        set(v, norm(i, v.size()), value);
    });
    cls.def("__delitem__", [norm](Vec &v, nb::ssize_t i) { v.erase(norm(i, v.size())); });
    cls.def("__iter__", [read](Vec &v) {
        nb::list out;
        for (std::size_t i = 0; i < v.size(); i++) {
            out.append(read(v, i));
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
