// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rsc/rspy_init_simulation.h"

void initRSPYSimulation(nb::module_ &m) {
    /***************************************************************
     * Simulation
     ***************************************************************/
    rspyRSC<RSC_SimulationEnvironment, RSC_Base>(m, "RSC_SimulationEnvironment")
        .def(nb::init<>())
        .def_rw("gravity_acceleration", &RSC_SimulationEnvironment::gravity_acceleration);

    rspyRSC<RSC_SimulationTime, RSC_Base>(m, "RSC_SimulationTime")
        .def(nb::init<>())
        .def_prop_rw(
            "dt",
            [](RSC_SimulationTime &self) { return rspyOptionalGet(self.dt); },
            [](RSC_SimulationTime &self, nb::object arg) { rspyOptionalSet(self.dt, arg); }
        )
        .def_rw("dt_ratio", &RSC_SimulationTime::dt_ratio)
        .def_rw("dt_update_interval", &RSC_SimulationTime::dt_update_interval)
        .def_prop_rw(
            "dt_softbody_and_rigidbody_update",
            [](RSC_SimulationTime &self) {
                return rspyOptionalGet(self.dt_softbody_and_rigidbody_update);
            },
            [](RSC_SimulationTime &self, nb::object arg) {
                rspyOptionalSet(self.dt_softbody_and_rigidbody_update, arg);
            }
        )
        .def_prop_rw(
            "dt_rigidbody_contact_and_constraint_update",
            [](RSC_SimulationTime &self) {
                return rspyOptionalGet(self.dt_rigidbody_contact_and_constraint_update);
            },
            [](RSC_SimulationTime &self, nb::object arg) {
                rspyOptionalSet(self.dt_rigidbody_contact_and_constraint_update, arg);
            }
        )
        .def_prop_rw(
            "dt_contact_update",
            [](RSC_SimulationTime &self) { return rspyOptionalGet(self.dt_contact_update); },
            [](RSC_SimulationTime &self, nb::object arg) {
                rspyOptionalSet(self.dt_contact_update, arg);
            }
        )
        .def_prop_rw(
            "dt_mechanical_signal_update",
            [](RSC_SimulationTime &self) {
                return rspyOptionalGet(self.dt_mechanical_signal_update);
            },
            [](RSC_SimulationTime &self, nb::object arg) {
                rspyOptionalSet(self.dt_mechanical_signal_update, arg);
            }
        )
        .def_prop_rw(
            "dt_sentinel_update",
            [](RSC_SimulationTime &self) { return rspyOptionalGet(self.dt_sentinel_update); },
            [](RSC_SimulationTime &self, nb::object arg) {
                rspyOptionalSet(self.dt_sentinel_update, arg);
            }
        )
        .def_rw("is_aligned_to_wallclock", &RSC_SimulationTime::is_aligned_to_wallclock);

    rspyRSC<RSC_SimulationSoftBody, RSC_Base>(m, "RSC_SimulationSoftBody")
        .def(nb::init<>())
        .def_rw("internal_damping_z", &RSC_SimulationSoftBody::internal_damping_z)
        .def_rw("contact_damping_z", &RSC_SimulationSoftBody::contact_damping_z)
        .def_rw("global_damping_z", &RSC_SimulationSoftBody::global_damping_z)
        .def_rw(
            "integration_frequency_multiplier",
            &RSC_SimulationSoftBody::integration_frequency_multiplier
        )
        .def_rw("link_max_compression", &RSC_SimulationSoftBody::link_max_compression)
        .def_rw(
            "friction_max_penetration_ratio",
            &RSC_SimulationSoftBody::friction_max_penetration_ratio
        );

    rspyRSC<RSC_SimulationRigidBody, RSC_Base>(m, "RSC_SimulationRigidBody")
        .def(nb::init<>())
        .def_rw("constraint_iterations", &RSC_SimulationRigidBody::constraint_iterations)
        .def_rw(
            "constraint_position_correction_ratio",
            &RSC_SimulationRigidBody::constraint_position_correction_ratio
        )
        .def_rw(
            "constraint_warm_start_damping_z",
            &RSC_SimulationRigidBody::constraint_warm_start_damping_z
        )
        .def_rw(
            "constraint_stiffness_initial", &RSC_SimulationRigidBody::constraint_stiffness_initial
        )
        .def_rw(
            "constraint_stiffness_min_threshold",
            &RSC_SimulationRigidBody::constraint_stiffness_min_threshold
        )
        .def_rw(
            "constraint_stiffness_max_threshold",
            &RSC_SimulationRigidBody::constraint_stiffness_max_threshold
        )
        .def_rw(
            "constraint_stiffness_auto_adjust_watt_threshold",
            &RSC_SimulationRigidBody::constraint_stiffness_auto_adjust_watt_threshold
        )
        .def_rw(
            "constraint_stiffness_auto_adjust_step",
            &RSC_SimulationRigidBody::constraint_stiffness_auto_adjust_step
        )
        .def_rw("contact_iterations", &RSC_SimulationRigidBody::contact_iterations)
        .def_rw(
            "contact_position_correction_iterations",
            &RSC_SimulationRigidBody::contact_position_correction_iterations
        )
        .def_rw("contact_manifold_size", &RSC_SimulationRigidBody::contact_manifold_size)
        .def_rw(
            "contact_position_correction_ratio",
            &RSC_SimulationRigidBody::contact_position_correction_ratio
        )
        .def_rw(
            "contact_warm_start_damping_z", &RSC_SimulationRigidBody::contact_warm_start_damping_z
        )
        .def_rw("contact_slop", &RSC_SimulationRigidBody::contact_slop)
        .def_rw("linear_damping_z", &RSC_SimulationRigidBody::linear_damping_z)
        .def_rw("angular_damping_z", &RSC_SimulationRigidBody::angular_damping_z);

    rspyRSC<RSC_SimulationContact, RSC_Base>(m, "RSC_SimulationContact")
        .def(nb::init<>())
        .def_rw("bvh_rebuild_sub_interval", &RSC_SimulationContact::bvh_rebuild_sub_interval)
        .def_rw("bvh_refit_sub_interval", &RSC_SimulationContact::bvh_refit_sub_interval);

    rspyRSC<RSC_SimulationVisionLight, RSC_Base>(m, "RSC_SimulationVisionLight")
        .def(nb::init<>())
        .def_rw("light_bin_cell_size", &RSC_SimulationVisionLight::light_bin_cell_size)
        .def_rw("light_bin_probe_num", &RSC_SimulationVisionLight::light_bin_probe_num);

    rspyRSC<RSC_SimulationVisionTrace, RSC_Base>(m, "RSC_SimulationVisionTrace")
        .def(nb::init<>())
        .def_rw("firefly_cap", &RSC_SimulationVisionTrace::firefly_cap)
        .def_rw(
            "russian_roulette_start_depth", &RSC_SimulationVisionTrace::russian_roulette_start_depth
        );

    rspyRSC<RSC_SimulationVisionReSTIR, RSC_Base>(m, "RSC_SimulationVisionReSTIR")
        .def(nb::init<>())
        .def_rw("is_enabled", &RSC_SimulationVisionReSTIR::is_enabled)
        .def_rw(
            "disocclusion_position_threshold",
            &RSC_SimulationVisionReSTIR::disocclusion_position_threshold
        )
        .def_rw(
            "disocclusion_normal_threshold",
            &RSC_SimulationVisionReSTIR::disocclusion_normal_threshold
        )
        .def_rw("max_specular_chain", &RSC_SimulationVisionReSTIR::max_specular_chain)
        .def_rw("di_m_cap", &RSC_SimulationVisionReSTIR::di_m_cap)
        .def_rw("di_spatial_neighbors", &RSC_SimulationVisionReSTIR::di_spatial_neighbors)
        .def_rw("di_spatial_radius", &RSC_SimulationVisionReSTIR::di_spatial_radius)
        .def_rw("is_gi_bounce_nee_enabled", &RSC_SimulationVisionReSTIR::is_gi_bounce_nee_enabled)
        .def_rw("gi_m_cap", &RSC_SimulationVisionReSTIR::gi_m_cap)
        .def_rw("gi_spatial_neighbors", &RSC_SimulationVisionReSTIR::gi_spatial_neighbors)
        .def_rw("gi_spatial_radius", &RSC_SimulationVisionReSTIR::gi_spatial_radius)
        .def_rw("gi_validation_period", &RSC_SimulationVisionReSTIR::gi_validation_period);

    rspyRSC<RSC_SimulationVisionDenoiseNone, RSC_Base>(m, "RSC_SimulationVisionDenoiseNone")
        .def(nb::init<>());

    rspyRSC<RSC_SimulationVisionDenoiseAtrous, RSC_Base>(m, "RSC_SimulationVisionDenoiseAtrous")
        .def(nb::init<>())
        .def_rw("atrous_iterations", &RSC_SimulationVisionDenoiseAtrous::atrous_iterations)
        .def_rw("atrous_min_passes", &RSC_SimulationVisionDenoiseAtrous::atrous_min_passes)
        .def_rw("sigma_color", &RSC_SimulationVisionDenoiseAtrous::sigma_color)
        .def_rw("sigma_normal", &RSC_SimulationVisionDenoiseAtrous::sigma_normal)
        .def_rw("sigma_depth", &RSC_SimulationVisionDenoiseAtrous::sigma_depth);

    rspyRSC<RSC_SimulationVisionDenoiseSVGF, RSC_Base>(m, "RSC_SimulationVisionDenoiseSVGF")
        .def(nb::init<>())
        .def_rw("atrous_iterations", &RSC_SimulationVisionDenoiseSVGF::atrous_iterations)
        .def_rw("atrous_min_passes", &RSC_SimulationVisionDenoiseSVGF::atrous_min_passes)
        .def_rw("sigma_color", &RSC_SimulationVisionDenoiseSVGF::sigma_color)
        .def_rw("sigma_normal", &RSC_SimulationVisionDenoiseSVGF::sigma_normal)
        .def_rw("sigma_depth", &RSC_SimulationVisionDenoiseSVGF::sigma_depth)
        .def_rw("temporal_alpha", &RSC_SimulationVisionDenoiseSVGF::temporal_alpha)
        .def_rw("temporal_alpha_moments", &RSC_SimulationVisionDenoiseSVGF::temporal_alpha_moments)
        .def_rw("temporal_min_history", &RSC_SimulationVisionDenoiseSVGF::temporal_min_history);

    rspyRSC<RSC_SimulationVision, RSC_Base>(m, "RSC_SimulationVision")
        .def(nb::init<>())
        .def_rw("light", &RSC_SimulationVision::light)
        .def_rw("trace", &RSC_SimulationVision::trace)
        .def_rw("restir", &RSC_SimulationVision::restir)
        .def_prop_rw(
            "denoise",
            [](RSC_SimulationVision &self) { return rspyVariantGet(self.denoise); },
            [](RSC_SimulationVision &self, nb::object arg) { rspyVariantSet(self.denoise, arg); },
            nb::for_getter(nb::keep_alive<0, 1>())
        );

    rspyRSC<RSC_SimulationSentinel, RSC_Base>(m, "RSC_SimulationSentinel")
        .def(nb::init<>())
        .def_rw("is_enabled", &RSC_SimulationSentinel::is_enabled)
        .def_rw("degenerate_min_dt", &RSC_SimulationSentinel::degenerate_min_dt);

    rspyRSC<RSC_SimulationControl, RSC_Base>(m, "RSC_SimulationControl")
        .def(nb::init<>())
        .def_rw("frequency", &RSC_SimulationControl::frequency);

    rspyRSC<RSC_SimulationRecord, RSC_Base>(m, "RSC_SimulationRecord")
        .def(nb::init<>())
        .def_rw("frequency", &RSC_SimulationRecord::frequency);

    nb::enum_<RSE_SimulationUserType>(m, "RSE_SimulationUserType", nb::is_arithmetic())
        .value("RSE_SIMULATION_USER_TYPE_REGULAR", RSE_SIMULATION_USER_TYPE_REGULAR)
        .value("RSE_SIMULATION_USER_TYPE_ADMINISTRATOR", RSE_SIMULATION_USER_TYPE_ADMINISTRATOR)
        .export_values();

    nb::class_<RSC_SimulationUserAuthenticationConstant::Account>(
        m, "RSC_SimulationUserAuthenticationConstantAccount"
    )
        .def(nb::init<>())
        .def_rw("name", &RSC_SimulationUserAuthenticationConstant::Account::name)
        .def_rw("password", &RSC_SimulationUserAuthenticationConstant::Account::password)
        .def_rw("type", &RSC_SimulationUserAuthenticationConstant::Account::type);

    rspyRSC<RSC_SimulationUserAuthenticationConstant, RSC_Base>(
        m, "RSC_SimulationUserAuthenticationConstant"
    )
        .def(nb::init<>())
        .def_rw("accounts", &RSC_SimulationUserAuthenticationConstant::accounts);

    rspyRSC<RSC_SimulationUser, RSC_Base>(m, "RSC_SimulationUser")
        .def(nb::init<>())
        .def_prop_rw(
            "authentication",
            [](RSC_SimulationUser &self) { return rspyVariantGet(self.authentication); },
            [](RSC_SimulationUser &self, nb::object arg) {
                rspyVariantSet(self.authentication, arg);
            },
            nb::for_getter(nb::keep_alive<0, 1>())
        );

    rspyRSC<RSC_SimulationRemoteSecurity, RSC_Base>(m, "RSC_SimulationRemoteSecurity")
        .def(nb::init<>())
        .def_rw("is_tls_enabled", &RSC_SimulationRemoteSecurity::is_tls_enabled)
        .def_rw("is_self_signed", &RSC_SimulationRemoteSecurity::is_self_signed)
        .def_rw("cert_path", &RSC_SimulationRemoteSecurity::cert_path)
        .def_rw("key_path", &RSC_SimulationRemoteSecurity::key_path);

    rspyRSC<RSC_SimulationRemoteBasicEncoderZstd, RSC_Base>(
        m, "RSC_SimulationRemoteBasicEncoderZstd"
    )
        .def(nb::init<>())
        .def_rw("thread_num", &RSC_SimulationRemoteBasicEncoderZstd::thread_num);

    rspyRSC<RSC_SimulationRemoteVideoEncoderSoftwareAv1, RSC_Base>(
        m, "RSC_SimulationRemoteVideoEncoderSoftwareAv1"
    )
        .def(nb::init<>())
        .def_rw("is_lossless", &RSC_SimulationRemoteVideoEncoderSoftwareAv1::is_lossless)
        .def_rw("bitrate", &RSC_SimulationRemoteVideoEncoderSoftwareAv1::bitrate)
        .def_rw("preset", &RSC_SimulationRemoteVideoEncoderSoftwareAv1::preset)
        .def_rw("thread_num", &RSC_SimulationRemoteVideoEncoderSoftwareAv1::thread_num);

    rspyRSC<RSC_SimulationRemoteCodec, RSC_Base>(m, "RSC_SimulationRemoteCodec")
        .def(nb::init<>())
        .def_rw("is_encoding_enabled", &RSC_SimulationRemoteCodec::is_encoding_enabled)
        .def_rw(
            "video_encode_min_pixel_num", &RSC_SimulationRemoteCodec::video_encode_min_pixel_num
        )
        .def_prop_rw(
            "basic_encoder",
            [](RSC_SimulationRemoteCodec &self) { return rspyVariantGet(self.basic_encoder); },
            [](RSC_SimulationRemoteCodec &self, nb::object arg) {
                rspyVariantSet(self.basic_encoder, arg);
            },
            nb::for_getter(nb::keep_alive<0, 1>())
        )
        .def_prop_rw(
            "video_encoder",
            [](RSC_SimulationRemoteCodec &self) { return rspyVariantGet(self.video_encoder); },
            [](RSC_SimulationRemoteCodec &self, nb::object arg) {
                rspyVariantSet(self.video_encoder, arg);
            },
            nb::for_getter(nb::keep_alive<0, 1>())
        );

    rspyRSC<RSC_SimulationRemote, RSC_Base>(m, "RSC_SimulationRemote")
        .def(nb::init<>())
        .def_rw("is_enabled", &RSC_SimulationRemote::is_enabled)
        .def_rw("is_synchronous", &RSC_SimulationRemote::is_synchronous)
        .def_rw("bind_address", &RSC_SimulationRemote::bind_address)
        .def_rw("port", &RSC_SimulationRemote::port)
        .def_rw("control_timeout_seconds", &RSC_SimulationRemote::control_timeout_seconds)
        .def_rw("heartbeat_interval_seconds", &RSC_SimulationRemote::heartbeat_interval_seconds)
        .def_rw("heartbeat_timeout_seconds", &RSC_SimulationRemote::heartbeat_timeout_seconds)
        .def_rw("security", &RSC_SimulationRemote::security)
        .def_rw("codec", &RSC_SimulationRemote::codec);

    rspyRSC<RSC_SimulationRuntime, RSC_Base>(m, "RSC_SimulationRuntime")
        .def(nb::init<>())
        .def_rw("is_paused_on_start", &RSC_SimulationRuntime::is_paused_on_start)
        .def_rw("max_time", &RSC_SimulationRuntime::max_time)
        .def_rw("record_buffer_size", &RSC_SimulationRuntime::record_buffer_size)
        .def_rw("is_save_record", &RSC_SimulationRuntime::is_save_record)
        .def_rw("compute_accuracy", &RSC_SimulationRuntime::compute_accuracy)
        .def_rw("memory_accuracy", &RSC_SimulationRuntime::memory_accuracy)
        .def_rw("log_level", &RSC_SimulationRuntime::log_level);

    rspyRSC<RSC_Simulation, RSC_Base>(m, "RSC_Simulation")
        .def(nb::init<>())
        .def_rw("seed", &RSC_Simulation::seed)
        .def_rw("stop_condition", &RSC_Simulation::stop_condition)
        .def_rw("environment", &RSC_Simulation::environment)
        .def_rw("time", &RSC_Simulation::time)
        .def_rw("soft_body", &RSC_Simulation::soft_body)
        .def_rw("rigid_body", &RSC_Simulation::rigid_body)
        .def_rw("contact", &RSC_Simulation::contact)
        .def_rw("vision", &RSC_Simulation::vision)
        .def_rw("sentinel", &RSC_Simulation::sentinel)
        .def_rw("control", &RSC_Simulation::control)
        .def_rw("record", &RSC_Simulation::record)
        .def_rw("user", &RSC_Simulation::user)
        .def_rw("remote", &RSC_Simulation::remote)
        .def_rw("runtime", &RSC_Simulation::runtime);
}
