// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "core/rspy_init_world_def.h"

void initRSPYWorldDef(nb::module_ &m) {
    nb::enum_<RSE_WorldStatus>(
        m, "RSE_WorldStatus", nb::is_arithmetic(), "Lifecycle status of a world."
    )
        .value("RSE_WORLD_END_SUCCESS", RSE_WORLD_END_SUCCESS)
        .value("RSE_WORLD_END_TERMINATED", RSE_WORLD_END_TERMINATED)
        .value("RSE_WORLD_END_FAILED_WITH_INVALID_CONFIG", RSE_WORLD_END_FAILED_WITH_INVALID_CONFIG)
        .value(
            "RSE_WORLD_END_FAILED_WITH_SIMULATION_EXCEPTION",
            RSE_WORLD_END_FAILED_WITH_SIMULATION_EXCEPTION
        )
        .value(
            "RSE_WORLD_END_FAILED_WITH_WORLD_COORDINATOR_EXCEPTION",
            RSE_WORLD_END_FAILED_WITH_WORLD_COORDINATOR_EXCEPTION
        )
        .value("RSE_WORLD_UNINITIALIZED", RSE_WORLD_UNINITIALIZED)
        .value("RSE_WORLD_INITIALIZING", RSE_WORLD_INITIALIZING)
        .value("RSE_WORLD_RUNNING", RSE_WORLD_RUNNING)
        .value("RSE_WORLD_PAUSED", RSE_WORLD_PAUSED)
        .value("RSE_WORLD_TERMINATING", RSE_WORLD_TERMINATING)
        .value("RSE_WORLD_MAX_NORMAL_STATE", RSE_WORLD_MAX_NORMAL_STATE)
        .export_values();

    nb::enum_<RSE_WorldEntityType>(
        m, "RSE_WorldEntityType", nb::is_arithmetic(), "Kind of a world entity."
    )
        .value("RSE_WORLD_ENTITY_TYPE_COSMIC_BACKGROUND", RSE_WORLD_ENTITY_TYPE_COSMIC_BACKGROUND)
        .value("RSE_WORLD_ENTITY_TYPE_FLOOR", RSE_WORLD_ENTITY_TYPE_FLOOR)
        .value("RSE_WORLD_ENTITY_TYPE_STRUCTURE_VOXEL", RSE_WORLD_ENTITY_TYPE_STRUCTURE_VOXEL)
        .export_values();

    nb::enum_<RSE_WorldRSCType>(
        m, "RSE_WorldRSCType", nb::is_arithmetic(), "Kind of a named characterization."
    )
        .value("RSE_WORLD_RSC_RESOURCE", RSE_WORLD_RSC_RESOURCE)
        .value("RSE_WORLD_RSC_ESSENCE", RSE_WORLD_RSC_ESSENCE)
        .value("RSE_WORLD_RSC_ENTITY", RSE_WORLD_RSC_ENTITY)
        .value("RSE_WORLD_RSC_RECORD", RSE_WORLD_RSC_RECORD)
        .value("RSE_WORLD_RSC_SIGNAL", RSE_WORLD_RSC_SIGNAL)
        .value("RSE_WORLD_RSC_RECORDER", RSE_WORLD_RSC_RECORDER)
        .value("RSE_WORLD_RSC_CONTROLLER", RSE_WORLD_RSC_CONTROLLER)
        .export_values();

    nb::class_<RS_WorldCharacterizationName>(
        m, "RS_WorldCharacterizationName", "One characterization's kind and name."
    )
        .def(nb::init<>())
        .def(
            "__init__",
            [](RS_WorldCharacterizationName *self, RSE_WorldRSCType type, const std::string &name) {
                new (self) RS_WorldCharacterizationName{type, name};
            },
            nb::arg("type"),
            nb::arg("name")
        )
        .def_rw("type", &RS_WorldCharacterizationName::type)
        .def_rw("name", &RS_WorldCharacterizationName::name)
        .def("__eq__", &RS_WorldCharacterizationName::operator==)
        .def("__repr__", [](const RS_WorldCharacterizationName &self) {
            return "RS_WorldCharacterizationName(" + std::to_string(int(self.type)) + ", '" +
                   self.name + "')";
        });

    nb::class_<RS_WorldCharacterizationNames>(
        m, "RS_WorldCharacterizationNames", "The names a world carries, one list per kind."
    )
        .def(nb::init<>())
        .def_rw("resources", &RS_WorldCharacterizationNames::resources)
        .def_rw("essences", &RS_WorldCharacterizationNames::essences)
        .def_rw("entities", &RS_WorldCharacterizationNames::entities)
        .def_rw("records", &RS_WorldCharacterizationNames::records)
        .def_rw("signals", &RS_WorldCharacterizationNames::signals)
        .def_rw("recorders", &RS_WorldCharacterizationNames::recorders)
        .def_rw("controllers", &RS_WorldCharacterizationNames::controllers);
}
