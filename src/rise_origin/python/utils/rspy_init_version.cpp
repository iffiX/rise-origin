// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "utils/rspy_init_version.h"

#include "rise_origin/utils/version/rs_version.h"

void initRSPYVersion(nb::module_ &m) {
    nb::class_<RS_Version>(
        m, "RS_Version", "A semantic version with major, minor, and patch parts."
    )
        .def(nb::init<>(), "Create version 0.0.0.")
        .def(
            nb::init<RIndex, RIndex, RIndex>(),
            nb::arg("major"),
            nb::arg("minor") = 0,
            nb::arg("patch") = 0,
            "Construct a version from its components."
        )
        .def_rw("major", &RS_Version::major, "Major version number (breaking changes).")
        .def_rw(
            "minor", &RS_Version::minor, "Minor version number (backwards-compatible features)."
        )
        .def_rw("patch", &RS_Version::patch, "Patch version number (backwards-compatible fixes).")
        .def(nb::self == nb::self)
        .def(nb::self != nb::self)
        .def(nb::self < nb::self)
        .def(nb::self <= nb::self)
        .def(nb::self > nb::self)
        .def(nb::self >= nb::self)
        .def("to_string", &RS_Version::toString, "Return a string representation of the version.")
        .def(
            "from_string",
            [](RS_Version &self, const std::string &version_str) { self.fromString(version_str); },
            nb::arg("version_str"),
            "Parse a version string into this version, raising RS_LogicException on a bad string."
        )
        .def(
            "is_matching",
            &RS_Version::isMatching,
            nb::arg("specifier"),
            "Check if this version matches a version specifier such as '>=1.2', '~=1.4', or '^2.0'."
        )
        .def(
            "is_compatible_with",
            &RS_Version::isCompatibleWith,
            nb::arg("other"),
            "Check if this version is compatible with another version."
        )
        .def(
            "next_major",
            &RS_Version::nextMajor,
            "Return the next major version (increments major, resets minor and patch to 0)."
        )
        .def(
            "next_minor",
            &RS_Version::nextMinor,
            "Return the next minor version (increments minor, resets patch to 0)."
        )
        .def(
            "next_patch",
            &RS_Version::nextPatch,
            "Return the next patch version (increments patch)."
        )
        .def(
            "is_pre_release",
            &RS_Version::isPreRelease,
            "Check if this is a pre-release version (0.x.y)."
        )
        .def(
            "is_stable",
            &RS_Version::isStable,
            "Check if this is a stable release version (x.y.z where x > 0)."
        )
        .def("__str__", &RS_Version::toString)
        .def(
            "__repr__",
            [](const RS_Version &self) { return "RS_Version('" + self.toString() + "')"; }
        )
        .def("__hash__", [](const RS_Version &self) {
            return nb::hash(nb::make_tuple(self.major, self.minor, self.patch));
        });
}
