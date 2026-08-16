// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RSPY_RSC_CLASS_H
#define RSPY_RSC_CLASS_H

#include <memory>
#include <string>

#include "common/rspy_nanobind.h"
#include "common/rspy_rsc_serialize.h"

/**
 * @brief Create a nb::class_ for an RSC type with a shared holder, attaching pickle, copy, and file
 * methods. Abstract bases and non RSC types skip the extra methods, so it is safe for every
 * binding.
 * @param m The module to register into.
 * @param name The Python type name.
 */
template <typename T, typename... Options>
nb::class_<T, Options...> rspyRSC(nb::module_ &m, const char *name) {
    nb::class_<T, Options...> cls(m, name);
    if constexpr (!std::is_abstract_v<T>) {
        cls.def("__getstate__", [](const T &self) { return rspySerializeRSC(self); });
        cls.def(
            "__setstate__",
            [](T &self, nb::ndarray<const uint8_t, nb::ndim<1>, nb::c_contig> state) {
                new (&self) T(rspyDeserializeRSC<T>(state));
            }
        );
        if constexpr (std::is_base_of_v<RSC_Base, T>) {
            cls.def(
                "shallow_copy",
                [](nb::object self, const nb::kwargs &overrides) {
                    nb::object copy = nb::cast(T(nb::cast<T &>(self)));
                    for (auto item : overrides) {
                        std::string key = nb::cast<std::string>(item.first);
                        if (!nb::hasattr(copy, key.c_str())) {
                            throw nb::type_error(("unknown field '" + key + "'").c_str());
                        }
                        nb::setattr(copy, key.c_str(), nb::borrow<nb::object>(item.second));
                    }
                    return copy;
                },
                R"doc(
            Copy this characterization while sharing its sub RSC children.

            The copy and the original point at the same child nodes, so mutating a shared child
            shows in both. Pass field=value keyword arguments to override fields on the copy.
        )doc"
            );
            cls.def(
                "deep_copy",
                [](nb::object self, const nb::kwargs &overrides) {
                    auto deep = nb::cast<T &>(self).deepCopy();
                    nb::object copy = nb::cast(T(*std::static_pointer_cast<T>(deep.shared())));
                    for (auto item : overrides) {
                        std::string key = nb::cast<std::string>(item.first);
                        if (!nb::hasattr(copy, key.c_str())) {
                            throw nb::type_error(("unknown field '" + key + "'").c_str());
                        }
                        nb::setattr(copy, key.c_str(), nb::borrow<nb::object>(item.second));
                    }
                    return copy;
                },
                R"doc(
            Copy this characterization and all its sub RSC children independently.

            A node shared by several parents is copied once, so the sharing structure is preserved.
            Pass field=value keyword arguments to override fields on the copy.
        )doc"
            );
            cls.def(
                "save",
                [](const T &self, const std::string &path, bool is_compressing) {
                    RS_RSCFile::save(self, path, is_compressing);
                },
                nb::arg("path"),
                nb::arg("is_compressing") = true,
                R"doc(
            Save to a durable file, the format chosen by the path extension.

            A .rsct path writes readable JSON text; a .rscb path writes compact binary. The two
            formats are interchangeable and carry the same data.

            Args:
                path: The destination path, .rsct for text or .rscb for binary.
                is_compressing: Whether the binary format compresses its fields, ignored for text.
        )doc"
            );
            cls.def_static(
                "load",
                [](const std::string &path) { return RS_RSCFile::load<T>(path); },
                nb::arg("path"),
                R"doc(
            Load from a durable file, the format chosen by the path extension.

            Reads a .rsct (JSON text) or .rscb (binary) file and verifies it holds this type.
        )doc"
            );
        }
    }
    return cls;
}

namespace nanobind {

namespace detail {

/**
 * @brief Bind an embedded RSCRef as its referenced object or None. Assigning stores the wrapper's
 * shared pointer, so object identity means sharing, and reading returns that same wrapper.
 */
template <typename T>
struct type_caster<rise::rsc::RSC_Base::RSCRef<T>> {
    using RefType = rise::rsc::RSC_Base::RSCRef<T>;
    using Caster = make_caster<std::shared_ptr<T>>;
    NB_TYPE_CASTER(RefType, const_name("Optional[") + make_caster<T>::Name + const_name("]"))

    bool from_python(handle src, uint8_t flags, cleanup_list *cleanup) noexcept {
        if (src.is_none()) {
            value = RefType();
            return true;
        }
        Caster caster;
        if (!caster.from_python(src, flags_for_local_caster<std::shared_ptr<T>>(flags), cleanup) ||
            !caster.template can_cast<std::shared_ptr<T>>()) {
            return false;
        }
        value = RefType(caster.operator cast_t<std::shared_ptr<T>>());
        return true;
    }

    static handle from_cpp(const RefType &src, rv_policy policy, cleanup_list *cleanup) noexcept {
        if (src.isNull()) {
            return none().release();
        }
        return Caster::from_cpp(src.shared(), policy, cleanup);
    }
};

}  // namespace detail

}  // namespace nanobind

#endif  // RSPY_RSC_CLASS_H
