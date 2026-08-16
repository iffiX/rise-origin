// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RSPY_VECTOR_VIEW_H
#define RSPY_VECTOR_VIEW_H

#include <algorithm>
#include <cstddef>
#include <vector>

#include "common/rspy_nanobind.h"
#include "common/rspy_traits.h"

/**
 * @brief Type-erased operations over one element type, so one Python view class serves every
 * vector.
 */
struct RSPY_VectorViewOps {
    std::size_t (*size)(void *);
    nb::object (*get)(const nb::object &, void *, std::size_t);
    void (*set)(void *, std::size_t, const nb::object &);
    void (*insert)(void *, std::size_t, const nb::object &);
    void (*erase)(void *, std::size_t);
    void (*clear)(void *);
};

/**
 * @brief A live write through list view over a std::vector member, pinned to its owning object. A
 * nested element yields a recursive subview over the inner vector, sharing the same owner.
 */
struct RSPY_VectorView {
    nb::object owner;
    void *target;
    const RSPY_VectorViewOps *ops;
};

/**
 * @brief Build a std::vector<E> from a Python iterable, recursing into nested vectors.
 * @param items The Python iterable of elements.
 */
template <typename E>
std::vector<E> rspyBuildVector(const nb::handle &items) {
    std::vector<E> out;
    for (nb::handle item : items) {
        if constexpr (RSPY_IsVector<E>::value) {
            out.push_back(rspyBuildVector<typename E::value_type>(item));
        } else {
            out.push_back(nb::cast<E>(nb::borrow<nb::object>(item)));
        }
    }
    return out;
}

/**
 * @brief The operations table for a vector of element type E, built once per E.
 */
template <typename E>
const RSPY_VectorViewOps &rspyGetVectorViewOps() {
    static const RSPY_VectorViewOps ops = {
        [](void *t) { return static_cast<std::vector<E> *>(t)->size(); },
        [](const nb::object &owner, void *t, std::size_t i) -> nb::object {
            auto &v = *static_cast<std::vector<E> *>(t);
            if constexpr (RSPY_IsVector<E>::value) {
                return nb::cast(
                    RSPY_VectorView{owner, &v[i], &rspyGetVectorViewOps<typename E::value_type>()}
                );
            } else if constexpr (std::is_same_v<E, std::string>) {
                return nb::cast(v[i]);
            } else {
                return nb::cast(&v[i], nb::rv_policy::reference_internal, owner);
            }
        },
        [](void *t, std::size_t i, const nb::object &value) {
            auto &v = *static_cast<std::vector<E> *>(t);
            if constexpr (RSPY_IsVector<E>::value) {
                v[i] = rspyBuildVector<typename E::value_type>(value);
            } else {
                v[i] = nb::cast<E>(value);
            }
        },
        [](void *t, std::size_t i, const nb::object &value) {
            auto &v = *static_cast<std::vector<E> *>(t);
            if constexpr (RSPY_IsVector<E>::value) {
                v.insert(v.begin() + i, rspyBuildVector<typename E::value_type>(value));
            } else {
                v.insert(v.begin() + i, nb::cast<E>(value));
            }
        },
        [](void *t, std::size_t i) {
            auto &v = *static_cast<std::vector<E> *>(t);
            v.erase(v.begin() + i);
        },
        [](void *t) { static_cast<std::vector<E> *>(t)->clear(); },
    };
    return ops;
}

/**
 * @brief Register the single vector view class. Called once during module init.
 * @param m The module to register into.
 */
