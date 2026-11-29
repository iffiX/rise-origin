// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rise_origin/rsc/rsc_simulation.h"

#include <unordered_set>

#include "rise_origin/rsc/rs_rsc_archive.h"
#include "rise_origin/rsc/rs_rsc_validator.h"
#include "rs_rsc_util.h"

using namespace std;

namespace rise {

namespace rsc {

bool RSC_SimulationEnvironment::operator==(const RSC_SimulationEnvironment &other) const {
    return RSC_Base::operator==(other) && gravity_acceleration == other.gravity_acceleration;
}

void RSC_SimulationEnvironment::_validate(RS_RSCValidator &) const {}

void RSC_SimulationEnvironment::_read(const RS_RSCFileTreeReader &tree) {
    gravity_acceleration = tree.get("gravity_acceleration", gravity_acceleration);
}

void RSC_SimulationEnvironment::_write(RS_RSCFileTreeWriter &tree) const {
    tree.add("gravity_acceleration", gravity_acceleration);
}

void RSC_SimulationEnvironment::_deserialize(RS_RSCArchive &archive) {
    archive.deserialize("gravity_acceleration", gravity_acceleration);
}

void RSC_SimulationEnvironment::_serialize(RS_RSCArchive &archive) const {
    archive.serialize("gravity_acceleration", gravity_acceleration);
}

bool RSC_SimulationTime::operator==(const RSC_SimulationTime &other) const {
    return RSC_Base::operator==(other) && dt == other.dt && dt_ratio == other.dt_ratio &&
           dt_update_interval == other.dt_update_interval &&
           dt_softbody_and_rigidbody_update == other.dt_softbody_and_rigidbody_update &&
           dt_rigidbody_contact_and_constraint_update ==
               other.dt_rigidbody_contact_and_constraint_update &&
           dt_contact_update == other.dt_contact_update &&
           dt_mechanical_signal_update == other.dt_mechanical_signal_update &&
           dt_sentinel_update == other.dt_sentinel_update &&
           is_aligned_to_wallclock == other.is_aligned_to_wallclock;
}

void RSC_SimulationTime::_validate(RS_RSCValidator &validator) const {
    validator.submitValidatorIfNotExists("RSC_SimulationTime::_validate", this, [this] {
        if (dt) RSC_EXPECT_GT(RSC_SimulationTime, dt.get(), 0);
        RSC_EXPECT_GT(RSC_SimulationTime, dt_ratio, 0);
        if (dt_softbody_and_rigidbody_update)
            RSC_EXPECT_GT(RSC_SimulationTime, dt_softbody_and_rigidbody_update.get(), 0);
        if (dt_rigidbody_contact_and_constraint_update)
            RSC_EXPECT_GT(RSC_SimulationTime, dt_rigidbody_contact_and_constraint_update.get(), 0);
        if (dt_contact_update) RSC_EXPECT_GT(RSC_SimulationTime, dt_contact_update.get(), 0);
        if (dt_mechanical_signal_update)
            RSC_EXPECT_GT(RSC_SimulationTime, dt_mechanical_signal_update.get(), 0);
        if (dt_sentinel_update) RSC_EXPECT_GT(RSC_SimulationTime, dt_sentinel_update.get(), 0);
    });
}

void RSC_SimulationTime::_read(const RS_RSCFileTreeReader &tree) {
    if (tree.hasChild("dt")) dt = tree.get<RFloat>("dt");
    dt_ratio = tree.get("dt_ratio", dt_ratio);
    dt_update_interval = tree.get("dt_update_interval", dt_update_interval);
    if (tree.hasChild("dt_softbody_and_rigidbody_update"))
        dt_softbody_and_rigidbody_update = tree.get<RFloat>("dt_softbody_and_rigidbody_update");
    if (tree.hasChild("dt_rigidbody_contact_and_constraint_update"))
        dt_rigidbody_contact_and_constraint_update =
            tree.get<RFloat>("dt_rigidbody_contact_and_constraint_update");
    if (tree.hasChild("dt_contact_update"))
        dt_contact_update = tree.get<RFloat>("dt_contact_update");
    if (tree.hasChild("dt_mechanical_signal_update"))
        dt_mechanical_signal_update = tree.get<RFloat>("dt_mechanical_signal_update");
    if (tree.hasChild("dt_sentinel_update"))
        dt_sentinel_update = tree.get<RFloat>("dt_sentinel_update");
    is_aligned_to_wallclock = tree.get("is_aligned_to_wallclock", is_aligned_to_wallclock);
}

void RSC_SimulationTime::_write(RS_RSCFileTreeWriter &tree) const {
    if (dt) tree.add("dt", dt.get());
    tree.add("dt_ratio", dt_ratio);
    tree.add("dt_update_interval", dt_update_interval);
    if (dt_softbody_and_rigidbody_update)
        tree.add("dt_softbody_and_rigidbody_update", dt_softbody_and_rigidbody_update.get());
    if (dt_rigidbody_contact_and_constraint_update)
        tree.add(
            "dt_rigidbody_contact_and_constraint_update",
            dt_rigidbody_contact_and_constraint_update.get()
        );
    if (dt_contact_update) tree.add("dt_contact_update", dt_contact_update.get());
    if (dt_mechanical_signal_update)
        tree.add("dt_mechanical_signal_update", dt_mechanical_signal_update.get());
    if (dt_sentinel_update) tree.add("dt_sentinel_update", dt_sentinel_update.get());
    tree.add("is_aligned_to_wallclock", is_aligned_to_wallclock);
}

void RSC_SimulationTime::_deserialize(RS_RSCArchive &archive) {
    archive.deserialize("dt", dt);
    archive.deserialize("dt_ratio", dt_ratio);
    archive.deserialize("dt_update_interval", dt_update_interval);
    archive.deserialize("dt_softbody_and_rigidbody_update", dt_softbody_and_rigidbody_update);
    archive.deserialize(
        "dt_rigidbody_contact_and_constraint_update", dt_rigidbody_contact_and_constraint_update
    );
    archive.deserialize("dt_contact_update", dt_contact_update);
    archive.deserialize("dt_mechanical_signal_update", dt_mechanical_signal_update);
    archive.deserialize("dt_sentinel_update", dt_sentinel_update);
    archive.deserialize("is_aligned_to_wallclock", is_aligned_to_wallclock);
}

void RSC_SimulationTime::_serialize(RS_RSCArchive &archive) const {
    archive.serialize("dt", dt);
    archive.serialize("dt_ratio", dt_ratio);
    archive.serialize("dt_update_interval", dt_update_interval);
    archive.serialize("dt_softbody_and_rigidbody_update", dt_softbody_and_rigidbody_update);
    archive.serialize(
        "dt_rigidbody_contact_and_constraint_update", dt_rigidbody_contact_and_constraint_update
    );
    archive.serialize("dt_contact_update", dt_contact_update);
    archive.serialize("dt_mechanical_signal_update", dt_mechanical_signal_update);
    archive.serialize("dt_sentinel_update", dt_sentinel_update);
    archive.serialize("is_aligned_to_wallclock", is_aligned_to_wallclock);
}

bool RSC_SimulationSoftBody::operator==(const RSC_SimulationSoftBody &other) const {
    return RSC_Base::operator==(other) && internal_damping_z == other.internal_damping_z &&
           contact_damping_z == other.contact_damping_z &&
           global_damping_z == other.global_damping_z &&
           integration_frequency_multiplier == other.integration_frequency_multiplier &&
           link_max_compression == other.link_max_compression &&
           friction_max_penetration_ratio == other.friction_max_penetration_ratio;
}

void RSC_SimulationSoftBody::_validate(RS_RSCValidator &validator) const {
    validator.submitValidatorIfNotExists("RSC_SimulationSoftBody::_validate", this, [this] {
        RSC_EXPECT_GE(RSC_SimulationSoftBody, internal_damping_z, 0);
        RSC_EXPECT_LE(RSC_SimulationSoftBody, internal_damping_z, 1);
        RSC_EXPECT_GE(RSC_SimulationSoftBody, contact_damping_z, 0);
        RSC_EXPECT_LE(RSC_SimulationSoftBody, contact_damping_z, 1);
        RSC_EXPECT_GE(RSC_SimulationSoftBody, global_damping_z, 0);
        RSC_EXPECT_LE(RSC_SimulationSoftBody, global_damping_z, 1);
        RSC_EXPECT_GT(RSC_SimulationSoftBody, integration_frequency_multiplier, 0);
        RSC_EXPECT_GE(RSC_SimulationSoftBody, link_max_compression, 0);
        RSC_EXPECT_LT(RSC_SimulationSoftBody, link_max_compression, 1);
        RSC_EXPECT_GT(RSC_SimulationSoftBody, friction_max_penetration_ratio, 0);
        RSC_EXPECT_LE(RSC_SimulationSoftBody, friction_max_penetration_ratio, 1);
    });
}

void RSC_SimulationSoftBody::_read(const RS_RSCFileTreeReader &tree) {
    internal_damping_z = tree.get("internal_damping_z", internal_damping_z);
    contact_damping_z = tree.get("contact_damping_z", contact_damping_z);
    global_damping_z = tree.get("global_damping_z", global_damping_z);
    integration_frequency_multiplier =
        tree.get("integration_frequency_multiplier", integration_frequency_multiplier);
    link_max_compression = tree.get("link_max_compression", link_max_compression);
    friction_max_penetration_ratio =
        tree.get("friction_max_penetration_ratio", friction_max_penetration_ratio);
}

void RSC_SimulationSoftBody::_write(RS_RSCFileTreeWriter &tree) const {
    tree.add("internal_damping_z", internal_damping_z);
    tree.add("contact_damping_z", contact_damping_z);
    tree.add("global_damping_z", global_damping_z);
    tree.add("integration_frequency_multiplier", integration_frequency_multiplier);
    tree.add("link_max_compression", link_max_compression);
    tree.add("friction_max_penetration_ratio", friction_max_penetration_ratio);
}

void RSC_SimulationSoftBody::_deserialize(RS_RSCArchive &archive) {
    archive.deserialize("internal_damping_z", internal_damping_z);
    archive.deserialize("contact_damping_z", contact_damping_z);
    archive.deserialize("global_damping_z", global_damping_z);
    archive.deserialize("integration_frequency_multiplier", integration_frequency_multiplier);
    archive.deserialize("link_max_compression", link_max_compression);
    archive.deserialize("friction_max_penetration_ratio", friction_max_penetration_ratio);
}

void RSC_SimulationSoftBody::_serialize(RS_RSCArchive &archive) const {
    archive.serialize("internal_damping_z", internal_damping_z);
    archive.serialize("contact_damping_z", contact_damping_z);
    archive.serialize("global_damping_z", global_damping_z);
    archive.serialize("integration_frequency_multiplier", integration_frequency_multiplier);
    archive.serialize("link_max_compression", link_max_compression);
    archive.serialize("friction_max_penetration_ratio", friction_max_penetration_ratio);
}

bool RSC_SimulationRigidBody::operator==(const RSC_SimulationRigidBody &other) const {
    return RSC_Base::operator==(other) && constraint_iterations == other.constraint_iterations &&
           constraint_position_correction_ratio == other.constraint_position_correction_ratio &&
           constraint_warm_start_damping_z == other.constraint_warm_start_damping_z &&
           constraint_stiffness_initial == other.constraint_stiffness_initial &&
           constraint_stiffness_min_threshold == other.constraint_stiffness_min_threshold &&
           constraint_stiffness_max_threshold == other.constraint_stiffness_max_threshold &&
           constraint_stiffness_auto_adjust_watt_threshold ==
               other.constraint_stiffness_auto_adjust_watt_threshold &&
           constraint_stiffness_auto_adjust_step == other.constraint_stiffness_auto_adjust_step &&
           contact_iterations == other.contact_iterations &&
           contact_position_correction_iterations == other.contact_position_correction_iterations &&
           contact_manifold_size == other.contact_manifold_size &&
           contact_position_correction_ratio == other.contact_position_correction_ratio &&
           contact_warm_start_damping_z == other.contact_warm_start_damping_z &&
           contact_slop == other.contact_slop && linear_damping_z == other.linear_damping_z &&
           angular_damping_z == other.angular_damping_z;
}

void RSC_SimulationRigidBody::_validate(RS_RSCValidator &validator) const {
    validator.submitValidatorIfNotExists("RSC_SimulationRigidBody::_validate", this, [this] {
        RSC_EXPECT_GE(RSC_SimulationRigidBody, constraint_iterations, 0);
        RSC_EXPECT_GE(RSC_SimulationRigidBody, constraint_position_correction_ratio, 0);
        RSC_EXPECT_LE(RSC_SimulationRigidBody, constraint_position_correction_ratio, 1);
        RSC_EXPECT_GE(RSC_SimulationRigidBody, constraint_warm_start_damping_z, 0);
        RSC_EXPECT_LE(RSC_SimulationRigidBody, constraint_warm_start_damping_z, 1);
        RSC_EXPECT_GE(RSC_SimulationRigidBody, constraint_stiffness_min_threshold, 0);
        RSC_EXPECT_GE(
            RSC_SimulationRigidBody,
            constraint_stiffness_max_threshold,
            constraint_stiffness_min_threshold
        );
        RSC_EXPECT_GE(RSC_SimulationRigidBody, constraint_stiffness_auto_adjust_step, 0);
        RSC_EXPECT_LE(RSC_SimulationRigidBody, constraint_stiffness_auto_adjust_step, 1);
        RSC_EXPECT_GE(RSC_SimulationRigidBody, contact_iterations, 0);
        RSC_EXPECT_GE(RSC_SimulationRigidBody, contact_position_correction_iterations, 0);
        RSC_EXPECT_GE(RSC_SimulationRigidBody, contact_manifold_size, 1);
        RSC_EXPECT_LE(RSC_SimulationRigidBody, contact_manifold_size, 8);
        RSC_EXPECT_GE(RSC_SimulationRigidBody, contact_position_correction_ratio, 0);
        RSC_EXPECT_LE(RSC_SimulationRigidBody, contact_position_correction_ratio, 1);
        RSC_EXPECT_GE(RSC_SimulationRigidBody, contact_warm_start_damping_z, 0);
        RSC_EXPECT_LE(RSC_SimulationRigidBody, contact_warm_start_damping_z, 1);
        RSC_EXPECT_GE(RSC_SimulationRigidBody, contact_slop, 0);
        RSC_EXPECT_GE(RSC_SimulationRigidBody, linear_damping_z, 0);
        RSC_EXPECT_LE(RSC_SimulationRigidBody, linear_damping_z, 1);
        RSC_EXPECT_GE(RSC_SimulationRigidBody, angular_damping_z, 0);
        RSC_EXPECT_LE(RSC_SimulationRigidBody, angular_damping_z, 1);
    });
}

void RSC_SimulationRigidBody::_read(const RS_RSCFileTreeReader &tree) {
    constraint_iterations = tree.get("constraint_iterations", constraint_iterations);
    constraint_position_correction_ratio =
        tree.get("constraint_position_correction_ratio", constraint_position_correction_ratio);
    constraint_warm_start_damping_z =
        tree.get("constraint_warm_start_damping_z", constraint_warm_start_damping_z);
    constraint_stiffness_initial =
        tree.get("constraint_stiffness_initial", constraint_stiffness_initial);
    constraint_stiffness_min_threshold =
        tree.get("constraint_stiffness_min_threshold", constraint_stiffness_min_threshold);
    constraint_stiffness_max_threshold =
        tree.get("constraint_stiffness_max_threshold", constraint_stiffness_max_threshold);
    constraint_stiffness_auto_adjust_watt_threshold = tree.get(
        "constraint_stiffness_auto_adjust_watt_threshold",
        constraint_stiffness_auto_adjust_watt_threshold
    );
    constraint_stiffness_auto_adjust_step =
        tree.get("constraint_stiffness_auto_adjust_step", constraint_stiffness_auto_adjust_step);
    contact_iterations = tree.get("contact_iterations", contact_iterations);
    contact_position_correction_iterations =
        tree.get("contact_position_correction_iterations", contact_position_correction_iterations);
    contact_manifold_size = tree.get("contact_manifold_size", contact_manifold_size);
    contact_position_correction_ratio =
        tree.get("contact_position_correction_ratio", contact_position_correction_ratio);
    contact_warm_start_damping_z =
        tree.get("contact_warm_start_damping_z", contact_warm_start_damping_z);
    contact_slop = tree.get("contact_slop", contact_slop);
    linear_damping_z = tree.get("linear_damping_z", linear_damping_z);
    angular_damping_z = tree.get("angular_damping_z", angular_damping_z);
}

void RSC_SimulationRigidBody::_write(RS_RSCFileTreeWriter &tree) const {
    tree.add("constraint_iterations", constraint_iterations);
    tree.add("constraint_position_correction_ratio", constraint_position_correction_ratio);
    tree.add("constraint_warm_start_damping_z", constraint_warm_start_damping_z);
    tree.add("constraint_stiffness_initial", constraint_stiffness_initial);
    tree.add("constraint_stiffness_min_threshold", constraint_stiffness_min_threshold);
    tree.add("constraint_stiffness_max_threshold", constraint_stiffness_max_threshold);
    tree.add(
        "constraint_stiffness_auto_adjust_watt_threshold",
        constraint_stiffness_auto_adjust_watt_threshold
    );
    tree.add("constraint_stiffness_auto_adjust_step", constraint_stiffness_auto_adjust_step);
    tree.add("contact_iterations", contact_iterations);
    tree.add("contact_position_correction_iterations", contact_position_correction_iterations);
    tree.add("contact_manifold_size", contact_manifold_size);
    tree.add("contact_position_correction_ratio", contact_position_correction_ratio);
    tree.add("contact_warm_start_damping_z", contact_warm_start_damping_z);
    tree.add("contact_slop", contact_slop);
    tree.add("linear_damping_z", linear_damping_z);
    tree.add("angular_damping_z", angular_damping_z);
}

void RSC_SimulationRigidBody::_deserialize(RS_RSCArchive &archive) {
    archive.deserialize("constraint_iterations", constraint_iterations);
    archive.deserialize(
        "constraint_position_correction_ratio", constraint_position_correction_ratio
    );
    archive.deserialize("constraint_warm_start_damping_z", constraint_warm_start_damping_z);
    archive.deserialize("constraint_stiffness_initial", constraint_stiffness_initial);
    archive.deserialize("constraint_stiffness_min_threshold", constraint_stiffness_min_threshold);
    archive.deserialize("constraint_stiffness_max_threshold", constraint_stiffness_max_threshold);
    archive.deserialize(
        "constraint_stiffness_auto_adjust_watt_threshold",
        constraint_stiffness_auto_adjust_watt_threshold
    );
    archive.deserialize(
        "constraint_stiffness_auto_adjust_step", constraint_stiffness_auto_adjust_step
    );
    archive.deserialize("contact_iterations", contact_iterations);
    archive.deserialize(
        "contact_position_correction_iterations", contact_position_correction_iterations
    );
    archive.deserialize("contact_manifold_size", contact_manifold_size);
    archive.deserialize("contact_position_correction_ratio", contact_position_correction_ratio);
    archive.deserialize("contact_warm_start_damping_z", contact_warm_start_damping_z);
    archive.deserialize("contact_slop", contact_slop);
    archive.deserialize("linear_damping_z", linear_damping_z);
    archive.deserialize("angular_damping_z", angular_damping_z);
}

void RSC_SimulationRigidBody::_serialize(RS_RSCArchive &archive) const {
    archive.serialize("constraint_iterations", constraint_iterations);
    archive.serialize("constraint_position_correction_ratio", constraint_position_correction_ratio);
    archive.serialize("constraint_warm_start_damping_z", constraint_warm_start_damping_z);
    archive.serialize("constraint_stiffness_initial", constraint_stiffness_initial);
    archive.serialize("constraint_stiffness_min_threshold", constraint_stiffness_min_threshold);
    archive.serialize("constraint_stiffness_max_threshold", constraint_stiffness_max_threshold);
    archive.serialize(
        "constraint_stiffness_auto_adjust_watt_threshold",
        constraint_stiffness_auto_adjust_watt_threshold
    );
    archive.serialize(
        "constraint_stiffness_auto_adjust_step", constraint_stiffness_auto_adjust_step
    );
    archive.serialize("contact_iterations", contact_iterations);
    archive.serialize(
        "contact_position_correction_iterations", contact_position_correction_iterations
    );
    archive.serialize("contact_manifold_size", contact_manifold_size);
    archive.serialize("contact_position_correction_ratio", contact_position_correction_ratio);
    archive.serialize("contact_warm_start_damping_z", contact_warm_start_damping_z);
    archive.serialize("contact_slop", contact_slop);
    archive.serialize("linear_damping_z", linear_damping_z);
    archive.serialize("angular_damping_z", angular_damping_z);
}

bool RSC_SimulationContact::operator==(const RSC_SimulationContact &other) const {
    return RSC_Base::operator==(other) &&
           bvh_rebuild_sub_interval == other.bvh_rebuild_sub_interval &&
           bvh_refit_sub_interval == other.bvh_refit_sub_interval;
}

void RSC_SimulationContact::_validate(RS_RSCValidator &validator) const {
    validator.submitValidatorIfNotExists("RSC_SimulationContact::_validate", this, [this] {
        RSC_EXPECT_GT(RSC_SimulationContact, bvh_rebuild_sub_interval, 0);
        RSC_EXPECT_GT(RSC_SimulationContact, bvh_refit_sub_interval, 0);
        if (bvh_rebuild_sub_interval % bvh_refit_sub_interval != 0) {
            RS_THROW(RS_InvalidCharacterizationException(
                "RSC_SimulationContact: bvh_rebuild_sub_interval ({}) must be a multiple of "
                "bvh_refit_sub_interval ({})",
                bvh_rebuild_sub_interval,
                bvh_refit_sub_interval
            ));
        }
    });
}

void RSC_SimulationContact::_read(const RS_RSCFileTreeReader &tree) {
    bvh_rebuild_sub_interval = tree.get("bvh_rebuild_sub_interval", bvh_rebuild_sub_interval);
    bvh_refit_sub_interval = tree.get("bvh_refit_sub_interval", bvh_refit_sub_interval);
}

void RSC_SimulationContact::_write(RS_RSCFileTreeWriter &tree) const {
    tree.add("bvh_rebuild_sub_interval", bvh_rebuild_sub_interval);
    tree.add("bvh_refit_sub_interval", bvh_refit_sub_interval);
}

void RSC_SimulationContact::_deserialize(RS_RSCArchive &archive) {
    archive.deserialize("bvh_rebuild_sub_interval", bvh_rebuild_sub_interval);
    archive.deserialize("bvh_refit_sub_interval", bvh_refit_sub_interval);
}

void RSC_SimulationContact::_serialize(RS_RSCArchive &archive) const {
    archive.serialize("bvh_rebuild_sub_interval", bvh_rebuild_sub_interval);
    archive.serialize("bvh_refit_sub_interval", bvh_refit_sub_interval);
}

bool RSC_SimulationVisionLight::operator==(const RSC_SimulationVisionLight &other) const {
    return RSC_Base::operator==(other) && light_bin_cell_size == other.light_bin_cell_size &&
           light_bin_probe_num == other.light_bin_probe_num;
}

void RSC_SimulationVisionLight::_validate(RS_RSCValidator &validator) const {
    validator.submitValidatorIfNotExists("RSC_SimulationVisionLight::_validate", this, [this] {
        RSC_EXPECT_GT(RSC_SimulationVisionLight, light_bin_cell_size, 0);
        if (light_bin_probe_num != 1 && light_bin_probe_num != 7) {
            RS_THROW(RS_InvalidCharacterizationException(
                "Invalid RSC_SimulationVisionLight, light_bin_probe_num must be 1 or 7"
            ));
        }
    });
}

void RSC_SimulationVisionLight::_read(const RS_RSCFileTreeReader &tree) {
    light_bin_cell_size = tree.get<RFloat>("light_bin_cell_size", light_bin_cell_size);
    light_bin_probe_num = tree.get<RSize>("light_bin_probe_num", light_bin_probe_num);
}

void RSC_SimulationVisionLight::_write(RS_RSCFileTreeWriter &tree) const {
    tree.add("light_bin_cell_size", light_bin_cell_size);
    tree.add("light_bin_probe_num", light_bin_probe_num);
}

void RSC_SimulationVisionLight::_deserialize(RS_RSCArchive &archive) {
    archive.deserialize("light_bin_cell_size", light_bin_cell_size);
    archive.deserialize("light_bin_probe_num", light_bin_probe_num);
}

void RSC_SimulationVisionLight::_serialize(RS_RSCArchive &archive) const {
    archive.serialize("light_bin_cell_size", light_bin_cell_size);
    archive.serialize("light_bin_probe_num", light_bin_probe_num);
}

bool RSC_SimulationVisionTrace::operator==(const RSC_SimulationVisionTrace &other) const {
    return RSC_Base::operator==(other) && firefly_cap == other.firefly_cap &&
           russian_roulette_start_depth == other.russian_roulette_start_depth;
}

void RSC_SimulationVisionTrace::_validate(RS_RSCValidator &validator) const {
    validator.submitValidatorIfNotExists("RSC_SimulationVisionTrace::_validate", this, [this] {
        RSC_EXPECT_GT(RSC_SimulationVisionTrace, firefly_cap, 0);
    });
}

void RSC_SimulationVisionTrace::_read(const RS_RSCFileTreeReader &tree) {
    firefly_cap = tree.get<RFloat>("firefly_cap", firefly_cap);
    russian_roulette_start_depth =
        tree.get<RSize>("russian_roulette_start_depth", russian_roulette_start_depth);
}

void RSC_SimulationVisionTrace::_write(RS_RSCFileTreeWriter &tree) const {
    tree.add("firefly_cap", firefly_cap);
    tree.add("russian_roulette_start_depth", russian_roulette_start_depth);
}

void RSC_SimulationVisionTrace::_deserialize(RS_RSCArchive &archive) {
    archive.deserialize("firefly_cap", firefly_cap);
    archive.deserialize("russian_roulette_start_depth", russian_roulette_start_depth);
}

void RSC_SimulationVisionTrace::_serialize(RS_RSCArchive &archive) const {
    archive.serialize("firefly_cap", firefly_cap);
    archive.serialize("russian_roulette_start_depth", russian_roulette_start_depth);
}

bool RSC_SimulationVisionReSTIR::operator==(const RSC_SimulationVisionReSTIR &other) const {
    return RSC_Base::operator==(other) && is_enabled == other.is_enabled &&
           disocclusion_position_threshold == other.disocclusion_position_threshold &&
           disocclusion_normal_threshold == other.disocclusion_normal_threshold &&
           max_specular_chain == other.max_specular_chain && di_m_cap == other.di_m_cap &&
           di_spatial_neighbors == other.di_spatial_neighbors &&
           di_spatial_radius == other.di_spatial_radius &&
           is_gi_bounce_nee_enabled == other.is_gi_bounce_nee_enabled &&
           gi_m_cap == other.gi_m_cap && gi_spatial_neighbors == other.gi_spatial_neighbors &&
           gi_spatial_radius == other.gi_spatial_radius &&
           gi_validation_period == other.gi_validation_period;
}

void RSC_SimulationVisionReSTIR::_validate(RS_RSCValidator &validator) const {
    validator.submitValidatorIfNotExists("RSC_SimulationVisionReSTIR::_validate", this, [this] {
        RSC_EXPECT_GT(RSC_SimulationVisionReSTIR, disocclusion_position_threshold, 0);
        RSC_EXPECT_GT(RSC_SimulationVisionReSTIR, disocclusion_normal_threshold, 0);
        RSC_EXPECT_LE(RSC_SimulationVisionReSTIR, disocclusion_normal_threshold, 1);
        RSC_EXPECT_GE(RSC_SimulationVisionReSTIR, max_specular_chain, 1);
        RSC_EXPECT_GE(RSC_SimulationVisionReSTIR, di_m_cap, 1);
        RSC_EXPECT_GT(RSC_SimulationVisionReSTIR, di_spatial_radius, 0);
        RSC_EXPECT_GE(RSC_SimulationVisionReSTIR, gi_m_cap, 1);
        RSC_EXPECT_GT(RSC_SimulationVisionReSTIR, gi_spatial_radius, 0);
    });
}

void RSC_SimulationVisionReSTIR::_read(const RS_RSCFileTreeReader &tree) {
    is_enabled = tree.get<bool>("is_enabled", is_enabled);
    disocclusion_position_threshold =
        tree.get<RFloat>("disocclusion_position_threshold", disocclusion_position_threshold);
    disocclusion_normal_threshold =
        tree.get<RFloat>("disocclusion_normal_threshold", disocclusion_normal_threshold);
    max_specular_chain = tree.get<RSize>("max_specular_chain", max_specular_chain);
    di_m_cap = tree.get<RSize>("di_m_cap", di_m_cap);
    di_spatial_neighbors = tree.get<RSize>("di_spatial_neighbors", di_spatial_neighbors);
    di_spatial_radius = tree.get<RFloat>("di_spatial_radius", di_spatial_radius);
    is_gi_bounce_nee_enabled = tree.get<bool>("is_gi_bounce_nee_enabled", is_gi_bounce_nee_enabled);
    gi_m_cap = tree.get<RSize>("gi_m_cap", gi_m_cap);
    gi_spatial_neighbors = tree.get<RSize>("gi_spatial_neighbors", gi_spatial_neighbors);
    gi_spatial_radius = tree.get<RFloat>("gi_spatial_radius", gi_spatial_radius);
    gi_validation_period = tree.get<RSize>("gi_validation_period", gi_validation_period);
}

void RSC_SimulationVisionReSTIR::_write(RS_RSCFileTreeWriter &tree) const {
    tree.add("is_enabled", is_enabled);
    tree.add("disocclusion_position_threshold", disocclusion_position_threshold);
    tree.add("disocclusion_normal_threshold", disocclusion_normal_threshold);
    tree.add("max_specular_chain", max_specular_chain);
    tree.add("di_m_cap", di_m_cap);
    tree.add("di_spatial_neighbors", di_spatial_neighbors);
    tree.add("di_spatial_radius", di_spatial_radius);
    tree.add("is_gi_bounce_nee_enabled", is_gi_bounce_nee_enabled);
    tree.add("gi_m_cap", gi_m_cap);
    tree.add("gi_spatial_neighbors", gi_spatial_neighbors);
    tree.add("gi_spatial_radius", gi_spatial_radius);
    tree.add("gi_validation_period", gi_validation_period);
}

void RSC_SimulationVisionReSTIR::_deserialize(RS_RSCArchive &archive) {
    archive.deserialize("is_enabled", is_enabled);
    archive.deserialize("disocclusion_position_threshold", disocclusion_position_threshold);
    archive.deserialize("disocclusion_normal_threshold", disocclusion_normal_threshold);
    archive.deserialize("max_specular_chain", max_specular_chain);
    archive.deserialize("di_m_cap", di_m_cap);
    archive.deserialize("di_spatial_neighbors", di_spatial_neighbors);
    archive.deserialize("di_spatial_radius", di_spatial_radius);
    archive.deserialize("is_gi_bounce_nee_enabled", is_gi_bounce_nee_enabled);
    archive.deserialize("gi_m_cap", gi_m_cap);
    archive.deserialize("gi_spatial_neighbors", gi_spatial_neighbors);
    archive.deserialize("gi_spatial_radius", gi_spatial_radius);
    archive.deserialize("gi_validation_period", gi_validation_period);
}

void RSC_SimulationVisionReSTIR::_serialize(RS_RSCArchive &archive) const {
    archive.serialize("is_enabled", is_enabled);
    archive.serialize("disocclusion_position_threshold", disocclusion_position_threshold);
    archive.serialize("disocclusion_normal_threshold", disocclusion_normal_threshold);
    archive.serialize("max_specular_chain", max_specular_chain);
    archive.serialize("di_m_cap", di_m_cap);
    archive.serialize("di_spatial_neighbors", di_spatial_neighbors);
    archive.serialize("di_spatial_radius", di_spatial_radius);
    archive.serialize("is_gi_bounce_nee_enabled", is_gi_bounce_nee_enabled);
    archive.serialize("gi_m_cap", gi_m_cap);
    archive.serialize("gi_spatial_neighbors", gi_spatial_neighbors);
    archive.serialize("gi_spatial_radius", gi_spatial_radius);
    archive.serialize("gi_validation_period", gi_validation_period);
}

bool RSC_SimulationVisionDenoiseNone::operator==(
    const RSC_SimulationVisionDenoiseNone &other
) const {
    return RSC_Base::operator==(other);
}

void RSC_SimulationVisionDenoiseNone::_validate(RS_RSCValidator &) const {}

void RSC_SimulationVisionDenoiseNone::_read(const RS_RSCFileTreeReader &) {}

void RSC_SimulationVisionDenoiseNone::_write(RS_RSCFileTreeWriter &) const {}

void RSC_SimulationVisionDenoiseNone::_deserialize(RS_RSCArchive &) {}

void RSC_SimulationVisionDenoiseNone::_serialize(RS_RSCArchive &) const {}

bool RSC_SimulationVisionDenoiseAtrous::operator==(
    const RSC_SimulationVisionDenoiseAtrous &other
) const {
    return RSC_Base::operator==(other) && atrous_iterations == other.atrous_iterations &&
           atrous_min_passes == other.atrous_min_passes && sigma_color == other.sigma_color &&
           sigma_normal == other.sigma_normal && sigma_depth == other.sigma_depth;
}

void RSC_SimulationVisionDenoiseAtrous::_validate(RS_RSCValidator &validator) const {
    validator.submitValidatorIfNotExists(
        "RSC_SimulationVisionDenoiseAtrous::_validate", this, [this] {
            RSC_EXPECT_GT(RSC_SimulationVisionDenoiseAtrous, atrous_iterations, 0);
            RSC_EXPECT_GE(RSC_SimulationVisionDenoiseAtrous, atrous_min_passes, 0);
            RSC_EXPECT_GT(RSC_SimulationVisionDenoiseAtrous, sigma_color, 0);
            RSC_EXPECT_GT(RSC_SimulationVisionDenoiseAtrous, sigma_normal, 0);
            RSC_EXPECT_GT(RSC_SimulationVisionDenoiseAtrous, sigma_depth, 0);
        }
    );
}

void RSC_SimulationVisionDenoiseAtrous::_read(const RS_RSCFileTreeReader &tree) {
    atrous_iterations = tree.get<RSize>("atrous_iterations", atrous_iterations);
    atrous_min_passes = tree.get<RSize>("atrous_min_passes", atrous_min_passes);
    sigma_color = tree.get<RFloat>("sigma_color", sigma_color);
    sigma_normal = tree.get<RFloat>("sigma_normal", sigma_normal);
    sigma_depth = tree.get<RFloat>("sigma_depth", sigma_depth);
}

void RSC_SimulationVisionDenoiseAtrous::_write(RS_RSCFileTreeWriter &tree) const {
    tree.add("atrous_iterations", atrous_iterations);
    tree.add("atrous_min_passes", atrous_min_passes);
    tree.add("sigma_color", sigma_color);
    tree.add("sigma_normal", sigma_normal);
    tree.add("sigma_depth", sigma_depth);
}

void RSC_SimulationVisionDenoiseAtrous::_deserialize(RS_RSCArchive &archive) {
    archive.deserialize("atrous_iterations", atrous_iterations);
    archive.deserialize("atrous_min_passes", atrous_min_passes);
    archive.deserialize("sigma_color", sigma_color);
    archive.deserialize("sigma_normal", sigma_normal);
    archive.deserialize("sigma_depth", sigma_depth);
}

void RSC_SimulationVisionDenoiseAtrous::_serialize(RS_RSCArchive &archive) const {
    archive.serialize("atrous_iterations", atrous_iterations);
    archive.serialize("atrous_min_passes", atrous_min_passes);
    archive.serialize("sigma_color", sigma_color);
    archive.serialize("sigma_normal", sigma_normal);
    archive.serialize("sigma_depth", sigma_depth);
}

bool RSC_SimulationVisionDenoiseSVGF::operator==(
    const RSC_SimulationVisionDenoiseSVGF &other
) const {
    return RSC_Base::operator==(other) && atrous_iterations == other.atrous_iterations &&
           atrous_min_passes == other.atrous_min_passes && sigma_color == other.sigma_color &&
           sigma_normal == other.sigma_normal && sigma_depth == other.sigma_depth &&
           temporal_alpha == other.temporal_alpha &&
           temporal_alpha_moments == other.temporal_alpha_moments &&
           temporal_min_history == other.temporal_min_history;
}

void RSC_SimulationVisionDenoiseSVGF::_validate(RS_RSCValidator &validator) const {
    validator.submitValidatorIfNotExists(
        "RSC_SimulationVisionDenoiseSVGF::_validate", this, [this] {
            RSC_EXPECT_GT(RSC_SimulationVisionDenoiseSVGF, atrous_iterations, 0);
            RSC_EXPECT_GE(RSC_SimulationVisionDenoiseSVGF, atrous_min_passes, 0);
            RSC_EXPECT_GT(RSC_SimulationVisionDenoiseSVGF, sigma_color, 0);
            RSC_EXPECT_GT(RSC_SimulationVisionDenoiseSVGF, sigma_normal, 0);
            RSC_EXPECT_GT(RSC_SimulationVisionDenoiseSVGF, sigma_depth, 0);
            RSC_EXPECT_GT(RSC_SimulationVisionDenoiseSVGF, temporal_alpha, 0);
            RSC_EXPECT_GT(RSC_SimulationVisionDenoiseSVGF, temporal_alpha_moments, 0);
            RSC_EXPECT_GE(RSC_SimulationVisionDenoiseSVGF, temporal_min_history, 1);
        }
    );
}

void RSC_SimulationVisionDenoiseSVGF::_read(const RS_RSCFileTreeReader &tree) {
    atrous_iterations = tree.get<RSize>("atrous_iterations", atrous_iterations);
    atrous_min_passes = tree.get<RSize>("atrous_min_passes", atrous_min_passes);
    sigma_color = tree.get<RFloat>("sigma_color", sigma_color);
    sigma_normal = tree.get<RFloat>("sigma_normal", sigma_normal);
    sigma_depth = tree.get<RFloat>("sigma_depth", sigma_depth);
    temporal_alpha = tree.get<RFloat>("temporal_alpha", temporal_alpha);
    temporal_alpha_moments = tree.get<RFloat>("temporal_alpha_moments", temporal_alpha_moments);
    temporal_min_history = tree.get<RFloat>("temporal_min_history", temporal_min_history);
}

void RSC_SimulationVisionDenoiseSVGF::_write(RS_RSCFileTreeWriter &tree) const {
    tree.add("atrous_iterations", atrous_iterations);
    tree.add("atrous_min_passes", atrous_min_passes);
    tree.add("sigma_color", sigma_color);
    tree.add("sigma_normal", sigma_normal);
    tree.add("sigma_depth", sigma_depth);
    tree.add("temporal_alpha", temporal_alpha);
    tree.add("temporal_alpha_moments", temporal_alpha_moments);
    tree.add("temporal_min_history", temporal_min_history);
}

void RSC_SimulationVisionDenoiseSVGF::_deserialize(RS_RSCArchive &archive) {
    archive.deserialize("atrous_iterations", atrous_iterations);
    archive.deserialize("atrous_min_passes", atrous_min_passes);
    archive.deserialize("sigma_color", sigma_color);
    archive.deserialize("sigma_normal", sigma_normal);
    archive.deserialize("sigma_depth", sigma_depth);
    archive.deserialize("temporal_alpha", temporal_alpha);
    archive.deserialize("temporal_alpha_moments", temporal_alpha_moments);
    archive.deserialize("temporal_min_history", temporal_min_history);
}

void RSC_SimulationVisionDenoiseSVGF::_serialize(RS_RSCArchive &archive) const {
    archive.serialize("atrous_iterations", atrous_iterations);
    archive.serialize("atrous_min_passes", atrous_min_passes);
    archive.serialize("sigma_color", sigma_color);
    archive.serialize("sigma_normal", sigma_normal);
    archive.serialize("sigma_depth", sigma_depth);
    archive.serialize("temporal_alpha", temporal_alpha);
    archive.serialize("temporal_alpha_moments", temporal_alpha_moments);
    archive.serialize("temporal_min_history", temporal_min_history);
}

bool RSC_SimulationVision::operator==(const RSC_SimulationVision &other) const {
    return RSC_Base::operator==(other) && light == other.light && trace == other.trace &&
           restir == other.restir && denoise == other.denoise;
}

void RSC_SimulationVision::_validate(RS_RSCValidator &validator) const {
    light.validate(validator);
    trace.validate(validator);
    restir.validate(validator);
    denoise.visit([&validator](const auto &d) { d.validate(validator); });
}

void RSC_SimulationVision::_read(const RS_RSCFileTreeReader &tree) {
    if (tree.hasChild("light")) {
        light.read(tree.getChild("light"));
    }
    if (tree.hasChild("trace")) {
        trace.read(tree.getChild("trace"));
    }
    if (tree.hasChild("restir")) {
        restir.read(tree.getChild("restir"));
    }
    if (tree.hasChild("denoise")) {
        auto denoise_tree = tree.getChild("denoise");
        auto children = denoise_tree.getChildren();
        if (children.empty()) {
            denoise = RSC_SimulationVisionDenoiseNone{};
        } else if (children.size() != 1) {
            RS_THROW(RS_InvalidCharacterizationException(
                "denoise must have exactly one alternative child"
            ));
        } else {
            auto &[tag, body] = children.front();
            if (tag == "none") {
                denoise = RSC_SimulationVisionDenoiseNone{};
            } else if (tag == "atrous") {
                RSC_SimulationVisionDenoiseAtrous d;
                d.read(body);
                denoise = d;
            } else if (tag == "svgf") {
                RSC_SimulationVisionDenoiseSVGF d;
                d.read(body);
                denoise = d;
            } else {
                RS_THROW(RS_InvalidCharacterizationException("Unknown denoise tag: {}", tag));
            }
        }
    }
}

void RSC_SimulationVision::_write(RS_RSCFileTreeWriter &tree) const {
    light.write(tree.addChild("light"));
    trace.write(tree.addChild("trace"));
    restir.write(tree.addChild("restir"));
    auto denoise_tree = tree.addChild("denoise");
    denoise.visit([&denoise_tree](const auto &d) {
        using T = std::decay_t<decltype(d)>;
        if constexpr (std::is_same_v<T, RSC_SimulationVisionDenoiseNone>) {
            denoise_tree.addChild("none");
        } else if constexpr (std::is_same_v<T, RSC_SimulationVisionDenoiseAtrous>) {
            d.write(denoise_tree.addChild("atrous"));
        } else if constexpr (std::is_same_v<T, RSC_SimulationVisionDenoiseSVGF>) {
            d.write(denoise_tree.addChild("svgf"));
        }
    });
}

void RSC_SimulationVision::_deserialize(RS_RSCArchive &archive) {
    archive.deserialize("light", light);
    archive.deserialize("trace", trace);
    archive.deserialize("restir", restir);
    archive.deserializeVariant("denoise", denoise);
}

void RSC_SimulationVision::_serialize(RS_RSCArchive &archive) const {
    archive.serialize("light", light);
    archive.serialize("trace", trace);
    archive.serialize("restir", restir);
    archive.serializeVariant("denoise", denoise);
}

bool RSC_SimulationSentinel::operator==(const RSC_SimulationSentinel &other) const {
    return RSC_Base::operator==(other) && is_enabled == other.is_enabled &&
           degenerate_min_dt == other.degenerate_min_dt;
}

void RSC_SimulationSentinel::_validate(RS_RSCValidator &) const {}

void RSC_SimulationSentinel::_read(const RS_RSCFileTreeReader &tree) {
    is_enabled = tree.get("is_enabled", is_enabled);
    degenerate_min_dt = tree.get<RFloat>("degenerate_min_dt", degenerate_min_dt);
}

void RSC_SimulationSentinel::_write(RS_RSCFileTreeWriter &tree) const {
    tree.add("is_enabled", is_enabled);
    tree.add("degenerate_min_dt", degenerate_min_dt);
}

void RSC_SimulationSentinel::_deserialize(RS_RSCArchive &archive) {
    archive.deserialize("is_enabled", is_enabled);
    archive.deserialize("degenerate_min_dt", degenerate_min_dt);
}

void RSC_SimulationSentinel::_serialize(RS_RSCArchive &archive) const {
    archive.serialize("is_enabled", is_enabled);
    archive.serialize("degenerate_min_dt", degenerate_min_dt);
}

bool RSC_SimulationControl::operator==(const RSC_SimulationControl &other) const {
    return RSC_Base::operator==(other) && frequency == other.frequency;
}

void RSC_SimulationControl::_validate(RS_RSCValidator &validator) const {
    validator.submitValidatorIfNotExists("RSC_SimulationControl::_validate", this, [this] {
        RSC_EXPECT_GT(RSC_SimulationControl, frequency, 0);
    });
}

void RSC_SimulationControl::_read(const RS_RSCFileTreeReader &tree) {
    frequency = tree.get("frequency", frequency);
}

void RSC_SimulationControl::_write(RS_RSCFileTreeWriter &tree) const {
    tree.add("frequency", frequency);
}

void RSC_SimulationControl::_deserialize(RS_RSCArchive &archive) {
    archive.deserialize("frequency", frequency);
}

void RSC_SimulationControl::_serialize(RS_RSCArchive &archive) const {
    archive.serialize("frequency", frequency);
}

bool RSC_SimulationRecord::operator==(const RSC_SimulationRecord &other) const {
    return RSC_Base::operator==(other) && frequency == other.frequency;
}

void RSC_SimulationRecord::_validate(RS_RSCValidator &validator) const {
    validator.submitValidatorIfNotExists("RSC_SimulationRecord::_validate", this, [this] {
        RSC_EXPECT_GT(RSC_SimulationRecord, frequency, 0);
    });
}

void RSC_SimulationRecord::_read(const RS_RSCFileTreeReader &tree) {
    frequency = tree.get("frequency", frequency);
}

void RSC_SimulationRecord::_write(RS_RSCFileTreeWriter &tree) const {
    tree.add("frequency", frequency);
}

void RSC_SimulationRecord::_deserialize(RS_RSCArchive &archive) {
    archive.deserialize("frequency", frequency);
}

void RSC_SimulationRecord::_serialize(RS_RSCArchive &archive) const {
    archive.serialize("frequency", frequency);
}

bool RSC_SimulationUserAuthenticationConstant::operator==(
    const RSC_SimulationUserAuthenticationConstant &other
) const {
    return RSC_Base::operator==(other) && accounts == other.accounts;
}

void RSC_SimulationUserAuthenticationConstant::_validate(RS_RSCValidator &validator) const {
    validator.submitValidatorIfNotExists(
        "RSC_SimulationUserAuthenticationConstant::_validate", this, [this] {
            std::unordered_set<std::string> seen;
            for (const Account &one : accounts) {
                if (one.name.empty()) {
                    RS_THROW(RS_InvalidCharacterizationException(
                        "RSC_SimulationUserAuthenticationConstant: an account carries no name"
                    ));
                }
                if (one.name == RS_WORLD_ROOT_USER) {
                    RS_THROW(RS_InvalidCharacterizationException(
                        "RSC_SimulationUserAuthenticationConstant: account name '{}' is the "
                        "world's root user and cannot be written",
                        one.name
                    ));
                }
                if (!seen.insert(one.name).second) {
                    RS_THROW(RS_InvalidCharacterizationException(
                        "RSC_SimulationUserAuthenticationConstant: account name '{}' appears twice",
                        one.name
                    ));
                }
            }
        }
    );
}

void RSC_SimulationUserAuthenticationConstant::_read(const RS_RSCFileTreeReader &tree) {
    accounts.clear();
    for (const auto &element : tree.getArray("accounts")) {
        Account one;
        one.name = element.get<std::string>("name", one.name);
        one.password = element.get<std::string>("password", one.password);
        one.type = readEnum<RSE_SimulationUserType>(element, "type", one.type);
        accounts.push_back(one);
    }
}

void RSC_SimulationUserAuthenticationConstant::_write(RS_RSCFileTreeWriter &tree) const {
    auto array = tree.addArray("accounts");
    for (const Account &one : accounts) {
        auto element = array.add();
        element.add("name", one.name);
        element.add("password", one.password);
        writeEnum(element, "type", one.type);
    }
}

void RSC_SimulationUserAuthenticationConstant::_deserialize(RS_RSCArchive &archive) {
    archive.deserialize("accounts", accounts);
}

void RSC_SimulationUserAuthenticationConstant::_serialize(RS_RSCArchive &archive) const {
    archive.serialize("accounts", accounts);
}

bool RSC_SimulationUser::operator==(const RSC_SimulationUser &other) const {
    return RSC_Base::operator==(other) && authentication == other.authentication;
}

void RSC_SimulationUser::_validate(RS_RSCValidator &validator) const {
    authentication.visit([&validator](const auto &a) { a.validate(validator); });
}

void RSC_SimulationUser::_read(const RS_RSCFileTreeReader &tree) {
    if (tree.hasChild("authentication")) {
        auto authentication_tree = tree.getChild("authentication");
        auto children = authentication_tree.getChildren();
        if (children.empty()) {
            authentication = RSC_SimulationUserAuthenticationConstant{};
        } else if (children.size() != 1) {
            RS_THROW(RS_InvalidCharacterizationException(
                "authentication must have exactly one alternative child"
            ));
        } else {
            auto &[tag, body] = children.front();
            if (tag == "constant") {
                RSC_SimulationUserAuthenticationConstant a;
                a.read(body);
                authentication = a;
            } else {
                RS_THROW(
                    RS_InvalidCharacterizationException("Unknown authentication tag: {}", tag)
                );
            }
        }
    }
}

void RSC_SimulationUser::_write(RS_RSCFileTreeWriter &tree) const {
    auto authentication_tree = tree.addChild("authentication");
    authentication.visit([&authentication_tree](const auto &a) {
        using T = std::decay_t<decltype(a)>;
        if constexpr (std::is_same_v<T, RSC_SimulationUserAuthenticationConstant>) {
            a.write(authentication_tree.addChild("constant"));
        }
    });
}

void RSC_SimulationUser::_deserialize(RS_RSCArchive &archive) {
    archive.deserializeVariant("authentication", authentication);
}

void RSC_SimulationUser::_serialize(RS_RSCArchive &archive) const {
    archive.serializeVariant("authentication", authentication);
}

bool RSC_SimulationRemoteSecurity::operator==(const RSC_SimulationRemoteSecurity &other) const {
    return RSC_Base::operator==(other) && is_tls_enabled == other.is_tls_enabled &&
           is_self_signed == other.is_self_signed && cert_path == other.cert_path &&
           key_path == other.key_path;
}

void RSC_SimulationRemoteSecurity::_validate(RS_RSCValidator &validator) const {
    validator.submitValidatorIfNotExists("RSC_SimulationRemoteSecurity::_validate", this, [this] {
        if (is_tls_enabled && !is_self_signed) {
            RSC_EXPECT_NOT_EMPTY(RSC_SimulationRemoteSecurity, cert_path);
            RSC_EXPECT_NOT_EMPTY(RSC_SimulationRemoteSecurity, key_path);
        }
    });
}

void RSC_SimulationRemoteSecurity::_read(const RS_RSCFileTreeReader &tree) {
    is_tls_enabled = tree.get("is_tls_enabled", is_tls_enabled);
    is_self_signed = tree.get("is_self_signed", is_self_signed);
    cert_path = tree.get("cert_path", cert_path);
    key_path = tree.get("key_path", key_path);
}

void RSC_SimulationRemoteSecurity::_write(RS_RSCFileTreeWriter &tree) const {
    tree.add("is_tls_enabled", is_tls_enabled);
    tree.add("is_self_signed", is_self_signed);
    tree.add("cert_path", cert_path);
    tree.add("key_path", key_path);
}

void RSC_SimulationRemoteSecurity::_deserialize(RS_RSCArchive &archive) {
    archive.deserialize("is_tls_enabled", is_tls_enabled);
    archive.deserialize("is_self_signed", is_self_signed);
    archive.deserialize("cert_path", cert_path);
    archive.deserialize("key_path", key_path);
}

void RSC_SimulationRemoteSecurity::_serialize(RS_RSCArchive &archive) const {
    archive.serialize("is_tls_enabled", is_tls_enabled);
    archive.serialize("is_self_signed", is_self_signed);
    archive.serialize("cert_path", cert_path);
    archive.serialize("key_path", key_path);
}

bool RSC_SimulationRemoteBasicEncoderZstd::operator==(
    const RSC_SimulationRemoteBasicEncoderZstd &other
) const {
    return RSC_Base::operator==(other) && thread_num == other.thread_num;
}

void RSC_SimulationRemoteBasicEncoderZstd::_validate(RS_RSCValidator &validator) const {
    validator.submitValidatorIfNotExists(
        "RSC_SimulationRemoteBasicEncoderZstd::_validate", this, [this] {
            RSC_EXPECT_GT(RSC_SimulationRemoteBasicEncoderZstd, thread_num, 0);
        }
    );
}

void RSC_SimulationRemoteBasicEncoderZstd::_read(const RS_RSCFileTreeReader &tree) {
    thread_num = tree.get<RSize>("thread_num", thread_num);
}

void RSC_SimulationRemoteBasicEncoderZstd::_write(RS_RSCFileTreeWriter &tree) const {
    tree.add("thread_num", thread_num);
}

void RSC_SimulationRemoteBasicEncoderZstd::_deserialize(RS_RSCArchive &archive) {
    archive.deserialize("thread_num", thread_num);
}

void RSC_SimulationRemoteBasicEncoderZstd::_serialize(RS_RSCArchive &archive) const {
    archive.serialize("thread_num", thread_num);
}

bool RSC_SimulationRemoteVideoEncoderSoftwareAv1::operator==(
    const RSC_SimulationRemoteVideoEncoderSoftwareAv1 &other
) const {
    return RSC_Base::operator==(other) && is_lossless == other.is_lossless &&
           bitrate == other.bitrate && preset == other.preset && thread_num == other.thread_num;
}

void RSC_SimulationRemoteVideoEncoderSoftwareAv1::_validate(RS_RSCValidator &validator) const {
    validator.submitValidatorIfNotExists(
        "RSC_SimulationRemoteVideoEncoderSoftwareAv1::_validate", this, [this] {
            RSC_EXPECT_GT(RSC_SimulationRemoteVideoEncoderSoftwareAv1, bitrate, 0);
            RSC_EXPECT_LE(RSC_SimulationRemoteVideoEncoderSoftwareAv1, preset, 13);
            RSC_EXPECT_GT(RSC_SimulationRemoteVideoEncoderSoftwareAv1, thread_num, 0);
        }
    );
}

void RSC_SimulationRemoteVideoEncoderSoftwareAv1::_read(const RS_RSCFileTreeReader &tree) {
    is_lossless = tree.get("is_lossless", is_lossless);
    bitrate = tree.get<RSize>("bitrate", bitrate);
    preset = tree.get<RSize>("preset", preset);
    thread_num = tree.get<RSize>("thread_num", thread_num);
}

void RSC_SimulationRemoteVideoEncoderSoftwareAv1::_write(RS_RSCFileTreeWriter &tree) const {
    tree.add("is_lossless", is_lossless);
    tree.add("bitrate", bitrate);
    tree.add("preset", preset);
    tree.add("thread_num", thread_num);
}

void RSC_SimulationRemoteVideoEncoderSoftwareAv1::_deserialize(RS_RSCArchive &archive) {
    archive.deserialize("is_lossless", is_lossless);
    archive.deserialize("bitrate", bitrate);
    archive.deserialize("preset", preset);
    archive.deserialize("thread_num", thread_num);
}

void RSC_SimulationRemoteVideoEncoderSoftwareAv1::_serialize(RS_RSCArchive &archive) const {
    archive.serialize("is_lossless", is_lossless);
    archive.serialize("bitrate", bitrate);
    archive.serialize("preset", preset);
    archive.serialize("thread_num", thread_num);
}

bool RSC_SimulationRemoteCodec::operator==(const RSC_SimulationRemoteCodec &other) const {
    return RSC_Base::operator==(other) && is_encoding_enabled == other.is_encoding_enabled &&
           video_encode_min_pixel_num == other.video_encode_min_pixel_num &&
           basic_encoder == other.basic_encoder && video_encoder == other.video_encoder;
}

void RSC_SimulationRemoteCodec::_validate(RS_RSCValidator &validator) const {
    validator.submitValidatorIfNotExists("RSC_SimulationRemoteCodec::_validate", this, [this] {
        RSC_EXPECT_GT(RSC_SimulationRemoteCodec, video_encode_min_pixel_num, 0);
    });
    basic_encoder.visit([&validator](const auto &e) { e.validate(validator); });
    video_encoder.visit([&validator](const auto &e) { e.validate(validator); });
}

void RSC_SimulationRemoteCodec::_read(const RS_RSCFileTreeReader &tree) {
    is_encoding_enabled = tree.get("is_encoding_enabled", is_encoding_enabled);
    video_encode_min_pixel_num =
        tree.get<RSize>("video_encode_min_pixel_num", video_encode_min_pixel_num);
    if (tree.hasChild("basic_encoder")) {
        auto basic_encoder_tree = tree.getChild("basic_encoder");
        auto children = basic_encoder_tree.getChildren();
        if (children.empty()) {
            basic_encoder = RSC_SimulationRemoteBasicEncoderZstd{};
        } else if (children.size() != 1) {
            RS_THROW(RS_InvalidCharacterizationException(
                "basic_encoder must have exactly one alternative child"
            ));
        } else {
            auto &[tag, body] = children.front();
            if (tag == "zstd") {
                RSC_SimulationRemoteBasicEncoderZstd e;
                e.read(body);
                basic_encoder = e;
            } else {
                RS_THROW(RS_InvalidCharacterizationException("Unknown basic_encoder tag: {}", tag));
            }
        }
    }
    if (tree.hasChild("video_encoder")) {
        auto video_encoder_tree = tree.getChild("video_encoder");
        auto children = video_encoder_tree.getChildren();
        if (children.empty()) {
            video_encoder = RSC_SimulationRemoteVideoEncoderSoftwareAv1{};
        } else if (children.size() != 1) {
            RS_THROW(RS_InvalidCharacterizationException(
                "video_encoder must have exactly one alternative child"
            ));
        } else {
            auto &[tag, body] = children.front();
            if (tag == "software_av1") {
                RSC_SimulationRemoteVideoEncoderSoftwareAv1 e;
                e.read(body);
                video_encoder = e;
            } else {
                RS_THROW(RS_InvalidCharacterizationException("Unknown video_encoder tag: {}", tag));
            }
        }
    }
}

void RSC_SimulationRemoteCodec::_write(RS_RSCFileTreeWriter &tree) const {
    tree.add("is_encoding_enabled", is_encoding_enabled);
    tree.add("video_encode_min_pixel_num", video_encode_min_pixel_num);
    auto basic_encoder_tree = tree.addChild("basic_encoder");
    basic_encoder.visit([&basic_encoder_tree](const auto &e) {
        using T = std::decay_t<decltype(e)>;
        if constexpr (std::is_same_v<T, RSC_SimulationRemoteBasicEncoderZstd>) {
            e.write(basic_encoder_tree.addChild("zstd"));
        }
    });
    auto video_encoder_tree = tree.addChild("video_encoder");
    video_encoder.visit([&video_encoder_tree](const auto &e) {
        using T = std::decay_t<decltype(e)>;
        if constexpr (std::is_same_v<T, RSC_SimulationRemoteVideoEncoderSoftwareAv1>) {
            e.write(video_encoder_tree.addChild("software_av1"));
        }
    });
}

void RSC_SimulationRemoteCodec::_deserialize(RS_RSCArchive &archive) {
    archive.deserialize("is_encoding_enabled", is_encoding_enabled);
    archive.deserialize("video_encode_min_pixel_num", video_encode_min_pixel_num);
    archive.deserializeVariant("basic_encoder", basic_encoder);
    archive.deserializeVariant("video_encoder", video_encoder);
}

void RSC_SimulationRemoteCodec::_serialize(RS_RSCArchive &archive) const {
    archive.serialize("is_encoding_enabled", is_encoding_enabled);
    archive.serialize("video_encode_min_pixel_num", video_encode_min_pixel_num);
    archive.serializeVariant("basic_encoder", basic_encoder);
    archive.serializeVariant("video_encoder", video_encoder);
}

bool RSC_SimulationRemote::operator==(const RSC_SimulationRemote &other) const {
    return RSC_Base::operator==(other) && is_enabled == other.is_enabled &&
           is_synchronous == other.is_synchronous && bind_address == other.bind_address &&
           port == other.port && control_timeout_seconds == other.control_timeout_seconds &&
           heartbeat_interval_seconds == other.heartbeat_interval_seconds &&
           heartbeat_timeout_seconds == other.heartbeat_timeout_seconds &&
           security == other.security && codec == other.codec;
}

void RSC_SimulationRemote::_validate(RS_RSCValidator &validator) const {
    validator.submitValidatorIfNotExists("RSC_SimulationRemote::_validate", this, [this] {
        RSC_EXPECT_GT(RSC_SimulationRemote, port, 0);
        RSC_EXPECT_GT(RSC_SimulationRemote, control_timeout_seconds, 0);
        RSC_EXPECT_GT(RSC_SimulationRemote, heartbeat_interval_seconds, 0);
        RSC_EXPECT_GT(RSC_SimulationRemote, heartbeat_timeout_seconds, 0);
    });
    security.validate(validator);
    codec.validate(validator);
}

void RSC_SimulationRemote::_read(const RS_RSCFileTreeReader &tree) {
    is_enabled = tree.get("is_enabled", is_enabled);
    is_synchronous = tree.get("is_synchronous", is_synchronous);
    bind_address = tree.get("bind_address", bind_address);
    port = tree.get<RSize>("port", port);
    control_timeout_seconds = tree.get<RFloat>("control_timeout_seconds", control_timeout_seconds);
    heartbeat_interval_seconds =
        tree.get<RFloat>("heartbeat_interval_seconds", heartbeat_interval_seconds);
    heartbeat_timeout_seconds =
        tree.get<RFloat>("heartbeat_timeout_seconds", heartbeat_timeout_seconds);
    if (tree.hasChild("security")) {
        security.read(tree.getChild("security"));
    }
    if (tree.hasChild("codec")) {
        codec.read(tree.getChild("codec"));
    }
}

void RSC_SimulationRemote::_write(RS_RSCFileTreeWriter &tree) const {
    tree.add("is_enabled", is_enabled);
    tree.add("is_synchronous", is_synchronous);
    tree.add("bind_address", bind_address);
    tree.add("port", port);
    tree.add("control_timeout_seconds", control_timeout_seconds);
    tree.add("heartbeat_interval_seconds", heartbeat_interval_seconds);
    tree.add("heartbeat_timeout_seconds", heartbeat_timeout_seconds);
    security.write(tree.addChild("security"));
    codec.write(tree.addChild("codec"));
}

void RSC_SimulationRemote::_deserialize(RS_RSCArchive &archive) {
    archive.deserialize("is_enabled", is_enabled);
    archive.deserialize("is_synchronous", is_synchronous);
    archive.deserialize("bind_address", bind_address);
    archive.deserialize("port", port);
    archive.deserialize("control_timeout_seconds", control_timeout_seconds);
    archive.deserialize("heartbeat_interval_seconds", heartbeat_interval_seconds);
    archive.deserialize("heartbeat_timeout_seconds", heartbeat_timeout_seconds);
    archive.deserialize("security", security);
    archive.deserialize("codec", codec);
}

void RSC_SimulationRemote::_serialize(RS_RSCArchive &archive) const {
    archive.serialize("is_enabled", is_enabled);
    archive.serialize("is_synchronous", is_synchronous);
    archive.serialize("bind_address", bind_address);
    archive.serialize("port", port);
    archive.serialize("control_timeout_seconds", control_timeout_seconds);
    archive.serialize("heartbeat_interval_seconds", heartbeat_interval_seconds);
    archive.serialize("heartbeat_timeout_seconds", heartbeat_timeout_seconds);
    archive.serialize("security", security);
    archive.serialize("codec", codec);
}

bool RSC_SimulationRuntime::operator==(const RSC_SimulationRuntime &other) const {
    return RSC_Base::operator==(other) && is_paused_on_start == other.is_paused_on_start &&
           max_time == other.max_time && record_buffer_size == other.record_buffer_size &&
           is_save_record == other.is_save_record && compute_accuracy == other.compute_accuracy &&
           memory_accuracy == other.memory_accuracy && log_level == other.log_level;
}

void RSC_SimulationRuntime::_validate(RS_RSCValidator &validator) const {
    validator.submitValidatorIfNotExists("RSC_SimulationRuntime::_validate", this, [this] {
        RSC_EXPECT_GT(RSC_SimulationRuntime, max_time, 0);
        RSC_EXPECT_GT(RSC_SimulationRuntime, record_buffer_size, 0);
        RSC_EXPECT_NE(RSC_SimulationRuntime, compute_accuracy, RSE_FLOAT_16);
    });
}

void RSC_SimulationRuntime::_read(const RS_RSCFileTreeReader &tree) {
    is_paused_on_start = tree.get("is_paused_on_start", is_paused_on_start);
    max_time = tree.get("max_time", max_time);
    record_buffer_size = tree.get("record_buffer_size", record_buffer_size);
    is_save_record = tree.get("is_save_record", is_save_record);
    compute_accuracy = readEnum<RSE_FloatType>(tree, "compute_accuracy", compute_accuracy);
    memory_accuracy = readEnum<RSE_FloatType>(tree, "memory_accuracy", memory_accuracy);
    log_level = tree.get("log_level", log_level);
}

void RSC_SimulationRuntime::_write(RS_RSCFileTreeWriter &tree) const {
    tree.add("is_paused_on_start", is_paused_on_start);
    tree.add("max_time", max_time);
    tree.add("record_buffer_size", record_buffer_size);
    tree.add("is_save_record", is_save_record);
    writeEnum(tree, "compute_accuracy", compute_accuracy);
    writeEnum(tree, "memory_accuracy", memory_accuracy);
    tree.add("log_level", log_level);
}

void RSC_SimulationRuntime::_deserialize(RS_RSCArchive &archive) {
    archive.deserialize("is_paused_on_start", is_paused_on_start);
    archive.deserialize("max_time", max_time);
    archive.deserialize("record_buffer_size", record_buffer_size);
    archive.deserialize("is_save_record", is_save_record);
    archive.deserialize("compute_accuracy", compute_accuracy);
    archive.deserialize("memory_accuracy", memory_accuracy);
    archive.deserialize("log_level", log_level);
}

void RSC_SimulationRuntime::_serialize(RS_RSCArchive &archive) const {
    archive.serialize("is_paused_on_start", is_paused_on_start);
    archive.serialize("max_time", max_time);
    archive.serialize("record_buffer_size", record_buffer_size);
    archive.serialize("is_save_record", is_save_record);
    archive.serialize("compute_accuracy", compute_accuracy);
    archive.serialize("memory_accuracy", memory_accuracy);
    archive.serialize("log_level", log_level);
}

bool RSC_Simulation::operator==(const RSC_Simulation &other) const {
    return RSC_Base::operator==(other) && seed == other.seed &&
           stop_condition.expr == other.stop_condition.expr && environment == other.environment &&
           time == other.time && soft_body == other.soft_body && rigid_body == other.rigid_body &&
           contact == other.contact && sentinel == other.sentinel && vision == other.vision &&
           control == other.control && record == other.record && user == other.user &&
           remote == other.remote && runtime == other.runtime;
}

void RSC_Simulation::_validate(RS_RSCValidator &validator) const {
    environment.validate(validator);
    time.validate(validator);
    soft_body.validate(validator);
    rigid_body.validate(validator);
    contact.validate(validator);
    sentinel.validate(validator);
    vision.validate(validator);
    control.validate(validator);
    record.validate(validator);
    user.validate(validator);
    remote.validate(validator);
    runtime.validate(validator);
}

void RSC_Simulation::_read(const RS_RSCFileTreeReader &tree) {
    seed = tree.get("seed", seed);

    if (tree.hasChild("stop_condition")) {
        auto stop_condition_str = tree.get<string>("stop_condition", "");
        try {
            stop_condition = stop_condition_str;
        } catch (const RS_InvalidArgumentException &e) {
            RS_THROW(RS_InvalidCharacterizationException("Invalid stop condition: {}", e.what()));
        }
    }

    if (tree.hasChild("environment")) {
        environment.read(tree.getChild("environment"));
    }
    if (tree.hasChild("time")) {
        time.read(tree.getChild("time"));
    }
    if (tree.hasChild("soft_body")) {
        soft_body.read(tree.getChild("soft_body"));
    }
    if (tree.hasChild("rigid_body")) {
        rigid_body.read(tree.getChild("rigid_body"));
    }
    if (tree.hasChild("contact")) {
        contact.read(tree.getChild("contact"));
    }
    if (tree.hasChild("sentinel")) {
        sentinel.read(tree.getChild("sentinel"));
    }
    if (tree.hasChild("vision")) {
        vision.read(tree.getChild("vision"));
    }
    if (tree.hasChild("control")) {
        control.read(tree.getChild("control"));
    }
    if (tree.hasChild("record")) {
        record.read(tree.getChild("record"));
    }
    if (tree.hasChild("user")) {
        user.read(tree.getChild("user"));
    }
    if (tree.hasChild("remote")) {
        remote.read(tree.getChild("remote"));
    }
    if (tree.hasChild("runtime")) {
        runtime.read(tree.getChild("runtime"));
    }
}

void RSC_Simulation::_write(RS_RSCFileTreeWriter &tree) const {
    tree.add("seed", seed);
    environment.write(tree.addChild("environment"));
    time.write(tree.addChild("time"));
    soft_body.write(tree.addChild("soft_body"));
    rigid_body.write(tree.addChild("rigid_body"));
    contact.write(tree.addChild("contact"));
    sentinel.write(tree.addChild("sentinel"));
    vision.write(tree.addChild("vision"));
    control.write(tree.addChild("control"));
    record.write(tree.addChild("record"));
    user.write(tree.addChild("user"));
    remote.write(tree.addChild("remote"));
    runtime.write(tree.addChild("runtime"));
}

void RSC_Simulation::_deserialize(RS_RSCArchive &archive) {
    archive.deserialize("seed", seed);
    archive.deserialize("stop_condition", stop_condition);
    archive.deserialize("environment", environment);
    archive.deserialize("time", time);
    archive.deserialize("soft_body", soft_body);
    archive.deserialize("rigid_body", rigid_body);
    archive.deserialize("contact", contact);
    archive.deserialize("vision", vision);
    archive.deserialize("sentinel", sentinel);
    archive.deserialize("control", control);
    archive.deserialize("record", record);
    archive.deserialize("user", user);
    archive.deserialize("remote", remote);
    archive.deserialize("runtime", runtime);
}

void RSC_Simulation::_serialize(RS_RSCArchive &archive) const {
    archive.serialize("seed", seed);
    archive.serialize("stop_condition", stop_condition);
    archive.serialize("environment", environment);
    archive.serialize("time", time);
    archive.serialize("soft_body", soft_body);
    archive.serialize("rigid_body", rigid_body);
    archive.serialize("contact", contact);
    archive.serialize("vision", vision);
    archive.serialize("sentinel", sentinel);
    archive.serialize("control", control);
    archive.serialize("record", record);
    archive.serialize("user", user);
    archive.serialize("remote", remote);
    archive.serialize("runtime", runtime);
}

}  // namespace rsc

}  // namespace rise
