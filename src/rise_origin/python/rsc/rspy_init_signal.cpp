// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rsc/rspy_init_signal.h"

void initRSPYSignal(nb::module_ &m) {
    /***************************************************************
     * Signal
     ***************************************************************/
    rspyRSC<RSC_Force, RSC_SignalBase>(m, "RSC_Force")
        .def(nb::init<>())
        .def_rw("structure_name", &RSC_Force::structure_name)
        .def_rw("voxel_range", &RSC_Force::voxel_range)
        .def_rw("body_sid", &RSC_Force::body_sid)
        .def_rw("segment_bid", &RSC_Force::segment_bid);

    rspyRSC<RSC_Torque, RSC_SignalBase>(m, "RSC_Torque")
        .def(nb::init<>())
        .def_rw("structure_name", &RSC_Torque::structure_name)
        .def_rw("body_sid", &RSC_Torque::body_sid)
        .def_rw("segment_bid", &RSC_Torque::segment_bid);

    rspyRSC<RSC_Transform, RSC_SignalBase>(m, "RSC_Transform")
        .def(nb::init<>())
        .def_rw("structure_name", &RSC_Transform::structure_name);
}