inline void rspyRegisterVectorView(nb::module_ &m) {
    auto norm = [](nb::ssize_t i, std::size_t n) -> std::size_t {
        if (i < 0) i += static_cast<nb::ssize_t>(n);
        if (i < 0 || static_cast<std::size_t>(i) >= n) throw nb::index_error();
        return static_cast<std::size_t>(i);
    };
    auto to_list = [](RSPY_VectorView &self) {
        nb::list out;
        std::size_t n = self.ops->size(self.target);
        for (std::size_t i = 0; i < n; i++) out.append(self.ops->get(self.owner, self.target, i));
        return out;
    };
    nb::class_<RSPY_VectorView>(m, "RSVectorView")
        .def("__len__", [](RSPY_VectorView &self) { return self.ops->size(self.target); })
        .def(
            "__getitem__",
            [norm](RSPY_VectorView &self, nb::ssize_t i) {
                return self.ops->get(self.owner, self.target, norm(i, self.ops->size(self.target)));
            }
        )
        .def(
            "__setitem__",
            [norm](RSPY_VectorView &self, nb::ssize_t i, const nb::object &value) {
                self.ops->set(self.target, norm(i, self.ops->size(self.target)), value);
            }
        )
        .def(
            "__delitem__",
            [norm](RSPY_VectorView &self, nb::ssize_t i) {
                self.ops->erase(self.target, norm(i, self.ops->size(self.target)));
            }
        )
        .def("__iter__", [to_list](RSPY_VectorView &self) { return nb::iter(to_list(self)); })
        .def(
            "append",
            [](RSPY_VectorView &self, const nb::object &value) {
                self.ops->insert(self.target, self.ops->size(self.target), value);
            }
        )
        .def(
            "extend",
            [](RSPY_VectorView &self, const nb::iterable &items) {
                for (nb::handle item : items) {
                    self.ops->insert(
                        self.target, self.ops->size(self.target), nb::borrow<nb::object>(item)
                    );
                }
            }
        )
        .def(
            "insert",
            [](RSPY_VectorView &self, nb::ssize_t i, const nb::object &value) {
                std::size_t n = self.ops->size(self.target);
                self.ops->insert(self.target, i < 0 ? 0 : std::min<std::size_t>(i, n), value);
            }
        )
        .def("clear", [](RSPY_VectorView &self) { self.ops->clear(self.target); })
        .def(
            "__eq__",
            [to_list](RSPY_VectorView &self, const nb::object &other) {
                return to_list(self).equal(other);
            }
        )
        .def("__repr__", [to_list](RSPY_VectorView &self) { return nb::repr(to_list(self)); });
}

/**
 * @brief Bind a std::vector member as a live write through view: the getter returns a view pinned
 * to the owner, the setter rebuilds the vector from an iterable. For value elements, not RSC
 * vectors.
 * @param cls The class to add the property to.
 * @param name The property name.
 * @param member Pointer to the vector member.
 */
template <typename PyClass, typename C, typename E>
void rspyBindVector(PyClass &cls, const char *name, std::vector<E> C::*member) {
    cls.def_prop_rw(
        name,
        [member](nb::object self) {
            std::vector<E> &v = nb::cast<C &>(self).*member;
            return RSPY_VectorView{self, &v, &rspyGetVectorViewOps<E>()};
        },
        [member](C &c, const nb::handle &items) { c.*member = rspyBuildVector<E>(items); }
    );
}

/**
 * @brief Bind a flat std::vector member as a zero-copy writable numpy view, replaced by memcpy on
 * set. The view pins the owning RSC Python object so the buffer stays valid.
 * @param cls The class to add the property to.
 * @param name The property name.
 * @param member Pointer to the vector member.
 */
template <typename PyClass, typename C, typename E>
void rspyBindVectorAsArrayView(PyClass &cls, const char *name, std::vector<E> C::*member) {
    using U = typename RSPY_NumpyElement<E>::type;
    cls.def_prop_rw(
        name,
        [member](nb::object self) {
            std::vector<E> &v = nb::cast<C &>(self).*member;
            size_t size = v.size();
            return nb::ndarray<nb::numpy, U, nb::ndim<1>>(
                reinterpret_cast<U *>(v.data()), {size}, self
            );
        },
        [member](C &c, nb::object value) {
            std::vector<E> &v = c.*member;
            nb::ndarray<U, nb::ndim<1>, nb::c_contig> arr;
            if (nb::try_cast(value, arr)) {
                v.resize(static_cast<std::size_t>(arr.shape(0)));
                std::memcpy(v.data(), arr.data(), v.size() * sizeof(E));
            } else {
                v.clear();
                for (nb::handle item : value) {
                    v.push_back(static_cast<E>(nb::cast<U>(item)));
                }
            }
        }
    );
}

#endif  // RSPY_VECTOR_VIEW_H
