// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rsc/rspy_init_essence.h"

void initRSPYEssence(nb::module_ &m) {
    /***************************************************************
     * Essences
     ***************************************************************/
    rspyRSC<RSC_Material, RSC_EssenceBase>(m, "RSC_Material").def(nb::init<>());

    rspyRSC<RSC_MaterialUnaryProperty, RSC_EssenceBase>(m, "RSC_MaterialUnaryProperty")
        .def_rw("material_reference", &RSC_MaterialUnaryProperty::material_reference);

    rspyRSC<RSC_MaterialPhysicalPropertyBase, RSC_MaterialUnaryProperty>(
        m, "RSC_MaterialPhysicalPropertyBase"
    );

    rspyRSC<RSC_MaterialPhysicalPropertyFixed, RSC_MaterialPhysicalPropertyBase>(
        m, "RSC_MaterialPhysicalPropertyFixed"
    )
        .def(nb::init<>());

    rspyRSC<RSC_MaterialPhysicalPropertySoft, RSC_MaterialPhysicalPropertyBase>(
        m, "RSC_MaterialPhysicalPropertySoft"
    )
        .def(nb::init<>())
        .def_rw("elastic_modulus", &RSC_MaterialPhysicalPropertySoft::elastic_modulus)
        .def_rw("fail_stress", &RSC_MaterialPhysicalPropertySoft::fail_stress)
        .def_rw("density", &RSC_MaterialPhysicalPropertySoft::density)
        .def_rw("poissons_ratio", &RSC_MaterialPhysicalPropertySoft::poissons_ratio)
        .def_rw("min_expansion", &RSC_MaterialPhysicalPropertySoft::min_expansion)
        .def_rw("max_expansion", &RSC_MaterialPhysicalPropertySoft::max_expansion);

    rspyRSC<RSC_MaterialPhysicalPropertyRigid, RSC_MaterialPhysicalPropertyBase>(
        m, "RSC_MaterialPhysicalPropertyRigid"
    )
        .def(nb::init<>())
        .def_rw("density", &RSC_MaterialPhysicalPropertyRigid::density);

    rspyRSC<RSC_MaterialPhysicalPropertyAtlas, RSC_MaterialPhysicalPropertyBase>(
        m, "RSC_MaterialPhysicalPropertyAtlas"
    )
        .def(nb::init<>())
        .def_rw("mass", &RSC_MaterialPhysicalPropertyAtlas::mass)
        .def_rw("com_position", &RSC_MaterialPhysicalPropertyAtlas::com_position)
        .def_rw("inertia", &RSC_MaterialPhysicalPropertyAtlas::inertia);

    rspyRSC<RSC_MaterialOpticalPropertyBase, RSC_MaterialUnaryProperty>(
        m, "RSC_MaterialOpticalPropertyBase"
    );

    rspyRSC<RSC_MaterialOpticalPropertySimpleMicrofacet, RSC_MaterialOpticalPropertyBase>(
        m, "RSC_MaterialOpticalPropertySimpleMicrofacet"
    )
        .def(nb::init<>())
        .def_rw(
            "albedo_texture_reference",
            &RSC_MaterialOpticalPropertySimpleMicrofacet::albedo_texture_reference
        )
        .def_rw(
            "roughness_metalness_texture_reference",
            &RSC_MaterialOpticalPropertySimpleMicrofacet::roughness_metalness_texture_reference
        )
        .def_rw("is_transparent", &RSC_MaterialOpticalPropertySimpleMicrofacet::is_transparent)
        .def_rw(
            "is_smooth_surface", &RSC_MaterialOpticalPropertySimpleMicrofacet::is_smooth_surface
        )
        .def_rw("ior", &RSC_MaterialOpticalPropertySimpleMicrofacet::ior)
        .def_rw(
            "emission_texture_reference",
            &RSC_MaterialOpticalPropertySimpleMicrofacet::emission_texture_reference
        )
        .def_rw(
            "emission_radiance", &RSC_MaterialOpticalPropertySimpleMicrofacet::emission_radiance
        );

    rspyRSC<RSC_MaterialPairPropertyBase, RSC_EssenceBase>(m, "RSC_MaterialPairPropertyBase")
        .def_rw("first_material_reference", &RSC_MaterialPairPropertyBase::first_material_reference)
        .def_rw(
            "second_material_reference", &RSC_MaterialPairPropertyBase::second_material_reference
        );

    rspyRSC<RSC_MaterialPairPropertyCoulombFriction, RSC_MaterialPairPropertyBase>(
        m, "RSC_MaterialPairPropertyCoulombFriction"
    )
        .def(nb::init<>())
        .def_rw("u_static", &RSC_MaterialPairPropertyCoulombFriction::u_static)
        .def_rw("u_dynamic", &RSC_MaterialPairPropertyCoulombFriction::u_dynamic);

    rspyRSC<RSC_MaterialPairPropertyRestitution, RSC_MaterialPairPropertyBase>(
        m, "RSC_MaterialPairPropertyRestitution"
    )
        .def(nb::init<>())
        .def_rw("restitution", &RSC_MaterialPairPropertyRestitution::restitution);
}
