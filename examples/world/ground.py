# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Muhan Li (iffi/iffiX)
"""The ground material package: the cover a terrain wears over its rock.

The mineral package already releases the rock the strata are cut from, so
this one adds only what lies on top: grass, the soil under it, the snow
above the snow line, and the still water filling the valley floor. Every
material is rigid, since the terrain stands still by being a fixed
structure rather than by its matter. Each material carries a short run of
shade looks so a hillside dithers instead of reading as one flat color;
the optical order is contract, position n of a run is optical mid n.
"""

from rise_origin import create as cr
from rise_origin.rsc import essence, resource

MODULE = "example.material.nature.ground"

GRASS = f"{MODULE}:grass"
SOIL = f"{MODULE}:soil"
SNOW = f"{MODULE}:snow"
WATER = f"{MODULE}:water"

# Linear RGB 0-1 tones. Grass runs from the deep shadowed blade through
# the lit blade to the dry stalk, so a meadow reads as a living surface.
GRASS_ALBEDOS = (
    (0.085, 0.190, 0.062),
    (0.120, 0.260, 0.082),
    (0.165, 0.330, 0.102),
    (0.215, 0.385, 0.122),
    (0.270, 0.405, 0.145),
    (0.325, 0.395, 0.165),
)

# Soil runs from wet dark loam to dry pale dirt.
SOIL_ALBEDOS = (
    (0.062, 0.040, 0.026),
    (0.098, 0.066, 0.042),
    (0.142, 0.100, 0.064),
    (0.186, 0.138, 0.092),
)

# Snow keeps a narrow run: lit crust, plain field, and blue shade.
SNOW_ALBEDOS = (
    (0.905, 0.925, 0.960),
    (0.820, 0.855, 0.920),
    (0.660, 0.720, 0.840),
)

# Water runs from the shallow rim to the deep middle.
WATER_ALBEDOS = (
    (0.036, 0.128, 0.140),
    (0.022, 0.086, 0.112),
    (0.012, 0.048, 0.080),
)

GRASS_MIDS = tuple(range(len(GRASS_ALBEDOS)))
SOIL_MIDS = tuple(range(len(SOIL_ALBEDOS)))
SNOW_MIDS = tuple(range(len(SNOW_ALBEDOS)))
WATER_MIDS = tuple(range(len(WATER_ALBEDOS)))

OPTICAL_REFERENCES_BY_NAME = {
    "grass": tuple(f"{GRASS}#optic_{index}" for index in GRASS_MIDS),
    "soil": tuple(f"{SOIL}#optic_{index}" for index in SOIL_MIDS),
    "snow": tuple(f"{SNOW}#optic_{index}" for index in SNOW_MIDS),
    "water": tuple(f"{WATER}#optic_{index}" for index in WATER_MIDS),
}

# Engine physics per material name (unit: kg/m3).
DENSITIES = {
    "grass": 1300.0,
    "soil": 1600.0,
    "snow": 400.0,
    "water": 1000.0,
}

# Surface roughness per material name; only still water reflects.
ROUGHNESS = {
    "grass": 0.95,
    "soil": 0.95,
    "snow": 0.70,
    "water": 0.06,
}

_ALBEDOS_BY_NAME = {
    "grass": GRASS_ALBEDOS,
    "soil": SOIL_ALBEDOS,
    "snow": SNOW_ALBEDOS,
    "water": WATER_ALBEDOS,
}


@cr.module(
    name=MODULE,
    version="1.0.0",
    tags=("material", "ground", "grass", "soil", "snow", "water"),
)
def ground(editor_access, settings):
    """The terrain cover materials: grass, soil, snow, and water.

    Releases ``grass``, ``soil``, ``snow``, and ``water`` as rigid
    materials, each with a short run of shade looks a terrain dithers
    over. The run order is the module's contract, so a structure picks
    a shade by its position.
    """
    del settings
    rscs = []
    for name, albedos in _ALBEDOS_BY_NAME.items():
        material = f"{MODULE}:{name}"
        rscs.append(
            resource.TextureConstant(
                f"{material}#rm", value=(ROUGHNESS[name], 0.0, 0.0)
            )
        )
        rscs.append(essence.Material(material))
        rscs.append(
            essence.MaterialPhysicalPropertyRigid(
                f"{material}#rigid",
                material_reference=material,
                density=DENSITIES[name],
            )
        )
        for index, albedo in enumerate(albedos):
            rscs.append(
                resource.TextureConstant(f"{material}#albedo_{index}", value=albedo)
            )
            rscs.append(
                essence.MaterialOpticalPropertySimpleMicrofacet(
                    f"{material}#optic_{index}",
                    material_reference=material,
                    albedo_texture_reference=f"{material}#albedo_{index}",
                    roughness_metalness_texture_reference=f"{material}#rm",
                )
            )
    return cr.Draft(editor_access, "ground", rscs=rscs)
