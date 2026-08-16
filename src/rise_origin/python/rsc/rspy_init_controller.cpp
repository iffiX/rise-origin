// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rsc/rspy_init_controller.h"

void initRSPYController(nb::module_ &m) {
    /***************************************************************
     * Controller
     ***************************************************************/
    rspyRSC<RSC_ControllerCallback, RSC_ControllerBase>(m, "RSC_ControllerCallback")
        .def(nb::init<>())
        .def_rw("is_host", &RSC_ControllerCallback::is_host);
    rspyRSC<RSC_ControllerRemote, RSC_ControllerBase>(m, "RSC_ControllerRemote").def(nb::init<>());
}
