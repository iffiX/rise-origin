// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rsc/rspy_init_world.h"

void initRSPYWorld(nb::module_ &m) {
    /***************************************************************
     * World (top level)
     ***************************************************************/
    // Variant aliases exposed as Python types so that users can construct them
    // from any of their alternatives and inspect the held value via `value`.
    rspyRSC<RSC_ResourceVariant>(m, "RSC_ResourceVariant")
        .def(nb::init<>())
        .def(nb::new_([](nb::object arg) {
            RSC_ResourceVariant v;
            rspyVariantSet(v, arg);
            return v;
        }))
        .def_prop_rw(
            "value",
            [](RSC_ResourceVariant &self) { return rspyVariantGet(self); },
            [](RSC_ResourceVariant &self, nb::object arg) { rspyVariantSet(self, arg); },
            nb::for_getter(nb::keep_alive<0, 1>())
        );

    rspyRSC<RSC_EssenceVariant>(m, "RSC_EssenceVariant")
        .def(nb::init<>())
        .def(nb::new_([](nb::object arg) {
            RSC_EssenceVariant v;
            rspyVariantSet(v, arg);
            return v;
        }))
        .def_prop_rw(
            "value",
            [](RSC_EssenceVariant &self) { return rspyVariantGet(self); },
            [](RSC_EssenceVariant &self, nb::object arg) { rspyVariantSet(self, arg); },
            nb::for_getter(nb::keep_alive<0, 1>())
        );

    rspyRSC<RSC_EntityVariant>(m, "RSC_EntityVariant")
        .def(nb::init<>())
        .def(nb::new_([](nb::object arg) {
            RSC_EntityVariant v;
            rspyVariantSet(v, arg);
            return v;
        }))
        .def_prop_rw(
            "value",
            [](RSC_EntityVariant &self) { return rspyVariantGet(self); },
            [](RSC_EntityVariant &self, nb::object arg) { rspyVariantSet(self, arg); },
            nb::for_getter(nb::keep_alive<0, 1>())
        );

    rspyRSC<RSC_RecordVariant>(m, "RSC_RecordVariant")
        .def(nb::init<>())
        .def(nb::new_([](nb::object arg) {
            RSC_RecordVariant v;
            rspyVariantSet(v, arg);
            return v;
        }))
        .def_prop_rw(
            "value",
            [](RSC_RecordVariant &self) { return rspyVariantGet(self); },
            [](RSC_RecordVariant &self, nb::object arg) { rspyVariantSet(self, arg); },
            nb::for_getter(nb::keep_alive<0, 1>())
        );

    rspyRSC<RSC_SignalVariant>(m, "RSC_SignalVariant")
        .def(nb::init<>())
        .def(nb::new_([](nb::object arg) {
            RSC_SignalVariant v;
            rspyVariantSet(v, arg);
            return v;
        }))
        .def_prop_rw(
            "value",
            [](RSC_SignalVariant &self) { return rspyVariantGet(self); },
            [](RSC_SignalVariant &self, nb::object arg) { rspyVariantSet(self, arg); },
            nb::for_getter(nb::keep_alive<0, 1>())
        );

    rspyRSC<RSC_RecorderVariant>(m, "RSC_RecorderVariant")
        .def(nb::init<>())
        .def(nb::new_([](nb::object arg) {
            RSC_RecorderVariant v;
            rspyVariantSet(v, arg);
            return v;
        }))
        .def_prop_rw(
            "value",
            [](RSC_RecorderVariant &self) { return rspyVariantGet(self); },
            [](RSC_RecorderVariant &self, nb::object arg) { rspyVariantSet(self, arg); },
            nb::for_getter(nb::keep_alive<0, 1>())
        );

    rspyRSC<RSC_ControllerVariant>(m, "RSC_ControllerVariant")
        .def(nb::init<>())
        .def(nb::new_([](nb::object arg) {
            RSC_ControllerVariant v;
            rspyVariantSet(v, arg);
            return v;
        }))
        .def_prop_rw(
            "value",
            [](RSC_ControllerVariant &self) { return rspyVariantGet(self); },
            [](RSC_ControllerVariant &self, nb::object arg) { rspyVariantSet(self, arg); },
            nb::for_getter(nb::keep_alive<0, 1>())
        );

    rspyRegisterVariantConversions(static_cast<const RSC_ResourceVariant *>(nullptr));
    rspyRegisterVariantConversions(static_cast<const RSC_EssenceVariant *>(nullptr));
    rspyRegisterVariantConversions(static_cast<const RSC_EntityVariant *>(nullptr));
    rspyRegisterVariantConversions(static_cast<const RSC_RecordVariant *>(nullptr));
    rspyRegisterVariantConversions(static_cast<const RSC_SignalVariant *>(nullptr));
    rspyRegisterVariantConversions(static_cast<const RSC_RecorderVariant *>(nullptr));
    rspyRegisterVariantConversions(static_cast<const RSC_ControllerVariant *>(nullptr));

    rspyRSC<RSC_World, RSC_Base>(m, "RSC_World")
        .def(nb::init<>())
        .def_rw("name", &RSC_World::name)
        .def_rw("simulation", &RSC_World::simulation)
        .def_rw("resources", &RSC_World::resources)
        .def_rw("essences", &RSC_World::essences)
        .def_rw("entities", &RSC_World::entities)
        .def_rw("records", &RSC_World::records)
        .def_rw("signals", &RSC_World::signals)
        .def_rw("recorders", &RSC_World::recorders)
        .def_rw("controllers", &RSC_World::controllers)
        .def(
            "assemble_from",
            [](RSC_World &self, nb::iterable paths) {
                std::vector<std::string> cpp_paths;
                for (auto item : paths) {
                    cpp_paths.push_back(nb::cast<std::string>(item));
                }
                self.assembleFrom(cpp_paths);
            },
            nb::arg("paths"),
            R"doc(
            Assemble this world from saved RSC files (.rsct or .rscb), read in order.

            Each file holds either a single component (resource, essence, entity, record, signal,
            recorder, controller), which appends to its section, or a world, which appends its
            components and replaces the simulation.

            Args:
                paths: A list or other iterable of RSC file paths to load.

            Raises:
                RS_IOException: When a path cannot be opened.
                RS_SerializationException: When a file cannot be parsed.
        )doc"
        );

    nb::class_<RS_RSCValidator>(m, "RS_RSCValidator")
        .def(nb::init<>())
        .def(
            "validate",
            &RS_RSCValidator::validate,
            nb::arg("rsc"),
            R"doc(
            Validates a characterization and raises on the first failed check.

            Args:
                rsc: Any RSC_Base subclass, such as an RSC_World, to validate.

            Raises:
                RS_InvalidCharacterizationException: When a check fails.
        )doc"
        );
}
