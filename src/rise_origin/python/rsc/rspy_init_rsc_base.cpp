// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rsc/rspy_init_rsc_base.h"

void initRSPYRSCBase(nb::module_ &m) {
    /***************************************************************
     * Bases
     ***************************************************************/
    // Note: all RSC_Base classes are consolidated here. They must be bound
    // before any derived class references them.
    rspyRSC<RSC_Base>(m, "RSC_Base");

    // Opaque list like containers for every RSCVec member, registered before any member uses them.
    rspyBindRSCVec<RSC_StructureVoxelBody>(m, "RSCVecStructureVoxelBody");
    rspyBindRSCVec<RSC_StructureVoxelConstraint>(m, "RSCVecStructureVoxelConstraint");
    rspyBindRSCVec<RSC_EntityBase, RSC_EntityVariant>(m, "RSCVecEntity");
    rspyBindRSCVec<RSC_EssenceBase, RSC_EssenceVariant>(m, "RSCVecEssence");
    rspyBindRSCVec<RSC_ResourceBase, RSC_ResourceVariant>(m, "RSCVecResource");
    rspyBindRSCVec<RSC_RecordBase, RSC_RecordVariant>(m, "RSCVecRecord");
    rspyBindRSCVec<RSC_SignalBase, RSC_SignalVariant>(m, "RSCVecSignal");
    rspyBindRSCVec<RSC_ControllerBase, RSC_ControllerVariant>(m, "RSCVecController");
    rspyBindRSCVec<RSC_RecorderBase, RSC_RecorderVariant>(m, "RSCVecRecorder");

    rspyRSC<RSC_ResourceBase, RSC_Base>(m, "RSC_ResourceBase")
        .def_rw("name", &RSC_ResourceBase::name);

    rspyRSC<RSC_EssenceBase, RSC_Base>(m, "RSC_EssenceBase").def_rw("name", &RSC_EssenceBase::name);

    rspyRSC<RSC_EntityBase, RSC_Base>(m, "RSC_EntityBase").def_rw("name", &RSC_EntityBase::name);

    rspyRSC<RSC_RecordBase, RSC_Base>(m, "RSC_RecordBase")
        .def_rw("name", &RSC_RecordBase::name)
        .def_rw("target_controller_reference", &RSC_RecordBase::target_controller_reference)
        .def_rw("target_recorder_reference", &RSC_RecordBase::target_recorder_reference);

    rspyRSC<RSC_SignalBase, RSC_Base>(m, "RSC_SignalBase")
        .def_rw("name", &RSC_SignalBase::name)
        .def_rw("source_controller_reference", &RSC_SignalBase::source_controller_reference);

    rspyRSC<RSC_RecorderBase, RSC_Base>(m, "RSC_RecorderBase")
        .def_rw("name", &RSC_RecorderBase::name);

    rspyRSC<RSC_ControllerBase, RSC_Base>(m, "RSC_ControllerBase")
        .def_rw("name", &RSC_ControllerBase::name);
}
