// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rsc/rspy_init_resource.h"

void initRSPYResource(nb::module_ &m) {
    /***************************************************************
     * Resources
     ***************************************************************/
    rspyRSC<RSC_TextureBase, RSC_ResourceBase>(m, "RSC_TextureBase");

    rspyRSC<RSC_TextureConstant, RSC_TextureBase>(m, "RSC_TextureConstant")
        .def(nb::init<>())
        .def_rw("value", &RSC_TextureConstant::value);

    rspyRSC<RSC_TextureGrid, RSC_TextureBase>(m, "RSC_TextureGrid")
        .def(nb::init<>())
        .def_rw("fill_color", &RSC_TextureGrid::fill_color)
        .def_rw("line_color", &RSC_TextureGrid::line_color)
        .def_rw("is_meters", &RSC_TextureGrid::is_meters)
        .def_rw("x_spacing", &RSC_TextureGrid::x_spacing)
        .def_rw("y_spacing", &RSC_TextureGrid::y_spacing)
        .def_rw("line_width", &RSC_TextureGrid::line_width);
}
