// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rsc/rspy_init_record.h"

void initRSPYRecord(nb::module_ &m) {
    /***************************************************************
     * Record
     ***************************************************************/
    rspyRSC<RSC_IntersectRegionCuboid, RSC_RecordBase>(m, "RSC_IntersectRegionCuboid")
        .def(nb::init<>())
        .def_rw("position", &RSC_IntersectRegionCuboid::position)
        .def_rw("orientation", &RSC_IntersectRegionCuboid::orientation)
        .def_rw("size", &RSC_IntersectRegionCuboid::size);

    rspyRSC<RSC_IntersectRegionCuboidRigidBodyLinked, RSC_RecordBase>(
        m, "RSC_IntersectRegionCuboidRigidBodyLinked"
    )
        .def(nb::init<>())
        .def_rw("structure_name", &RSC_IntersectRegionCuboidRigidBodyLinked::structure_name)
        .def_rw("body_sid", &RSC_IntersectRegionCuboidRigidBodyLinked::body_sid)
        .def_rw("segment_bid", &RSC_IntersectRegionCuboidRigidBodyLinked::segment_bid)
        .def_rw("relative_anchor", &RSC_IntersectRegionCuboidRigidBodyLinked::relative_anchor)
        .def_rw(
            "relative_orientation", &RSC_IntersectRegionCuboidRigidBodyLinked::relative_orientation
        )
        .def_rw("size", &RSC_IntersectRegionCuboidRigidBodyLinked::size);

    rspyRSC<RSC_IntersectRegionSphere, RSC_RecordBase>(m, "RSC_IntersectRegionSphere")
        .def(nb::init<>())
        .def_rw("position", &RSC_IntersectRegionSphere::position)
        .def_rw("radius", &RSC_IntersectRegionSphere::radius);

    rspyRSC<RSC_IntersectRegionSphereRigidBodyLinked, RSC_RecordBase>(
        m, "RSC_IntersectRegionSphereRigidBodyLinked"
    )
        .def(nb::init<>())
        .def_rw("structure_name", &RSC_IntersectRegionSphereRigidBodyLinked::structure_name)
        .def_rw("body_sid", &RSC_IntersectRegionSphereRigidBodyLinked::body_sid)
        .def_rw("segment_bid", &RSC_IntersectRegionSphereRigidBodyLinked::segment_bid)
        .def_rw("relative_anchor", &RSC_IntersectRegionSphereRigidBodyLinked::relative_anchor)
        .def_rw("radius", &RSC_IntersectRegionSphereRigidBodyLinked::radius);
}
