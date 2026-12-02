// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include <algorithm>
#include <chrono>
#include <iterator>
#include <new>
#include <set>

#include "rise_origin/core/common/rs_world_object_group_copy.h"
#include "rise_origin/device/platform/rs_platform.h"
#include "rise_origin/device/rs_constant_memory.h"
#include "rise_origin/utils/rs_conf.h"
#include "rise_origin/utils/rs_exception.h"
#include "rise_origin/utils/rs_iterators.h"
#include "rise_origin/utils/rs_system.h"
#include "rise_origin/utils/string/rs_string.h"
#include "rise_origin/utils/time/rs_timer.h"
#include "rs_kernel_manager.h"

using namespace std;
using namespace rise::rsc;
using namespace rise::logic;
using namespace rise::device;

namespace rise {

/*****************************************************************
 * Life methods
 *****************************************************************/
void RS_KernelManager::init(
    RS_MemoryProvider* host_provider,
    RS_MemoryProvider* device_provider,
    const rsc::RSC_Simulation& simulation,
    std::function<void(RSE_WorldMessageLevel, const std::string&)> message_sink,
    RSize max_build_task_num,
    RSize max_active_task_num,
    RSize max_task_threads
) {
    if (logging::get("root")) _logger = logging::get("root")->clone("kernel manager");
    _max_build_task_num = max_build_task_num;
    _max_active_task_num = max_active_task_num;
    _max_task_threads = max_task_threads;
    // A thread for each running build and the threads of one record copy. A build thread only
    // waits for the sub manager's own pool.
    _thread_pool = make_shared<RS_ThreadPool>(_max_build_task_num + _max_task_threads);
    _host_provider = host_provider;
    _device_provider = device_provider;
    _kernel_record_buffer_frame_num =
        simulation.runtime.is_save_record
            ? RS_MAX(RSize(1), RSize(simulation.runtime.record_buffer_size))
            : 0;
    _message_sink = std::move(message_sink);

    // Budget the shared structure build cache at a tenth of the host memory free at startup.
    RS_KernelStructureVoxelManager::setBuildCacheByteSize(RS_System::getAvailableMemory() / 10);

    RS_Timer timer;

    markKernelModified();
    kernel.host_data = new RS_KernelHostData();
    kernel.ctx_accuracy = simulation.runtime.memory_accuracy;

    // Initialize context.
    castKernelPtrAndCall(&kernel, [](auto k_ptr) {
        using KernelType = std::decay_t<decltype(*k_ptr)>;
        new (&k_ptr->ctx) typename KernelType::ContextType();
    });

    _kernel_id_manager.init(this);
    _kernel_spatial_manager.init(this);
    _kernel_texture_manager.init(this);
    _kernel_material_manager.init(this);
    // Cosmic background manager is initialised lazily when an
    // RSC_CosmicBackground entity is added through the handle.

    castKernelPtrAndCall(&kernel, [&](auto k_ptr) {
        auto& k = *k_ptr;
        k.runtime_states = RS_Value(RS_KernelRuntimeStates(), _device_provider);

        k.ctx.mesh_triangles.init(0, _device_provider);
        k.ctx.mesh_triangle_layout.init(_device_provider);

        k.ctx.structure_link_materials.init(0, _device_provider);
        k.ctx.structure_voxel_materials.init(0, _device_provider);
        k.ctx.structure_voxel_face_normals.init(0, _device_provider);
        k.ctx.structure_links.init(0, _device_provider);
        k.ctx.structure_voxels.init(0, _device_provider);
        k.ctx.structure_rigid_bodies.init(0, _device_provider);
        k.ctx.structure_rigid_body_bound_voxels.init(0, _device_provider);
        k.ctx.structure_constraint_joints.init(0, _device_provider);

        k.ctx.structure_constraint_joint_block_ranges.init(0, _device_provider);

        k.ctx.structure_rigid_contacts.init(0, _device_provider);
        k.ctx.structure_rigid_sorted_contacts.init(0, _device_provider);
        k.ctx.structure_rigid_contact_keys.init(0, _device_provider);
        k.ctx.structure_rigid_sorted_contact_keys.init(0, _device_provider);
        k.ctx.structure_rigid_contact_indices.init(0, _device_provider);
        k.ctx.structure_rigid_sorted_contact_indices.init(0, _device_provider);
        k.ctx.structure_rigid_contact_flags.init(0, _device_provider);
        k.ctx.structure_rigid_contact_prefix_sums.init(0, _device_provider);
        k.ctx.structure_rigid_manifold_deepest_in.init(0, _device_provider);
        k.ctx.structure_rigid_manifold_deepest_out.init(0, _device_provider);
        k.ctx.structure_rigid_manifold_farthest_in.init(0, _device_provider);
        k.ctx.structure_rigid_manifold_farthest_out.init(0, _device_provider);

        k.ctx.structure_emissive_voxel_handles.init(0, _device_provider);

        k.ctx.structure_signals.init(0, _device_provider);

        k.ctx.structure_link_material_layout.init(_device_provider);
        k.ctx.structure_voxel_material_layout.init(_device_provider);
        k.ctx.structure_voxel_face_normal_layout.init(_device_provider);
        k.ctx.structure_link_layout.init(_device_provider);
        k.ctx.structure_voxel_layout.init(_device_provider);
        k.ctx.structure_rigid_body_layout.init(_device_provider);
        k.ctx.structure_rigid_body_bound_voxel_layout.init(_device_provider);
        k.ctx.structure_constraint_joint_layout.init(_device_provider);

        k.ctx.structure_constraint_joint_block_range_layout.init(_device_provider);

        k.ctx.structure_signal_layout.init(_device_provider);

        k.ctx.structure_records.init(0, _device_provider);
        k.ctx.structure_recorder_buffers.init(0, _device_provider);
        k.ctx.structure_controller_buffers.init(0, _device_provider);
        k.ctx.structure_voxel_record_handles.init(0, _device_provider);
        k.ctx.structure_link_record_handles.init(0, _device_provider);
        k.ctx.structure_rigid_body_record_handles.init(0, _device_provider);
        k.ctx.structure_constraint_joint_record_handles.init(0, _device_provider);

        k.ctx.structure_voxel_record_layout.init(_device_provider);
        k.ctx.structure_link_record_layout.init(_device_provider);
        k.ctx.structure_rigid_body_record_layout.init(_device_provider);
        k.ctx.structure_joint_record_layout.init(_device_provider);
        k.ctx.structure_constraint_joint_record_layout.init(_device_provider);

        k.ctx.structure_rigid_body_surface_voxel_to_rigid_body_reduction_input_layout.init(
            _device_provider
        );
        k.ctx.structure_rigid_body_surface_voxel_to_rigid_body_reduction_output_layout.init(
            _device_provider
        );

        k.ctx.cameras.init(0, _device_provider);
        k.ctx.camera_records.init(0, _device_provider);
        k.ctx.camera_recorder_buffers.init(0, _device_provider);
        k.ctx.camera_controller_buffers.init(0, _device_provider);
        k.ctx.camera_current_rgb_canvas.init(0, _device_provider);
        k.ctx.camera_next_rgb_canvas.init(0, _device_provider);
        k.ctx.camera_aux_normal.init(0, _device_provider);
        k.ctx.camera_aux_depth_z.init(0, _device_provider);
        k.ctx.camera_aux_hit_position.init(0, _device_provider);
        k.ctx.camera_aux_object_key.init(0, _device_provider);
        k.ctx.camera_aux_roughness.init(0, _device_provider);
        k.ctx.camera_aux_screen_motion.init(0, _device_provider);
        k.ctx.camera_aux_endpoint_hit_position.init(0, _device_provider);
        k.ctx.camera_aux_endpoint_normal.init(0, _device_provider);
        k.ctx.camera_aux_endpoint_object_key.init(0, _device_provider);
        k.ctx.camera_aux_endpoint_albedo.init(0, _device_provider);
        k.ctx.camera_aux_endpoint_roughness.init(0, _device_provider);
        k.ctx.camera_aux_endpoint_metalness.init(0, _device_provider);
        k.ctx.camera_aux_endpoint_emission_radiance.init(0, _device_provider);
        k.ctx.camera_aux_endpoint_material_type.init(0, _device_provider);
        k.ctx.camera_aux_endpoint_screen_motion.init(0, _device_provider);
        k.ctx.camera_aux_chain_throughput.init(0, _device_provider);
        k.ctx.camera_aux_chain_terminal_type.init(0, _device_provider);
        k.ctx.camera_prev_reservoir_di.init(0, _device_provider);
        k.ctx.camera_current_reservoir_di.init(0, _device_provider);
        k.ctx.camera_prev_reservoir_gi.init(0, _device_provider);
        k.ctx.camera_current_reservoir_gi.init(0, _device_provider);
        k.ctx.camera_spatial_reservoir_di.init(0, _device_provider);
        k.ctx.camera_spatial_reservoir_gi.init(0, _device_provider);
        k.ctx.camera_prev_aux_normal.init(0, _device_provider);
        k.ctx.camera_prev_aux_depth_z.init(0, _device_provider);
        k.ctx.camera_prev_aux_object_key.init(0, _device_provider);
        k.ctx.camera_denoiser_rgb_history.init(0, _device_provider);
        k.ctx.camera_denoiser_moment_history.init(0, _device_provider);
        k.ctx.camera_denoiser_history_length.init(0, _device_provider);
        k.ctx.camera_prev_denoiser_rgb_history.init(0, _device_provider);
        k.ctx.camera_prev_denoiser_moment_history.init(0, _device_provider);
        k.ctx.camera_prev_denoiser_history_length.init(0, _device_provider);
        k.ctx.camera_denoiser_variance.init(0, _device_provider);
        k.ctx.camera_next_denoiser_variance.init(0, _device_provider);

        k.ctx.camera_signals.init(0, _device_provider);

        k.ctx.camera_layout.init(_device_provider);
        k.ctx.camera_info_ray_layout.init(_device_provider);
        k.ctx.camera_rgb_ray_layout.init(_device_provider);
        k.ctx.camera_record_layout.init(_device_provider);
        k.ctx.camera_rgb_record_layout.init(_device_provider);
        k.ctx.camera_depth_record_layout.init(_device_provider);
        k.ctx.camera_normal_record_layout.init(_device_provider);
        k.ctx.camera_motion_record_layout.init(_device_provider);
        k.ctx.camera_entity_info_record_layout.init(_device_provider);
        k.ctx.camera_state_record_layout.init(_device_provider);

        k.ctx.camera_signal_layout.init(_device_provider);

        k.ctx.vision_materials.init(0, _device_provider);
        k.ctx.vision_material_layout.init(_device_provider);

        k.ctx.light_bin.init(_device_provider);

        k.ctx.ray_sensors.init(0, _device_provider);
        k.ctx.ray_sensor_records.init(0, _device_provider);
        k.ctx.ray_sensor_recorder_buffers.init(0, _device_provider);
        k.ctx.ray_sensor_controller_buffers.init(0, _device_provider);
        k.ctx.ray_sensor_directions.init(0, _device_provider);
        k.ctx.ray_sensor_signals.init(0, _device_provider);

        k.ctx.ray_sensor_layout.init(_device_provider);
        k.ctx.ray_sensor_ray_layout.init(_device_provider);
        k.ctx.ray_sensor_record_layout.init(_device_provider);
        k.ctx.ray_sensor_hit_record_layout.init(_device_provider);
        k.ctx.ray_sensor_entity_info_record_layout.init(_device_provider);
        k.ctx.ray_sensor_entity_detail_record_layout.init(_device_provider);
        k.ctx.ray_sensor_material_record_layout.init(_device_provider);
        k.ctx.ray_sensor_normal_record_layout.init(_device_provider);
        k.ctx.ray_sensor_velocity_record_layout.init(_device_provider);
        k.ctx.ray_sensor_state_record_layout.init(_device_provider);

        k.ctx.ray_sensor_signal_layout.init(_device_provider);

        k.ctx.intersect_regions.init(0, _device_provider);
        k.ctx.intersect_region_counts.init(0, _device_provider);
        k.ctx.intersect_region_offsets.init(0, _device_provider);
        k.ctx.intersect_region_pairs.init(0, _device_provider);
        k.ctx.intersect_region_unique_pairs.init(0, _device_provider);
        k.ctx.intersect_region_keys.init(0, _device_provider);
        k.ctx.intersect_region_sorted_keys.init(0, _device_provider);
        k.ctx.intersect_region_indices.init(0, _device_provider);
        k.ctx.intersect_region_sorted_indices.init(0, _device_provider);
        k.ctx.intersect_region_flags.init(0, _device_provider);
        k.ctx.intersect_region_prefix_sums.init(0, _device_provider);

        k.ctx.force_signals.init(0, _device_provider);
        k.ctx.force_signal_layout.init(_device_provider);
        k.ctx.force_rigid.init(0, _device_provider);
        k.ctx.force_soft.init(0, _device_provider);

        k.ctx.torque_signals.init(0, _device_provider);
        k.ctx.torque_signal_layout.init(_device_provider);
        k.ctx.torque_rigid.init(0, _device_provider);

        k.ctx.transform_signals.init(0, _device_provider);
        k.ctx.transform_signal_layout.init(_device_provider);
        k.ctx.transform_mem.init(0, _device_provider);

        k.ctx.entity_gid_of_wid.init(0, _device_provider);
        k.ctx.essence_gid_of_wid.init(0, _device_provider);

        k.ctx.host_data = new RS_KernelContextHostData();

        k.ctx.host_data->structure_rigid_body_surface_voxel_to_rigid_body_reduction_layout
            .associateInputLayout(k.ctx.host_data->structure_rigid_body_bound_voxel_layout);
        k.ctx.host_data->structure_rigid_body_surface_voxel_to_rigid_body_reduction_layout
            .associateOutputLayout(k.ctx.host_data->structure_rigid_body_layout);

        _configureLayoutGrowthPolicies(k.ctx.host_data);
    });

    RS_LOG(_logger, debug, "init takes {}", timer.elapsedTimeString());
    is_kernel_inited.store(true, std::memory_order_release);
    _applySimulationRSC(simulation);
}

void RS_KernelManager::start() {}

void RS_KernelManager::stop() {
    if (_is_terminate_requested.exchange(true)) return;

    // Every later submit and decision is refused from here on.
    _submitted_transaction_mailbox.close();
    _transaction_decision_mailbox.close();
    {
        std::lock_guard lock(_running_transaction_mutex);
        _takeMailboxes();
        // A stopping manager casts no vote. The supervisor drops what was in flight once the
        // report mailbox is closed.
        while (!_running_transactions.empty()) {
            auto transaction = _running_transactions.begin();
            if (transaction->build_future.valid()) transaction->build_future.wait();
            _rollbackRunningTransaction(transaction);
            _running_transactions.erase(transaction);
        }
    }
    _transaction_report_mailbox.close();
}

void RS_KernelManager::free() {
    if (!_thread_pool) return;
    stop();

    // A corrupted context is not rolled back, so its running transactions and their builds remain.
    for (RunningTransaction& transaction : _running_transactions) {
        if (transaction.build_future.valid()) transaction.build_future.wait();
    }
    _running_transactions.clear();

    RS_Timer timer;

    is_kernel_inited.store(false, std::memory_order_release);

    // Finish remaining operations before tear down.
    if (_host_provider) _host_provider->sync();
    if (_device_provider) _device_provider->sync();

    // Coarse teardown: destroy the kernel data managers. Their destructors release local memory
    // and references without touching the context, which is freed raw below.
    _committed_force_managers.clear();
    _committed_torque_managers.clear();
    _committed_transform_managers.clear();
    _committed_intersect_region_managers.clear();
    _committed_structure_voxel_managers.clear();
    _committed_camera_perspective_managers.clear();
    _committed_camera_stereo_managers.clear();
    _committed_ray_sensor_managers.clear();
    _kernel_force_managers.clear();
    _kernel_torque_managers.clear();
    _kernel_transform_managers.clear();
    _kernel_intersect_region_managers.clear();
    _kernel_structure_voxel_managers.clear();
    _kernel_camera_perspective_managers.clear();
    _kernel_camera_stereo_managers.clear();
    _kernel_ray_sensor_managers.clear();
    _kernel_floor_manager.reset();

    // Mark dynamic gids as dirty
    _is_dynamic_structure_wids_dirty = true;

    // Cosmic background must release before the texture manager for texture dependencies.
    _kernel_cosmic_background_manager.reset();

    // Material manager frees before texture manager for texture references.
    _kernel_material_manager.free();

    _kernel_spatial_manager.free();
    _kernel_texture_manager.free();
    _kernel_id_manager.free();

    castKernelPtrAndCall(&kernel, [&](auto k_ptr) {
        auto& k = *k_ptr;
        k.runtime_states.free();

        k.ctx.mesh_triangles.free();
        k.ctx.mesh_triangle_layout.free();

        k.ctx.structure_link_materials.free();
        k.ctx.structure_voxel_materials.free();
        k.ctx.structure_voxel_face_normals.free();
        k.ctx.structure_links.free();
        k.ctx.structure_voxels.free();
        k.ctx.structure_rigid_bodies.free();
        k.ctx.structure_rigid_body_bound_voxels.free();
        k.ctx.structure_constraint_joints.free();

        k.ctx.structure_constraint_joint_block_ranges.free();

        k.ctx.structure_rigid_contacts.free();
        k.ctx.structure_rigid_sorted_contacts.free();
        k.ctx.structure_rigid_contact_keys.free();
        k.ctx.structure_rigid_sorted_contact_keys.free();
        k.ctx.structure_rigid_contact_indices.free();
        k.ctx.structure_rigid_sorted_contact_indices.free();
        k.ctx.structure_rigid_contact_flags.free();
        k.ctx.structure_rigid_contact_prefix_sums.free();
        k.ctx.structure_rigid_manifold_deepest_in.free();
        k.ctx.structure_rigid_manifold_deepest_out.free();
        k.ctx.structure_rigid_manifold_farthest_in.free();
        k.ctx.structure_rigid_manifold_farthest_out.free();

        k.ctx.structure_emissive_voxel_handles.free();

        k.ctx.structure_signals.free();

        k.ctx.structure_link_material_layout.free();
        k.ctx.structure_voxel_material_layout.free();
        k.ctx.structure_voxel_face_normal_layout.free();
        k.ctx.structure_link_layout.free();
        k.ctx.structure_voxel_layout.free();
        k.ctx.structure_rigid_body_layout.free();
        k.ctx.structure_rigid_body_bound_voxel_layout.free();
        k.ctx.structure_constraint_joint_layout.free();

        k.ctx.structure_constraint_joint_block_range_layout.free();

        k.ctx.structure_signal_layout.free();

        k.ctx.structure_records.free();
        k.ctx.structure_recorder_buffers.free();
        k.ctx.structure_controller_buffers.free();
        k.ctx.structure_voxel_record_handles.free();
        k.ctx.structure_link_record_handles.free();
        k.ctx.structure_rigid_body_record_handles.free();
        k.ctx.structure_constraint_joint_record_handles.free();

        k.ctx.structure_voxel_record_layout.free();
        k.ctx.structure_link_record_layout.free();
        k.ctx.structure_rigid_body_record_layout.free();
        k.ctx.structure_joint_record_layout.free();
        k.ctx.structure_constraint_joint_record_layout.free();

        k.ctx.structure_rigid_body_surface_voxel_to_rigid_body_reduction_input_layout.free();
        k.ctx.structure_rigid_body_surface_voxel_to_rigid_body_reduction_output_layout.free();

        k.ctx.cameras.free();
        k.ctx.camera_records.free();
        k.ctx.camera_recorder_buffers.free();
        k.ctx.camera_controller_buffers.free();
        k.ctx.camera_current_rgb_canvas.free();
        k.ctx.camera_next_rgb_canvas.free();
        k.ctx.camera_aux_normal.free();
        k.ctx.camera_aux_depth_z.free();
        k.ctx.camera_aux_hit_position.free();
        k.ctx.camera_aux_object_key.free();
        k.ctx.camera_aux_roughness.free();
        k.ctx.camera_aux_screen_motion.free();
        k.ctx.camera_aux_endpoint_hit_position.free();
        k.ctx.camera_aux_endpoint_normal.free();
        k.ctx.camera_aux_endpoint_object_key.free();
        k.ctx.camera_aux_endpoint_albedo.free();
        k.ctx.camera_aux_endpoint_roughness.free();
        k.ctx.camera_aux_endpoint_metalness.free();
        k.ctx.camera_aux_endpoint_emission_radiance.free();
        k.ctx.camera_aux_endpoint_material_type.free();
        k.ctx.camera_aux_endpoint_screen_motion.free();
        k.ctx.camera_aux_chain_throughput.free();
        k.ctx.camera_aux_chain_terminal_type.free();
        k.ctx.camera_prev_reservoir_di.free();
        k.ctx.camera_current_reservoir_di.free();
        k.ctx.camera_prev_reservoir_gi.free();
        k.ctx.camera_current_reservoir_gi.free();
        k.ctx.camera_spatial_reservoir_di.free();
        k.ctx.camera_spatial_reservoir_gi.free();
        k.ctx.camera_prev_aux_normal.free();
        k.ctx.camera_prev_aux_depth_z.free();
        k.ctx.camera_prev_aux_object_key.free();
        k.ctx.camera_denoiser_rgb_history.free();
        k.ctx.camera_denoiser_moment_history.free();
        k.ctx.camera_denoiser_history_length.free();
        k.ctx.camera_prev_denoiser_rgb_history.free();
        k.ctx.camera_prev_denoiser_moment_history.free();
        k.ctx.camera_prev_denoiser_history_length.free();
        k.ctx.camera_denoiser_variance.free();
        k.ctx.camera_next_denoiser_variance.free();

        k.ctx.camera_signals.free();

        k.ctx.camera_layout.free();
        k.ctx.camera_info_ray_layout.free();
        k.ctx.camera_rgb_ray_layout.free();
        k.ctx.camera_record_layout.free();
        k.ctx.camera_rgb_record_layout.free();
        k.ctx.camera_depth_record_layout.free();
        k.ctx.camera_normal_record_layout.free();
        k.ctx.camera_motion_record_layout.free();
        k.ctx.camera_entity_info_record_layout.free();
        k.ctx.camera_state_record_layout.free();

        k.ctx.camera_signal_layout.free();

        k.ctx.vision_materials.free();
        k.ctx.vision_material_layout.free();

        k.ctx.light_bin.free();

        k.ctx.ray_sensors.free();
        k.ctx.ray_sensor_records.free();
        k.ctx.ray_sensor_recorder_buffers.free();
        k.ctx.ray_sensor_controller_buffers.free();
        k.ctx.ray_sensor_directions.free();
        k.ctx.ray_sensor_signals.free();

        k.ctx.ray_sensor_layout.free();
        k.ctx.ray_sensor_ray_layout.free();
        k.ctx.ray_sensor_record_layout.free();
        k.ctx.ray_sensor_hit_record_layout.free();
        k.ctx.ray_sensor_entity_info_record_layout.free();
        k.ctx.ray_sensor_entity_detail_record_layout.free();
        k.ctx.ray_sensor_material_record_layout.free();
        k.ctx.ray_sensor_normal_record_layout.free();
        k.ctx.ray_sensor_velocity_record_layout.free();
        k.ctx.ray_sensor_state_record_layout.free();

        k.ctx.ray_sensor_signal_layout.free();

        k.ctx.intersect_regions.free();
        k.ctx.intersect_region_counts.free();
        k.ctx.intersect_region_offsets.free();
        k.ctx.intersect_region_pairs.free();
        k.ctx.intersect_region_unique_pairs.free();
        k.ctx.intersect_region_keys.free();
        k.ctx.intersect_region_sorted_keys.free();
        k.ctx.intersect_region_indices.free();
        k.ctx.intersect_region_sorted_indices.free();
        k.ctx.intersect_region_flags.free();
        k.ctx.intersect_region_prefix_sums.free();

        k.ctx.force_signals.free();
        k.ctx.force_signal_layout.free();
        k.ctx.force_rigid.free();
        k.ctx.force_soft.free();

        k.ctx.torque_signals.free();
        k.ctx.torque_signal_layout.free();
        k.ctx.torque_rigid.free();

        k.ctx.transform_signals.free();
        k.ctx.transform_signal_layout.free();
        k.ctx.transform_mem.free();
        k.ctx.entity_gid_of_wid.free();
        k.ctx.essence_gid_of_wid.free();

        delete k.ctx.host_data;
    });
    delete kernel.host_data;

    RS_LOG(_logger, debug, "free takes {}", timer.elapsedTimeString());

    // Drop cached body builds while the host provider that backs their hashmaps is still alive, so
    // the scoped providers do not outlive it and free into dangling memory at process exit.
    RS_KernelStructureVoxelManager::clearBuildCache();
    _thread_pool = nullptr;
    _device_provider = nullptr;
    _host_provider = nullptr;
}

std::vector<RS_WorldCommandReport> RS_KernelManager::load(
    const std::vector<RS_WorldCommand>& commands
) {
    std::lock_guard lock(_running_transaction_mutex);
    _kernel_data_critical_zone_depth = 0;

    StagingTransaction staging;
    std::vector<RS_WorldCommandReport> reports(commands.size());
    bool is_failed = false;
    for (RIndex i = 0; i < RIndex(commands.size()); ++i) {
        if (is_failed) {
            reports[i].reason = "aborted because of previous unsuccessful command";
            continue;
        }
        try {
            RS_WorldCommandReport command_report = _runCommand(commands[i], staging);
            RS_KernelDataManager* building_manager =
                std::exchange(staging.building_manager, nullptr);
            if (building_manager != nullptr) building_manager->build();
            reports[i] = std::move(command_report);
        } catch (const std::exception& e) {
            RS_LOG(
                _logger,
                error,
                "While loading command {}: {}.",
                enumToString(commands[i].type),
                e.what()
            );
            if (_message_sink) _message_sink(RSE_WORLD_MESSAGE_ERROR, e.what());
            reports[i].reason = e.what();
            is_failed = true;
            if (isInKernelDataCriticalZone()) {
                _stopOnBrokenKernelData(e.what());
                return reports;
            }
        }
    }

    try {
        if (is_failed) {
            _rollbackTransaction(staging);
        } else {
            _flushTransaction(staging);
        }
    } catch (const std::exception& e) {
        RS_LOG(_logger, error, "While landing the load: {}.", e.what());
        _stopOnBrokenKernelData(e.what());
    }
    return reports;
}

/*****************************************************************
 * Kernel management methods
 *****************************************************************/
void RS_KernelManager::markKernelModified() { _is_kernel_modified = true; }

bool RS_KernelManager::isKernelModified() const { return _is_kernel_modified; }

void RS_KernelManager::syncKernelIfNeeded() {
    // Nothing to push
    if (!_is_kernel_modified) return;
    // Drain the stream first so the constant-memory write cannot race in-flight launches or pending
    // device mutations.
    _device_provider->sync();
    device::RS_ConstantMemory::write(&kernel, _device_provider->device, sizeof(RS_Kernel));
    // The device now mirrors the host kernel.
    _is_kernel_modified = false;
}

/*****************************************************************
 * Record and signal methods
 *****************************************************************/
void RS_KernelManager::syncRecorderRecords() {
    for (auto& manager : _committed_structure_voxel_managers) {
        manager.second->syncRecorderRecords();
    }
    for (auto& manager : _committed_camera_perspective_managers) {
        manager.second->syncRecorderRecords();
    }
    for (auto& manager : _committed_camera_stereo_managers) {
        manager.second->syncRecorderRecords();
    }
    for (auto& manager : _committed_ray_sensor_managers) {
        manager.second->syncRecorderRecords();
    }
    for (auto& manager : _committed_intersect_region_managers) {
        manager.second->syncRecorderRecords();
    }
}

void RS_KernelManager::waitForRecorderRecordsSync() {
    for (auto& manager : _committed_structure_voxel_managers) {
        manager.second->waitForRecorderRecordsSync();
    }
    for (auto& manager : _committed_camera_perspective_managers) {
        manager.second->waitForRecorderRecordsSync();
    }
    for (auto& manager : _committed_camera_stereo_managers) {
        manager.second->waitForRecorderRecordsSync();
    }
    for (auto& manager : _committed_ray_sensor_managers) {
        manager.second->waitForRecorderRecordsSync();
    }
    for (auto& manager : _committed_intersect_region_managers) {
        manager.second->waitForRecorderRecordsSync();
    }
}

RS_WorldRecordBatch RS_KernelManager::getRecorderRecords() {
    waitForRecorderRecordsSync();

    // Every frame is gathered as a view into its manager's buffer first, so the batch is sized and
    // allocated once, then every frame is copied into it on its own thread.
    RS_WorldRecordBatch batch;
    auto gather_records = [&batch](auto& managers) {
        for (auto& [name, manager] : managers) {
            string recorder_name = manager->getRecordRecorderName();
            if (recorder_name.empty()) continue;
            RS_WorldRecordBatchEntry entry;
            entry.recorder_name = recorder_name;
            entry.name = name;
            for (auto& record : manager->getRecorderRecords()) entry.records.emplace_back(record);
            batch.entries.push_back(std::move(entry));
        }
    };
    gather_records(_committed_structure_voxel_managers);
    gather_records(_committed_camera_perspective_managers);
    gather_records(_committed_camera_stereo_managers);
    gather_records(_committed_ray_sensor_managers);
    gather_records(_committed_intersect_region_managers);

    std::vector<RS_WorldRecordVariant*> frames;
    std::vector<RBigSize> frame_offsets;
    RBigSize batch_size = 0;
    for (auto& entry : batch.entries) {
        for (auto& record : entry.records) {
            frames.push_back(&record);
            frame_offsets.push_back(batch_size);
            batch_size += getObjectGroupSize(record, RS_WORLD_RECORD_ALIGN_SIZE);
        }
    }
    if (batch_size == 0) return batch;

    batch.memory = RS_NdMemory<RByte>(batch_size, _host_provider);
    _thread_pool
        ->submitLoop(
            0,
            frames.size(),
            [&](RIndex i) {
                RS_WorldRecordVariant copy;
                copyObjectGroup(*frames[i], copy, batch.memory.toMemoryPtr() + frame_offsets[i]);
                *frames[i] = std::move(copy);
            }
        )
        .wait();
    return batch;
}

void RS_KernelManager::syncControllerRecords(
    const unordered_map<string, RS_DeviceLocation>& controller_devices
) {
    auto sync_records = [&controller_devices](auto& managers) {
        for (auto& [name, manager] : managers) {
            if (!manager->hasControllerRecord()) continue;
            manager->syncControllerRecord(
                _resolveControllerDevice(controller_devices, manager->getRecordControllerName())
            );
        }
    };
    sync_records(_committed_structure_voxel_managers);
    sync_records(_committed_camera_perspective_managers);
    sync_records(_committed_camera_stereo_managers);
    sync_records(_committed_ray_sensor_managers);
    sync_records(_committed_intersect_region_managers);
}

void RS_KernelManager::syncControllerSignals(
    const unordered_map<string, RS_DeviceLocation>& controller_devices
) {
    auto sync_signals = [&controller_devices](auto& managers) {
        for (auto& [name, manager] : managers) {
            if (!manager->hasControllerSignal()) continue;
            manager->syncControllerSignal(
                _resolveControllerDevice(controller_devices, manager->getSignalControllerName())
            );
        }
    };
    sync_signals(_committed_structure_voxel_managers);
    sync_signals(_committed_camera_perspective_managers);
    sync_signals(_committed_camera_stereo_managers);
    sync_signals(_committed_ray_sensor_managers);
    sync_signals(_committed_force_managers);
    sync_signals(_committed_torque_managers);
    sync_signals(_committed_transform_managers);
}

unordered_map<string, RS_KernelControllerBundle> RS_KernelManager::getControllerSignalsAndRecords(
    const unordered_map<string, RS_DeviceLocation>& controller_devices
) {
    unordered_map<string, RS_KernelControllerBundle> result;

    // Seed registered-but-idle controllers so they still surface.
    for (auto& [name, _] : controller_devices) result[name];

    // A signal goes to the controller that drives it, a record to the controller it is sent to.
    auto gather_signals = [&result, &controller_devices](auto& managers) {
        for (auto& [name, manager] : managers) {
            if (!manager->hasControllerSignal()) continue;
            const string controller_name = manager->getSignalControllerName();
            if (controller_name.empty()) continue;
            result[controller_name].signals.emplace_back(manager->getControllerSignal(
                _resolveControllerDevice(controller_devices, controller_name)
            ));
        }
    };
    auto gather_records = [&result, &controller_devices](auto& managers) {
        for (auto& [name, manager] : managers) {
            if (!manager->hasControllerRecord()) continue;
            const string controller_name = manager->getRecordControllerName();
            if (controller_name.empty()) continue;
            result[controller_name].records.emplace_back(manager->getControllerRecord(
                _resolveControllerDevice(controller_devices, controller_name)
            ));
        }
    };
    gather_signals(_committed_structure_voxel_managers);
    gather_signals(_committed_camera_perspective_managers);
    gather_signals(_committed_camera_stereo_managers);
    gather_signals(_committed_ray_sensor_managers);
    gather_signals(_committed_force_managers);
    gather_signals(_committed_torque_managers);
    gather_signals(_committed_transform_managers);
    gather_records(_committed_structure_voxel_managers);
    gather_records(_committed_camera_perspective_managers);
    gather_records(_committed_camera_stereo_managers);
    gather_records(_committed_ray_sensor_managers);
    gather_records(_committed_intersect_region_managers);

    return result;
}

void RS_KernelManager::setControllerSignals(
    const std::vector<RS_WorldControllerSignals>& signals,
    const unordered_map<string, RS_DeviceLocation>& controller_devices
) {
    unordered_map<string, RS_KernelControllerBundle> bundles =
        getControllerSignalsAndRecords(controller_devices);
    for (const RS_WorldControllerSignals& delivered : signals) {
        auto it = bundles.find(delivered.name);
        if (it == bundles.end() || it->second.signals.size() != delivered.signals.size()) {
            RS_LOG(
                _logger,
                warn,
                "Delivered signals of controller '{}' do not match its signals, dropped.",
                delivered.name
            );
            continue;
        }
        for (RIndex i = 0; i < RIndex(delivered.signals.size()); ++i) {
            const RS_WorldSignalVariant& source = delivered.signals[i];
            RS_WorldSignalVariant& target = it->second.signals[i];
            if (source.index() != target.index()) continue;
            RS_MemoryPtr source_memory;
            RS_MemoryPtr target_memory;
            source.visit([&source_memory](const auto& signal) { source_memory = signal.root; });
            target.visit([&target_memory](const auto& signal) { target_memory = signal.root; });
            if (source_memory.as<RByte>() == target_memory.as<RByte>()) continue;
            RS_WorldSignalVariant laid;
            copyObjectGroup(source, laid, target_memory);
        }
    }
}

void RS_KernelManager::finalizeTransformSignals() {
    for (auto& manager : _committed_transform_managers) {
        if (manager.second->isStaticRebuildPending()) markStaticVoxelMoved();
        manager.second->clearStaticRebuildPending();
    }
}

void RS_KernelManager::storeIntersectRegionRecorderRecords() {
    for (auto& [_, manager] : _committed_intersect_region_managers) {
        manager->storeRecorderRecord();
    }
}

void RS_KernelManager::storeIntersectRegionControllerRecords() {
    for (auto& [_, manager] : _committed_intersect_region_managers) {
        manager->storeControllerRecord();
    }
}

void RS_KernelManager::setIntersectRegionRecords(
    const std::vector<logic::RS_IntersectRegionPair>& pairs
) {
    // Stamp every record delivered this step with the current world step and time.
    RBigIndex step = kernel.getHostStep();
    RBigFloat time = kernel.getHostTime();

    unordered_map<RIndex, RS_KernelIntersectRegionManager*> manager_by_wid;
    for (auto& [_, rm] : _committed_intersect_region_managers) {
        manager_by_wid[rm->getWid()] = rm;
    }

    // Walk the record-wid-major pairs once; each contiguous run is one record's membership set.
    unordered_set<RIndex> filled;
    RSize n = pairs.size();
    RSize i = 0;
    while (i < n) {
        RIndex wid = pairs[i].record_wid;
        RSize start = i;
        while (i < n && pairs[i].record_wid == wid) i++;
        if (auto it = manager_by_wid.find(wid); it != manager_by_wid.end()) {
            it->second->setIntersectRegionRecord(pairs, start, i - start, step, time);
            filled.insert(wid);
        }
    }

    // Records with no membership this step get an empty set.
    for (auto& [wid, manager] : manager_by_wid) {
        if (filled.find(wid) == filled.end()) {
            manager->setIntersectRegionRecord(pairs, 0, 0, step, time);
        }
    }
}

/*****************************************************************
 * Executor methods
 *****************************************************************/
const std::unordered_set<RIndex>& RS_KernelManager::getDynamicStructureWids() {
    if (_is_dynamic_structure_wids_dirty) {
        _dynamic_structure_wids.clear();
        for (auto& [structure_name, mgr] : _committed_structure_voxel_managers) {
            if (mgr->hasDynamicVoxels()) _dynamic_structure_wids.insert(mgr->getWid());
        }
        _is_dynamic_structure_wids_dirty = false;
    }
    return _dynamic_structure_wids;
}

void RS_KernelManager::markVoxelPartitionModified() {
    _kernel_spatial_manager.markVoxelPartitionModified();
}

bool RS_KernelManager::isVoxelPartitionModified() const {
    return _kernel_spatial_manager.isVoxelPartitionModified();
}

void RS_KernelManager::clearVoxelPartitionModified() {
    _kernel_spatial_manager.clearVoxelPartitionModified();
}

void RS_KernelManager::markRigidBodyPartitionModified() {
    _kernel_spatial_manager.markRigidBodyPartitionModified();
}

bool RS_KernelManager::isRigidBodyPartitionModified() const {
    return _kernel_spatial_manager.isRigidBodyPartitionModified();
}

void RS_KernelManager::clearRigidBodyPartitionModified() {
    _kernel_spatial_manager.clearRigidBodyPartitionModified();
}

void RS_KernelManager::markStaticVoxelMoved() { _kernel_spatial_manager.markStaticVoxelMoved(); }

bool RS_KernelManager::isStaticVoxelMoved() const {
    return _kernel_spatial_manager.isStaticVoxelMoved();
}

void RS_KernelManager::clearStaticVoxelMoved() { _kernel_spatial_manager.clearStaticVoxelMoved(); }

void RS_KernelManager::markFloorTriangleModified() {
    _kernel_spatial_manager.markFloorTriangleModified();
}

bool RS_KernelManager::isFloorTriangleModified() const {
    return _kernel_spatial_manager.isFloorTriangleModified();
}

void RS_KernelManager::clearFloorTriangleModified() {
    _kernel_spatial_manager.clearFloorTriangleModified();
}

std::string RS_KernelManager::findEntityName(RIndex wid) {
    std::lock_guard lock(_running_transaction_mutex);
    if (wid == RS_WORLD_RSC_FLOOR_WID && _kernel_floor_manager) {
        return _kernel_floor_manager->getEntityName();
    }
    if (wid == RS_WORLD_RSC_COSMIC_BACKGROUND_WID && _kernel_cosmic_background_manager) {
        return _kernel_cosmic_background_manager->getEntityName();
    }
    return _kernel_id_manager.findEntityName(wid);
}

/*****************************************************************
 * Worker methods
 *****************************************************************/
std::string RS_KernelManager::getInfo(const std::string& info_name) {
    if (info_name == "device_memory_used")
        return _device_provider ? _device_provider->getProperty("memory_used") : "";
    if (info_name == "device_memory_capacity")
        return _device_provider ? _device_provider->getProperty("memory_capacity") : "";
    if (info_name == "host_memory_used") return std::to_string(RS_System::getUsedMemory());
    if (info_name == "host_memory_capacity") return std::to_string(RS_System::getTotalMemory());
    if (info_name == "device_name") {
        if (!_device_provider) return "";
        RS_DeviceLocation location = _device_provider->device;
        const char* type_name = "unknown";
        if (location.type == RSE_DEVICE_TYPE_CUDA)
            type_name = "cuda";
        else if (location.type == RSE_DEVICE_TYPE_CPU)
            type_name = "cpu";
        return std::string(type_name) + ":" + std::to_string(location.id);
    }
    if (kernel.host_data) return kernel.getExecutorInfo(info_name);
    return "";
}

const std::string& RS_KernelManager::getBrokenReason() const { return _broken_reason; }

void RS_KernelManager::pauseKernel() { _is_pause_requested = true; }

void RS_KernelManager::resumeKernel() { _is_pause_requested = false; }

void RS_KernelManager::step(RBigFloat time_budget) {
    if (_is_terminate_requested && !kernel.isTerminated()) {
        markKernelModified();
        kernel.terminate();
        RS_LOG(_logger, debug, "Terminate kernel.");
    }
    if (kernel.isTerminated()) return;

    const bool is_pause_requested = _is_pause_requested;
    if (kernel.isPaused() != is_pause_requested) {
        markKernelModified();
        if (is_pause_requested) {
            kernel.pause();
            RS_LOG(_logger, debug, "Pause kernel.");
        } else {
            kernel.resume();
            RS_LOG(_logger, debug, "Resume kernel.");
        }
    }

    RS_Timer timer;
    do {
        std::lock_guard lock(_running_transaction_mutex);
        _takeMailboxes();
        auto transaction = _findRunnableTransaction();
        if (transaction == _running_transactions.end()) break;
        _stepRunningTransaction(transaction);
    } while (!kernel.isTerminated() && timer.elapsed() < time_budget);
}

void RS_KernelManager::submitTransaction(RS_WorldTransaction transaction) {
    // A closed mailbox drops the transaction, and a stopped manager casts no vote on it.
    _submitted_transaction_mailbox.post(std::move(transaction));
}

bool RS_KernelManager::takeTransactionReport(RS_WorldTransactionReport& report) {
    return _transaction_report_mailbox.waitAndTakeFirst(report);
}

void RS_KernelManager::commitTransaction(RBigIndex id) {
    _transaction_decision_mailbox.post({id, RSE_WORLD_TRANSACTION_DECISION_COMMIT});
}

void RS_KernelManager::rollbackTransaction(RBigIndex id) {
    _transaction_decision_mailbox.post({id, RSE_WORLD_TRANSACTION_DECISION_ROLLBACK});
}

std::vector<RBigIndex> RS_KernelManager::cancelTransactions(const std::vector<RBigIndex>& ids) {
    std::vector<RBigIndex> cancelled;
    std::lock_guard lock(_running_transaction_mutex);
    _takeMailboxes();
    for (auto transaction = _running_transactions.begin();
         transaction != _running_transactions.end();) {
        auto next_transaction = std::next(transaction);
        const RBigIndex id = transaction->transaction.id;
        if (std::find(ids.begin(), ids.end(), id) != ids.end() &&
            transaction->decision != RSE_WORLD_TRANSACTION_DECISION_COMMIT) {
            // A build reads and writes its own manager only, so it ends while the mutex is locked.
            if (transaction->build_future.valid()) transaction->build_future.wait();
            _abortRunningTransaction(transaction, "cancelled by the supervisor");
            cancelled.push_back(id);
        }
        transaction = next_transaction;
    }
    return cancelled;
}

std::vector<RS_WorldCharacterizationName> RS_KernelManager::purge(
    const std::vector<RS_WorldCharacterizationName>& names
) {
    std::lock_guard lock(_running_transaction_mutex);

    // A transaction decided before the purge is flushed or rolled back first. The purge removes
    // what such a transaction built on a purged structure, and its staging points at it.
    _takeMailboxes();
    for (auto transaction = _running_transactions.begin();
         transaction != _running_transactions.end();) {
        auto next_transaction = std::next(transaction);
        if (transaction->decision != RSE_WORLD_TRANSACTION_DECISION_NONE) {
            _stepRunningTransaction(transaction);
        }
        transaction = next_transaction;
    }

    StagingTransaction staging;
    std::vector<RS_WorldCharacterizationName> removed;

    // Dependents before the structure they are built on, so nothing is left pointing at a gone
    // structure. A name the supervisor already listed is removed once.
    std::vector<RS_WorldCharacterizationName> ordered;
    std::set<RS_WorldCharacterizationName> is_ordered;
    for (const RS_WorldCharacterizationName& name : names) {
        if (name.type == RSE_WORLD_RSC_ENTITY) {
            auto it = _kernel_structure_voxel_managers.find(name.name);
            if (it != _kernel_structure_voxel_managers.end()) {
                for (const auto& dependent : _findLocalDependents(it->second->getWid())) {
                    if (is_ordered.insert(dependent).second) ordered.push_back(dependent);
                }
            }
        }
        if (is_ordered.insert(name).second) ordered.push_back(name);
    }

    // A purge runs where a throw would end the process, so a refusal before the kernel context is
    // touched is logged and the rest still goes; a throw inside the critical zone is a corrupted
    // context and ends the world.
    for (const RS_WorldCharacterizationName& name : ordered) {
        try {
            _removeByName(name, staging);
            removed.push_back(name);
            RS_LOG(_logger, warn, "Purged {}.", name.name);
        } catch (const std::exception& error) {
            if (isInKernelDataCriticalZone()) {
                _stopOnBrokenKernelData(error.what());
                return removed;
            }
            RS_LOG(_logger, error, "Cannot purge '{}': {}.", name.name, error.what());
        }
    }

    try {
        _flushTransaction(staging);
    } catch (const std::exception& error) {
        if (isInKernelDataCriticalZone()) {
            _stopOnBrokenKernelData(error.what());
            return removed;
        }
        RS_LOG(_logger, error, "Cannot flush the purge: {}.", error.what());
    }
    return removed;
}

/****************************************************************
 * Data manager methods
 ****************************************************************/
RS_MemoryProvider* RS_KernelManager::getDeviceProvider() const { return _device_provider; }

RS_MemoryProvider* RS_KernelManager::getHostProvider() const { return _host_provider; }

shared_ptr<logging::logger> RS_KernelManager::getLogger() const { return _logger; }

RSize RS_KernelManager::getKernelRecordBufferFrameNum() const {
    return _kernel_record_buffer_frame_num;
}

RSize RS_KernelManager::getMaxTaskThreads() const { return _max_task_threads; }

//----------------------------------------------------------------
// Singleton data managers
//----------------------------------------------------------------
RS_KernelIdManager& RS_KernelManager::getKernelIdManager() { return _kernel_id_manager; }

RS_KernelSpatialManager& RS_KernelManager::getKernelSpatialManager() {
    return _kernel_spatial_manager;
}

RS_KernelTextureManager& RS_KernelManager::getKernelTextureManager() {
    return _kernel_texture_manager;
}

RS_KernelMaterialManager& RS_KernelManager::getKernelMaterialManager() {
    return _kernel_material_manager;
}

const std::unique_ptr<RS_KernelCosmicBackgroundManager>&
RS_KernelManager::getKernelCosmicBackgroundManager() const {
    return _kernel_cosmic_background_manager;
}

const unique_ptr<RS_KernelFloorManager>& RS_KernelManager::getKernelFloorManager() const {
    return _kernel_floor_manager;
}

//----------------------------------------------------------------
// Name-keyed data managers
//----------------------------------------------------------------
unordered_map<string, unique_ptr<RS_KernelStructureVoxelManager>>&
RS_KernelManager::getKernelStructureVoxelManagers() {
    return _kernel_structure_voxel_managers;
}

unordered_map<string, unique_ptr<RS_KernelCameraPerspectiveManager>>&
RS_KernelManager::getKernelCameraPerspectiveManagers() {
    return _kernel_camera_perspective_managers;
}

unordered_map<string, unique_ptr<RS_KernelCameraStereoManager>>&
RS_KernelManager::getKernelCameraStereoManagers() {
    return _kernel_camera_stereo_managers;
}

unordered_map<string, unique_ptr<RS_KernelRaySensorManager>>&
RS_KernelManager::getKernelRaySensorManagers() {
    return _kernel_ray_sensor_managers;
}

unordered_map<string, unique_ptr<RS_KernelForceManager>>&
RS_KernelManager::getKernelForceManagers() {
    return _kernel_force_managers;
}

unordered_map<string, unique_ptr<RS_KernelTorqueManager>>&
RS_KernelManager::getKernelTorqueManagers() {
    return _kernel_torque_managers;
}

unordered_map<string, unique_ptr<RS_KernelTransformManager>>&
RS_KernelManager::getKernelTransformManagers() {
    return _kernel_transform_managers;
}

unordered_map<string, unique_ptr<RS_KernelIntersectRegionManager>>&
RS_KernelManager::getKernelIntersectRegionManagers() {
    return _kernel_intersect_region_managers;
}

bool RS_KernelManager::isInKernelDataCriticalZone() const {
    return _kernel_data_critical_zone_depth > 0;
}

void RS_KernelManager::enterKernelDataCriticalZone() {
    _kernel_data_critical_zone_depth += 1;
    // Sync to make sure all operations in memory provider stream are finished.
    if (_kernel_data_critical_zone_depth == 1) _device_provider->sync();
}

void RS_KernelManager::exitKernelDataCriticalZone() { _kernel_data_critical_zone_depth -= 1; }

void RS_KernelManager::_takeMailboxes() {
    for (const TransactionDecision& decision : _transaction_decision_mailbox.takeAll()) {
        for (RunningTransaction& transaction : _running_transactions) {
            if (transaction.transaction.id == decision.id) transaction.decision = decision.decision;
        }
    }

    for (RS_WorldTransaction& submitted_transaction : _submitted_transaction_mailbox.takeAll()) {
        RunningTransaction transaction;
        for (const RS_WorldCommand& command : submitted_transaction.commands) {
            switch (command.type) {
                case RSE_WORLD_COMMAND_ADD_RESOURCE:
                case RSE_WORLD_COMMAND_UPDATE_RESOURCE:
                case RSE_WORLD_COMMAND_REMOVE_RESOURCE:
                case RSE_WORLD_COMMAND_ADD_ESSENCE:
                case RSE_WORLD_COMMAND_UPDATE_ESSENCE:
                case RSE_WORLD_COMMAND_REMOVE_ESSENCE:
                    transaction.is_exclusive = true;
                    break;
                default:
                    break;
            }
        }
        transaction.transaction = std::move(submitted_transaction);
        _running_transactions.push_back(std::move(transaction));
    }
}

std::list<RS_KernelManager::RunningTransaction>::iterator
RS_KernelManager::_findRunnableTransaction() {
    RSize started_transaction_num = 0;
    RSize build_num = 0;
    bool is_exclusive_started = false;
    auto first_queued_transaction = _running_transactions.end();
    for (auto transaction = _running_transactions.begin();
         transaction != _running_transactions.end();
         ++transaction) {
        if (transaction->stage == RSE_KERNEL_TRANSACTION_QUEUED) {
            first_queued_transaction = transaction;
            break;
        }
        if (transaction->decision != RSE_WORLD_TRANSACTION_DECISION_NONE) return transaction;
        ++started_transaction_num;
        is_exclusive_started = is_exclusive_started || transaction->is_exclusive;
        if (transaction->build_future.valid()) ++build_num;
    }

    // The oldest queued transaction comes before the started ones when it may start.
    if (first_queued_transaction != _running_transactions.end()) {
        const bool is_startable = first_queued_transaction->is_exclusive
                                      ? started_transaction_num == 0
                                      : !is_exclusive_started;
        if (is_startable && started_transaction_num < _max_active_task_num) {
            return first_queued_transaction;
        }
    }

    for (auto transaction = _running_transactions.begin(); transaction != first_queued_transaction;
         ++transaction) {
        if (transaction->stage == RSE_KERNEL_TRANSACTION_PREPARING) return transaction;
        if (transaction->stage != RSE_KERNEL_TRANSACTION_BUILDING) continue;
        if (!transaction->build_future.valid()) {
            if (build_num < _max_build_task_num) return transaction;
            continue;
        }
        if (transaction->build_future.wait_for(std::chrono::seconds(0)) ==
            std::future_status::ready) {
            return transaction;
        }
    }
    return _running_transactions.end();
}

void RS_KernelManager::_stepRunningTransaction(
    std::list<RunningTransaction>::iterator transaction
) {
    const RBigIndex id = transaction->transaction.id;
    const std::vector<RS_WorldCommand>& commands = transaction->transaction.commands;
    StagingTransaction& staging = transaction->staging;
    RS_WorldTransactionReport& report = transaction->report;

    // Reset before dispatch; a sub-manager that enters a kernel-data critical zone and throws
    // before exiting leaves this nonzero, marking an unrecoverable failure.
    _kernel_data_critical_zone_depth = 0;

    if (transaction->decision != RSE_WORLD_TRANSACTION_DECISION_NONE) {
        const bool is_committed = transaction->decision == RSE_WORLD_TRANSACTION_DECISION_COMMIT;
        try {
            if (is_committed) {
                _flushTransaction(staging);
            } else {
                _rollbackTransaction(staging);
            }
            RS_LOG(
                _logger,
                debug,
                "Kernel manager {} transaction {}.",
                is_committed ? "committed" : "rolled back",
                id
            );
        } catch (const std::exception& e) {
            // A flush or a rollback touches the context, so a throw here is a corrupted context.
            RS_LOG(_logger, error, "While landing transaction {}: {}.", id, e.what());
            _stopOnBrokenKernelData(e.what());
        }
        _running_transactions.erase(transaction);
        return;
    }

    if (transaction->stage == RSE_KERNEL_TRANSACTION_QUEUED) {
        RS_LOG(
            _logger,
            debug,
            "Kernel manager starts transaction {} with {} commands.",
            id,
            commands.size()
        );
        report.id = id;
        report.reports.resize(commands.size());
        transaction->stage = RSE_KERNEL_TRANSACTION_PREPARING;
    }

    const RIndex command_index = transaction->next_command_index;
    try {
        if (transaction->stage == RSE_KERNEL_TRANSACTION_PREPARING) {
            if (command_index < RIndex(commands.size())) {
                report.reports[command_index] = _runCommand(commands[command_index], staging);
                if (staging.building_manager != nullptr) {
                    transaction->stage = RSE_KERNEL_TRANSACTION_BUILDING;
                } else {
                    ++transaction->next_command_index;
                }
            }
        } else if (!transaction->build_future.valid()) {
            RS_KernelDataManager* building_manager = staging.building_manager;
            transaction->build_future =
                _thread_pool->submitTask([building_manager]() { building_manager->build(); });
        } else {
            std::future<void> build_future = std::move(transaction->build_future);
            staging.building_manager = nullptr;
            build_future.get();
            ++transaction->next_command_index;
            transaction->stage = RSE_KERNEL_TRANSACTION_PREPARING;
        }
    } catch (const std::exception& e) {
        RS_LOG(
            _logger,
            error,
            "While executing command {} of transaction {}: {}.",
            enumToString(commands[command_index].type),
            id,
            e.what()
        );
        if (_message_sink) _message_sink(RSE_WORLD_MESSAGE_ERROR, e.what());
        // A failure before the kernel-data critical zone is a recoverable characterization
        // error. A failure inside it leaves the context corrupted, so the kernel stops here
        // and free does the coarse teardown.
        if (isInKernelDataCriticalZone()) {
            _stopOnBrokenKernelData(e.what());
            return;
        }
        report.reports[command_index] = RS_WorldCommandReport{};
        report.reports[command_index].reason = e.what();
        ++transaction->next_command_index;
        _abortRunningTransaction(transaction, "aborted because of previous unsuccessful command");
        return;
    }

    // A prepared transaction is reported, then waits for the supervisor's decision.
    if (transaction->stage == RSE_KERNEL_TRANSACTION_PREPARING &&
        transaction->next_command_index == RIndex(commands.size())) {
        report.is_prepared = true;
        _pushTransactionReport(std::move(report));
        transaction->stage = RSE_KERNEL_TRANSACTION_PREPARED;
    }

    // The transaction moves behind the other started ones, so the next slice goes to another one.
    auto first_queued_transaction = std::find_if(
        _running_transactions.begin(),
        _running_transactions.end(),
        [](const RunningTransaction& other) { return other.stage == RSE_KERNEL_TRANSACTION_QUEUED; }
    );
    _running_transactions.splice(first_queued_transaction, _running_transactions, transaction);
}

void RS_KernelManager::_rollbackRunningTransaction(
    std::list<RunningTransaction>::iterator transaction
) {
    if (transaction->stage == RSE_KERNEL_TRANSACTION_QUEUED) return;
    try {
        _rollbackTransaction(transaction->staging);
    } catch (const std::exception& e) {
        // A rollback touches the context, so a throw here is a corrupted context.
        RS_LOG(
            _logger,
            error,
            "While rolling back transaction {}: {}.",
            transaction->transaction.id,
            e.what()
        );
        _stopOnBrokenKernelData(e.what());
    }
}

void RS_KernelManager::_abortRunningTransaction(
    std::list<RunningTransaction>::iterator transaction,
    const std::string& reason
) {
    _rollbackRunningTransaction(transaction);

    // A prepared transaction has been reported already.
    if (transaction->stage != RSE_KERNEL_TRANSACTION_PREPARED) {
        RS_WorldTransactionReport& report = transaction->report;
        report.id = transaction->transaction.id;
        report.reports.resize(transaction->transaction.commands.size());
        for (RIndex i = transaction->next_command_index; i < RIndex(report.reports.size()); ++i) {
            report.reports[i] = RS_WorldCommandReport{};
            report.reports[i].reason = reason;
        }
        report.is_prepared = false;
        _pushTransactionReport(std::move(report));
    }
    _running_transactions.erase(transaction);
}

void RS_KernelManager::_pushTransactionReport(RS_WorldTransactionReport report) {
    _transaction_report_mailbox.post(std::move(report));
}

void RS_KernelManager::_stopOnBrokenKernelData(const std::string& reason) {
    RS_LOG(_logger, error, "Critical failure in modifying kernel data, stopping: {}.", reason);
    _broken_reason = "critical failure in modifying kernel data: " + reason;

    _is_terminate_requested = true;
    kernel.terminate();
    while (isInKernelDataCriticalZone()) exitKernelDataCriticalZone();
    _submitted_transaction_mailbox.close();
    _transaction_decision_mailbox.close();
    _transaction_report_mailbox.close();
}

void RS_KernelManager::_configureLayoutGrowthPolicies(RS_KernelContextHostData* host_data) {
    std::string capacity_string = _device_provider->getProperty("memory_capacity");
    if (capacity_string.empty()) return;

    RBigSize capacity_bytes = std::stoull(capacity_string);
    if (capacity_bytes == 0) return;

    const bool is_f64 = kernel.ctx_accuracy == RSE_FLOAT_64;

    // Convert the memory budget into an element budget using each layout's own element size, then
    // double the reserve below 40% of the budget and grow by a 2% chunk above it.
    auto apply = [&](RS_PooledLayout& layout, RBigSize element_bytes, RSize minimum_capacity) {
        RSize capacity_elements = static_cast<RSize>(capacity_bytes / element_bytes);
        RSize double_below_threshold = static_cast<RSize>(capacity_elements * 0.4);
        RSize growth_elements = static_cast<RSize>(capacity_elements * 0.02);
        layout.setGrowthPolicy(double_below_threshold, growth_elements, minimum_capacity);
    };

    apply(
        host_data->structure_link_material_layout,
        is_f64 ? sizeof(logic::RS_LinkMaterialMem<RSE_FLOAT_64>)
               : sizeof(logic::RS_LinkMaterialMem<RSE_FLOAT_32>),
        1024
    );
    apply(
        host_data->structure_voxel_material_layout,
        is_f64 ? sizeof(logic::RS_VoxelMaterialMem<RSE_FLOAT_64>)
               : sizeof(logic::RS_VoxelMaterialMem<RSE_FLOAT_32>),
        1024
    );
    apply(
        host_data->structure_link_layout,
        is_f64 ? sizeof(logic::RS_LinkMem<RSE_FLOAT_64>) : sizeof(logic::RS_LinkMem<RSE_FLOAT_32>),
        16384
    );
    apply(
        host_data->structure_voxel_layout,
        is_f64 ? sizeof(logic::RS_VoxelMem<RSE_FLOAT_64>)
               : sizeof(logic::RS_VoxelMem<RSE_FLOAT_32>),
        16384
    );
    apply(
        host_data->structure_rigid_body_layout,
        is_f64 ? sizeof(logic::RS_RigidBodyMem<RSE_FLOAT_64>)
               : sizeof(logic::RS_RigidBodyMem<RSE_FLOAT_32>),
        1024
    );
    apply(
        host_data->structure_rigid_body_bound_voxel_layout,
        is_f64 ? sizeof(logic::RS_RigidBodyBoundVoxelMem<RSE_FLOAT_64>)
               : sizeof(logic::RS_RigidBodyBoundVoxelMem<RSE_FLOAT_32>),
        16384
    );
    apply(
        host_data->structure_constraint_joint_layout,
        is_f64 ? sizeof(logic::RS_ConstraintJointMem<RSE_FLOAT_64>)
               : sizeof(logic::RS_ConstraintJointMem<RSE_FLOAT_32>),
        1024
    );

    RS_LOG(
        _logger,
        debug,
        "Layout growth policies configured (memory_capacity={} bytes)",
        capacity_bytes
    );
}

RS_WorldCommandReport
RS_KernelManager::_runCommand(const RS_WorldCommand& command, StagingTransaction& staging) {
    switch (command.type) {
        case RSE_WORLD_COMMAND_ADD_RESOURCE:
            return _addResource(command.argument.as<RSC_ResourceVariant>(), command.gid, staging);
        case RSE_WORLD_COMMAND_UPDATE_RESOURCE: {
            auto& p = command.argument.as<std::pair<std::string, RSC_ResourceVariant>>();
            return _updateResource(p.first, p.second, command.gid, staging);
        }
        case RSE_WORLD_COMMAND_REMOVE_RESOURCE:
            return _removeResource(command.argument.as<std::string>(), staging);
        case RSE_WORLD_COMMAND_ADD_ESSENCE:
            return _addEssence(command.argument.as<RSC_EssenceVariant>(), command.gid, staging);
        case RSE_WORLD_COMMAND_UPDATE_ESSENCE: {
            auto& p = command.argument.as<std::pair<std::string, RSC_EssenceVariant>>();
            return _updateEssence(p.first, p.second, command.gid, staging);
        }
        case RSE_WORLD_COMMAND_REMOVE_ESSENCE:
            return _removeEssence(command.argument.as<std::string>(), staging);
        case RSE_WORLD_COMMAND_ADD_ENTITY:
            return _addEntity(command.argument.as<RSC_EntityVariant>(), command.gid, staging);
        case RSE_WORLD_COMMAND_REMOVE_ENTITY:
            return _removeEntity(command.argument.as<std::string>(), staging);
        case RSE_WORLD_COMMAND_FREEZE_ENTITY:
            return _freezeEntity(command.argument.as<std::string>(), staging);
        case RSE_WORLD_COMMAND_UNFREEZE_ENTITY:
            return _unfreezeEntity(command.argument.as<std::string>(), staging);
        case RSE_WORLD_COMMAND_ADD_RECORD:
            return _addRecord(command.argument.as<RSC_RecordVariant>(), command.gid, staging);
        case RSE_WORLD_COMMAND_REMOVE_RECORD:
            return _removeRecord(command.argument.as<std::string>(), staging);
        case RSE_WORLD_COMMAND_ADD_SIGNAL:
            return _addSignal(command.argument.as<RSC_SignalVariant>(), command.gid, staging);
        case RSE_WORLD_COMMAND_REMOVE_SIGNAL:
            return _removeSignal(command.argument.as<std::string>(), staging);
        case RSE_WORLD_COMMAND_SET_SIMULATION:
            return _setSimulationRSC(command.argument.as<RSC_Simulation>(), staging);
    }
    RS_THROW(RS_InvalidArgumentException("Unknown command type {}", RIndex(command.type)));
}

RS_WorldCommandReport
RS_KernelManager::_setSimulationRSC(const RSC_Simulation& simulation, StagingTransaction& staging) {
    PendingChange change;
    change.type = RSE_KERNEL_PENDING_CHANGE_SET_SIMULATION;
    change.simulation = simulation;
    staging.pending_changes.push_back(std::move(change));
    RS_WorldCommandReport report;
    report.is_success = true;
    return report;
}

void RS_KernelManager::_applySimulationRSC(const RSC_Simulation& simulation) {
    RS_Timer timer;

    // Sync to make sure all operations in memory provider stream are finished
    _device_provider->sync();

    // Kernel settings are modified, needs to update kernel
    markKernelModified();

    _simulation_rsc = simulation;

    // Seed
    kernel.seed = simulation.seed;

    // Time
    kernel.time_is_aligned_to_wallclock = simulation.time.is_aligned_to_wallclock;

    // Environment
    kernel.world_grav_acc = simulation.environment.gravity_acceleration;

    // Soft body
    kernel.softbody_internal_damping_z = simulation.soft_body.internal_damping_z;
    kernel.softbody_contact_damping_z = simulation.soft_body.contact_damping_z;
    kernel.softbody_global_damping_z = simulation.soft_body.global_damping_z;
    kernel.softbody_integration_frequency_multiplier =
        simulation.soft_body.integration_frequency_multiplier;
    kernel.softbody_link_max_compression = simulation.soft_body.link_max_compression;
    kernel.softbody_friction_max_penetration_ratio =
        simulation.soft_body.friction_max_penetration_ratio;

    // Rigid body constraint solver
    kernel.rigidbody_constraint_iterations = simulation.rigid_body.constraint_iterations;
    kernel.rigidbody_constraint_position_correction_ratio =
        simulation.rigid_body.constraint_position_correction_ratio;
    kernel.rigidbody_constraint_warm_start_damping_z =
        simulation.rigid_body.constraint_warm_start_damping_z;
    kernel.rigidbody_constraint_stiffness_initial =
        simulation.rigid_body.constraint_stiffness_initial;
    kernel.rigidbody_constraint_stiffness_min_threshold =
        simulation.rigid_body.constraint_stiffness_min_threshold;
    kernel.rigidbody_constraint_stiffness_max_threshold =
        simulation.rigid_body.constraint_stiffness_max_threshold;
    kernel.rigidbody_constraint_stiffness_auto_adjust_watt_threshold =
        simulation.rigid_body.constraint_stiffness_auto_adjust_watt_threshold;
    kernel.rigidbody_constraint_stiffness_auto_adjust_step =
        simulation.rigid_body.constraint_stiffness_auto_adjust_step;

    // Rigid body contact solver
    kernel.rigidbody_contact_iterations = simulation.rigid_body.contact_iterations;
    kernel.rigidbody_contact_position_correction_iterations =
        simulation.rigid_body.contact_position_correction_iterations;
    kernel.rigidbody_contact_manifold_size = simulation.rigid_body.contact_manifold_size;
    kernel.rigidbody_contact_position_correction_ratio =
        simulation.rigid_body.contact_position_correction_ratio;
    kernel.rigidbody_contact_warm_start_damping_z =
        simulation.rigid_body.contact_warm_start_damping_z;
    kernel.rigidbody_contact_slop = simulation.rigid_body.contact_slop;

    // Rigid body damping
    kernel.rigidbody_linear_damping_z = simulation.rigid_body.linear_damping_z;
    kernel.rigidbody_angular_damping_z = simulation.rigid_body.angular_damping_z;

    // Vision trace
    kernel.vision_light_bin_cell_size = simulation.vision.light.light_bin_cell_size;
    kernel.vision_light_bin_probe_num = simulation.vision.light.light_bin_probe_num;
    kernel.vision_trace_firefly_cap = simulation.vision.trace.firefly_cap;
    kernel.vision_trace_russian_roulette_start_depth =
        simulation.vision.trace.russian_roulette_start_depth;

    // Vision ReSTIR DI / GI
    kernel.vision_is_restir_enabled = simulation.vision.restir.is_enabled;
    kernel.vision_restir_disocclusion_position_threshold =
        simulation.vision.restir.disocclusion_position_threshold;
    kernel.vision_restir_disocclusion_normal_threshold =
        simulation.vision.restir.disocclusion_normal_threshold;
    kernel.vision_restir_max_specular_chain = simulation.vision.restir.max_specular_chain;
    kernel.vision_restir_di_m_cap = simulation.vision.restir.di_m_cap;
    kernel.vision_restir_di_spatial_neighbors = simulation.vision.restir.di_spatial_neighbors;
    kernel.vision_restir_di_spatial_radius = simulation.vision.restir.di_spatial_radius;
    kernel.vision_restir_gi_is_bounce_nee_enabled =
        simulation.vision.restir.is_gi_bounce_nee_enabled;
    kernel.vision_restir_gi_m_cap = simulation.vision.restir.gi_m_cap;
    kernel.vision_restir_gi_spatial_neighbors = simulation.vision.restir.gi_spatial_neighbors;
    kernel.vision_restir_gi_spatial_radius = simulation.vision.restir.gi_spatial_radius;
    kernel.vision_restir_gi_validation_period = simulation.vision.restir.gi_validation_period;

    // Vision denoise
    kernel.vision_denoise_atrous_iterations = 0;
    kernel.vision_denoise_atrous_min_passes = 0;
    kernel.vision_denoise_sigma_color = 0;
    kernel.vision_denoise_sigma_normal = 0;
    kernel.vision_denoise_sigma_depth = 0;
    kernel.vision_denoise_temporal_alpha = 0;
    kernel.vision_denoise_temporal_alpha_moments = 0;
    kernel.vision_denoise_temporal_min_history = 0;
    simulation.vision.denoise.visit([&](auto& d) {
        using T = std::decay_t<decltype(d)>;
        if constexpr (std::is_same_v<T, RSC_SimulationVisionDenoiseNone>) {
            kernel.vision_denoise_type = RSE_VISION_DENOISE_NONE;
        } else if constexpr (std::is_same_v<T, RSC_SimulationVisionDenoiseAtrous>) {
            kernel.vision_denoise_type = RSE_VISION_DENOISE_ATROUS;
            kernel.vision_denoise_atrous_iterations = d.atrous_iterations;
            kernel.vision_denoise_atrous_min_passes = d.atrous_min_passes;
            kernel.vision_denoise_sigma_color = d.sigma_color;
            kernel.vision_denoise_sigma_normal = d.sigma_normal;
            kernel.vision_denoise_sigma_depth = d.sigma_depth;
        } else if constexpr (std::is_same_v<T, RSC_SimulationVisionDenoiseSVGF>) {
            kernel.vision_denoise_type = RSE_VISION_DENOISE_SVGF;
            kernel.vision_denoise_atrous_iterations = d.atrous_iterations;
            kernel.vision_denoise_atrous_min_passes = d.atrous_min_passes;
            kernel.vision_denoise_sigma_color = d.sigma_color;
            kernel.vision_denoise_sigma_normal = d.sigma_normal;
            kernel.vision_denoise_sigma_depth = d.sigma_depth;
            kernel.vision_denoise_temporal_alpha = d.temporal_alpha;
            kernel.vision_denoise_temporal_alpha_moments = d.temporal_alpha_moments;
            kernel.vision_denoise_temporal_min_history = d.temporal_min_history;
        }
    });

    // Control / record frequencies
    kernel.control_frequency = simulation.control.frequency;
    kernel.record_frequency = simulation.record.frequency;

    // Stop condition
    kernel.host_data->stop_condition = simulation.stop_condition;

    RS_LOG(_logger, debug, "applySimulationRSC takes {}.", timer.elapsedTimeString());
}

/*****************************************************************
 * Resource
 *****************************************************************/
RS_WorldCommandReport RS_KernelManager::_addResource(
    const RSC_ResourceVariant& resource,
    RGid gid,
    StagingTransaction& staging
) {
    std::string name;
    resource.visit([&](auto& r) {
        using T = std::decay_t<decltype(r)>;
        name = r.name;
        if constexpr (std::is_same_v<T, RSC_TextureConstant> ||
                      std::is_same_v<T, RSC_TextureGrid>) {
            _kernel_texture_manager.addTexture(RS_KernelTextureManager::SupportedRSC(r), gid);
        }
    });
    RS_WorldCommandReport report;
    report.is_success = true;
    report.rsc_name = {RSE_WORLD_RSC_RESOURCE, name};
    return report;
}

RS_WorldCommandReport RS_KernelManager::_updateResource(
    const std::string& name,
    const RSC_ResourceVariant& resource,
    RGid gid,
    StagingTransaction& staging
) {
    _removeResource(name, staging);
    return _addResource(resource, gid, staging);
}

RS_WorldCommandReport
RS_KernelManager::_removeResource(const std::string& name, StagingTransaction& staging) {
    // Texture is the only resource kind today; new kinds get added here.
    _kernel_texture_manager.removeTexture(name);
    RS_WorldCommandReport report;
    report.is_success = true;
    report.rsc_name = {RSE_WORLD_RSC_RESOURCE, name};
    return report;
}

/*****************************************************************
 * Essence
 *****************************************************************/
RS_WorldCommandReport RS_KernelManager::_addEssence(
    const RSC_EssenceVariant& essence,
    RGid gid,
    StagingTransaction& staging
) {
    std::string name;
    essence.visit([&](auto& c) {
        using T = std::decay_t<decltype(c)>;
        name = c.name;
        if constexpr (std::is_same_v<T, RSC_Material>) {
            _kernel_material_manager.addMaterial(c, gid);
        } else if constexpr (std::is_same_v<T, RSC_MaterialPairPropertyCoulombFriction> ||
                             std::is_same_v<T, RSC_MaterialPairPropertyRestitution>) {
            _kernel_material_manager.addMaterialProperty(
                RS_KernelMaterialManager::PairPropertyVariant(c), gid
            );
        } else {
            _kernel_material_manager.addMaterialProperty(
                RS_KernelMaterialManager::UnaryPropertyVariant(c), gid
            );
        }
    });
    RS_WorldCommandReport report;
    report.is_success = true;
    report.rsc_name = {RSE_WORLD_RSC_ESSENCE, name};
    return report;
}

RS_WorldCommandReport RS_KernelManager::_updateEssence(
    const std::string& name,
    const RSC_EssenceVariant& essence,
    RGid gid,
    StagingTransaction& staging
) {
    std::string new_name;
    essence.visit([&](auto& c) { new_name = c.name; });
    if (new_name != name) {
        RS_THROW(RS_InvalidCharacterizationException(
            "Cannot update essence '{}' with a characterization named '{}'", name, new_name
        ));
    }

    _removeEssence(name, staging);
    return _addEssence(essence, gid, staging);
}

RS_WorldCommandReport
RS_KernelManager::_removeEssence(const std::string& name, StagingTransaction& staging) {
    RS_WorldCommandReport report;
    report.is_success = true;
    report.rsc_name = {RSE_WORLD_RSC_ESSENCE, name};
    if (_kernel_material_manager.findMaterial(name) != RS_NULL_INDEX) {
        _kernel_material_manager.removeMaterial(name);
        return report;
    }
    if (_kernel_material_manager.hasMaterialProperty(name)) {
        _kernel_material_manager.removeMaterialProperty(name);
        return report;
    }
    RS_THROW(RS_NotFoundException("Essence '{}' not found", name));
}

/*****************************************************************
 * Entity
 *****************************************************************/
RS_WorldCommandReport RS_KernelManager::_addEntity(
    const RSC_EntityVariant& entity,
    RGid gid,
    StagingTransaction& staging
) {
    std::string name;
    entity.visit([&](auto& c) {
        using T = std::decay_t<decltype(c)>;
        name = c.name;
        if (_findEntityManager(name) != nullptr) {
            RS_THROW(RS_InvalidCharacterizationException("Duplicate entity name '{}'", name));
        }
        if constexpr (std::is_same_v<T, RSC_StructureVoxel>) {
            auto mgr = std::make_unique<RS_KernelStructureVoxelManager>(this, c, gid);
            _kernel_structure_voxel_managers[c.name] = std::move(mgr);
            _stageCommit(
                staging,
                RSE_KERNEL_MANAGER_STRUCTURE_VOXEL,
                c.name,
                _kernel_structure_voxel_managers[c.name].get()
            );
        } else if constexpr (std::is_same_v<T, RSC_CameraPerspectiveFree> ||
                             std::is_same_v<T, RSC_CameraPerspectiveRigidBodyLinked>) {
            auto mgr = std::make_unique<RS_KernelCameraPerspectiveManager>(this, c, gid);
            _kernel_camera_perspective_managers[c.name] = std::move(mgr);
            _stageCommit(
                staging,
                RSE_KERNEL_MANAGER_CAMERA_PERSPECTIVE,
                c.name,
                _kernel_camera_perspective_managers[c.name].get()
            );
        } else if constexpr (std::is_same_v<T, RSC_CameraStereoFree> ||
                             std::is_same_v<T, RSC_CameraStereoRigidBodyLinked>) {
            auto mgr = std::make_unique<RS_KernelCameraStereoManager>(this, c, gid);
            _kernel_camera_stereo_managers[c.name] = std::move(mgr);
            _stageCommit(
                staging,
                RSE_KERNEL_MANAGER_CAMERA_STEREO,
                c.name,
                _kernel_camera_stereo_managers[c.name].get()
            );
        } else if constexpr (std::is_same_v<T, RSC_RaySensorFree> ||
                             std::is_same_v<T, RSC_RaySensorRigidBodyLinked>) {
            auto mgr = std::make_unique<RS_KernelRaySensorManager>(this, c, gid);
            _kernel_ray_sensor_managers[c.name] = std::move(mgr);
            _stageCommit(
                staging,
                RSE_KERNEL_MANAGER_RAY_SENSOR,
                c.name,
                _kernel_ray_sensor_managers[c.name].get()
            );
        } else if constexpr (std::is_same_v<T, RSC_FloorFlat> ||
                             std::is_same_v<T, RSC_FloorArray>) {
            if (_kernel_floor_manager) {
                RS_THROW(RS_DuplicateException("Floor entity already exists"));
            }
            _kernel_floor_manager = std::make_unique<RS_KernelFloorManager>(this, c, gid);
            _kernel_id_manager.markGidTableModified();
            _stageCommit(staging, RSE_KERNEL_MANAGER_FLOOR, c.name, _kernel_floor_manager.get());
        } else if constexpr (std::is_same_v<T, RSC_CosmicBackgroundUniform> ||
                             std::is_same_v<T, RSC_CosmicBackgroundGradient> ||
                             std::is_same_v<T, RSC_CosmicBackgroundHosekWilkie>) {
            if (_kernel_cosmic_background_manager) {
                RS_THROW(RS_DuplicateException("Cosmic background entity already exists"));
            }
            _kernel_cosmic_background_manager =
                std::make_unique<RS_KernelCosmicBackgroundManager>(this, c, gid);
            _kernel_id_manager.markGidTableModified();
            _stageCommit(
                staging,
                RSE_KERNEL_MANAGER_COSMIC_BACKGROUND,
                c.name,
                _kernel_cosmic_background_manager.get()
            );
        }
    });
    RS_WorldCommandReport report;
    report.is_success = true;
    report.rsc_name = {RSE_WORLD_RSC_ENTITY, name};
    return report;
}

RS_WorldCommandReport
RS_KernelManager::_removeEntity(const std::string& name, StagingTransaction& staging) {
    RS_WorldCommandReport report;
    report.is_success = true;
    report.rsc_name = {RSE_WORLD_RSC_ENTITY, name};
    if (auto it = _kernel_structure_voxel_managers.find(name);
        it != _kernel_structure_voxel_managers.end()) {
        _stageDecommit(staging, RSE_KERNEL_MANAGER_STRUCTURE_VOXEL, name, it->second);
        _kernel_structure_voxel_managers.erase(it);
        return report;
    }
    if (auto it = _kernel_camera_perspective_managers.find(name);
        it != _kernel_camera_perspective_managers.end()) {
        _stageDecommit(staging, RSE_KERNEL_MANAGER_CAMERA_PERSPECTIVE, name, it->second);
        _kernel_camera_perspective_managers.erase(it);
        return report;
    }
    if (auto it = _kernel_camera_stereo_managers.find(name);
        it != _kernel_camera_stereo_managers.end()) {
        _stageDecommit(staging, RSE_KERNEL_MANAGER_CAMERA_STEREO, name, it->second);
        _kernel_camera_stereo_managers.erase(it);
        return report;
    }
    if (auto it = _kernel_ray_sensor_managers.find(name); it != _kernel_ray_sensor_managers.end()) {
        _stageDecommit(staging, RSE_KERNEL_MANAGER_RAY_SENSOR, name, it->second);
        _kernel_ray_sensor_managers.erase(it);
        return report;
    }
    if (_kernel_floor_manager) {
        if (_kernel_floor_manager->getEntityName() == name) {
            _kernel_id_manager.markGidTableModified();
            _stageDecommit(staging, RSE_KERNEL_MANAGER_FLOOR, name, _kernel_floor_manager);
            return report;
        }
    }
    if (_kernel_cosmic_background_manager) {
        if (_kernel_cosmic_background_manager->getEntityName() == name) {
            _kernel_id_manager.markGidTableModified();
            _stageDecommit(
                staging,
                RSE_KERNEL_MANAGER_COSMIC_BACKGROUND,
                name,
                _kernel_cosmic_background_manager
            );
            return report;
        }
    }
    RS_THROW(RS_NotFoundException("Entity '{}' not found", name));
}

RS_WorldCommandReport
RS_KernelManager::_freezeEntity(const std::string& name, StagingTransaction& staging) {
    RS_KernelEntityManager* manager = _findEntityManager(name);
    if (manager == nullptr) RS_THROW(RS_NotFoundException("Entity '{}' not found", name));
    PendingChange change;
    change.type = RSE_KERNEL_PENDING_CHANGE_FREEZE;
    change.name = name;
    change.manager = manager;
    staging.pending_changes.push_back(std::move(change));
    RS_WorldCommandReport report;
    report.is_success = true;
    report.rsc_name = {RSE_WORLD_RSC_ENTITY, name};
    return report;
}

RS_WorldCommandReport
RS_KernelManager::_unfreezeEntity(const std::string& name, StagingTransaction& staging) {
    RS_KernelEntityManager* manager = _findEntityManager(name);
    if (manager == nullptr) RS_THROW(RS_NotFoundException("Entity '{}' not found", name));
    PendingChange change;
    change.type = RSE_KERNEL_PENDING_CHANGE_UNFREEZE;
    change.name = name;
    change.manager = manager;
    staging.pending_changes.push_back(std::move(change));
    RS_WorldCommandReport report;
    report.is_success = true;
    report.rsc_name = {RSE_WORLD_RSC_ENTITY, name};
    return report;
}

/*****************************************************************
 * Record
 *****************************************************************/
RS_WorldCommandReport RS_KernelManager::_addRecord(
    const RSC_RecordVariant& record,
    RGid gid,
    StagingTransaction& staging
) {
    std::string name;
    record.visit([&](auto& r) {
        using T = std::decay_t<decltype(r)>;
        name = r.name;
        if (_kernel_intersect_region_managers.count(name) > 0) {
            RS_THROW(RS_InvalidCharacterizationException("Duplicate record name '{}'", name));
        }
        if constexpr (std::is_same_v<T, RSC_IntersectRegionCuboid> ||
                      std::is_same_v<T, RSC_IntersectRegionCuboidRigidBodyLinked> ||
                      std::is_same_v<T, RSC_IntersectRegionSphere> ||
                      std::is_same_v<T, RSC_IntersectRegionSphereRigidBodyLinked>) {
            auto mgr = std::make_unique<RS_KernelIntersectRegionManager>(
                this, RS_KernelIntersectRegionManager::SupportedRSC(r), gid
            );
            _kernel_intersect_region_managers[r.name] = std::move(mgr);
            _stageCommit(
                staging,
                RSE_KERNEL_MANAGER_INTERSECT_REGION,
                r.name,
                _kernel_intersect_region_managers[r.name].get()
            );
        }
    });
    RS_WorldCommandReport report;
    report.is_success = true;
    report.rsc_name = {RSE_WORLD_RSC_RECORD, name};
    return report;
}

RS_WorldCommandReport
RS_KernelManager::_removeRecord(const std::string& name, StagingTransaction& staging) {
    RS_WorldCommandReport report;
    report.is_success = true;
    report.rsc_name = {RSE_WORLD_RSC_RECORD, name};
    if (auto it = _kernel_intersect_region_managers.find(name);
        it != _kernel_intersect_region_managers.end()) {
        _stageDecommit(staging, RSE_KERNEL_MANAGER_INTERSECT_REGION, name, it->second);
        _kernel_intersect_region_managers.erase(it);
        return report;
    }
    RS_THROW(RS_NotFoundException("Record '{}' not found", name));
}

/*****************************************************************
 * Signal
 *****************************************************************/
RS_WorldCommandReport RS_KernelManager::_addSignal(
    const RSC_SignalVariant& signal,
    RGid gid,
    StagingTransaction& staging
) {
    std::string name;
    signal.visit([&](auto& s) {
        using T = std::decay_t<decltype(s)>;
        name = s.name;
        if (_kernel_force_managers.count(name) > 0 || _kernel_torque_managers.count(name) > 0 ||
            _kernel_transform_managers.count(name) > 0) {
            RS_THROW(RS_InvalidCharacterizationException("Duplicate signal name '{}'", name));
        }
        if constexpr (std::is_same_v<T, RSC_Force>) {
            auto mgr = std::make_unique<RS_KernelForceManager>(this, s, gid);
            _kernel_force_managers[s.name] = std::move(mgr);
            _stageCommit(
                staging, RSE_KERNEL_MANAGER_FORCE, s.name, _kernel_force_managers[s.name].get()
            );
        } else if constexpr (std::is_same_v<T, RSC_Torque>) {
            auto mgr = std::make_unique<RS_KernelTorqueManager>(this, s, gid);
            _kernel_torque_managers[s.name] = std::move(mgr);
            _stageCommit(
                staging, RSE_KERNEL_MANAGER_TORQUE, s.name, _kernel_torque_managers[s.name].get()
            );
        } else if constexpr (std::is_same_v<T, RSC_Transform>) {
            auto mgr = std::make_unique<RS_KernelTransformManager>(this, s, gid);
            _kernel_transform_managers[s.name] = std::move(mgr);
            _stageCommit(
                staging,
                RSE_KERNEL_MANAGER_TRANSFORM,
                s.name,
                _kernel_transform_managers[s.name].get()
            );
        }
    });
    RS_WorldCommandReport report;
    report.is_success = true;
    report.rsc_name = {RSE_WORLD_RSC_SIGNAL, name};
    return report;
}

RS_WorldCommandReport
RS_KernelManager::_removeSignal(const std::string& name, StagingTransaction& staging) {
    RS_WorldCommandReport report;
    report.is_success = true;
    report.rsc_name = {RSE_WORLD_RSC_SIGNAL, name};
    if (auto it = _kernel_force_managers.find(name); it != _kernel_force_managers.end()) {
        _stageDecommit(staging, RSE_KERNEL_MANAGER_FORCE, name, it->second);
        _kernel_force_managers.erase(it);
        return report;
    }
    if (auto it = _kernel_torque_managers.find(name); it != _kernel_torque_managers.end()) {
        _stageDecommit(staging, RSE_KERNEL_MANAGER_TORQUE, name, it->second);
        _kernel_torque_managers.erase(it);
        return report;
    }
    if (auto it = _kernel_transform_managers.find(name); it != _kernel_transform_managers.end()) {
        _stageDecommit(staging, RSE_KERNEL_MANAGER_TRANSFORM, name, it->second);
        _kernel_transform_managers.erase(it);
        return report;
    }
    RS_THROW(RS_NotFoundException("Signal '{}' not found", name));
}

/*****************************************************************
 * Purge
 *****************************************************************/
RS_WorldCommandReport RS_KernelManager::_removeByName(
    const RS_WorldCharacterizationName& name,
    StagingTransaction& staging
) {
    switch (name.type) {
        case RSE_WORLD_RSC_RESOURCE:
            return _removeResource(name.name, staging);
        case RSE_WORLD_RSC_ESSENCE:
            return _removeEssence(name.name, staging);
        case RSE_WORLD_RSC_ENTITY:
            return _removeEntity(name.name, staging);
        case RSE_WORLD_RSC_RECORD:
            return _removeRecord(name.name, staging);
        case RSE_WORLD_RSC_SIGNAL:
            return _removeSignal(name.name, staging);
        default:
            break;
    }
    RS_THROW(RS_InvalidArgumentException(
        "Kind {} of '{}' is not held by the kernel manager", RIndex(name.type), name.name
    ));
}

std::vector<RS_WorldCharacterizationName> RS_KernelManager::_findLocalDependents(
    RIndex structure_wid
) {
    std::vector<RS_WorldCharacterizationName> dependents;
    for (auto& [key, manager] : _kernel_force_managers) {
        if (manager->getStructureWid() == structure_wid) {
            dependents.push_back({RSE_WORLD_RSC_SIGNAL, manager->getSignalName()});
        }
    }
    for (auto& [key, manager] : _kernel_torque_managers) {
        if (manager->getStructureWid() == structure_wid) {
            dependents.push_back({RSE_WORLD_RSC_SIGNAL, manager->getSignalName()});
        }
    }
    for (auto& [key, manager] : _kernel_transform_managers) {
        if (manager->getStructureWid() == structure_wid) {
            dependents.push_back({RSE_WORLD_RSC_SIGNAL, manager->getSignalName()});
        }
    }
    for (auto& [key, manager] : _kernel_camera_perspective_managers) {
        if (manager->getStructureWid() == structure_wid) {
            dependents.push_back({RSE_WORLD_RSC_ENTITY, manager->getEntityName()});
        }
    }
    for (auto& [key, manager] : _kernel_camera_stereo_managers) {
        if (manager->getStructureWid() == structure_wid) {
            dependents.push_back({RSE_WORLD_RSC_ENTITY, manager->getEntityName()});
        }
    }
    for (auto& [key, manager] : _kernel_ray_sensor_managers) {
        if (manager->getStructureWid() == structure_wid) {
            dependents.push_back({RSE_WORLD_RSC_ENTITY, manager->getEntityName()});
        }
    }
    for (auto& [key, manager] : _kernel_intersect_region_managers) {
        if (manager->getStructureWid() == structure_wid) {
            dependents.push_back({RSE_WORLD_RSC_RECORD, manager->getRecordName()});
        }
    }
    return dependents;
}

/*****************************************************************
 * Pending commit staging and flush
 *****************************************************************/
RS_KernelEntityManager* RS_KernelManager::_findEntityManager(const std::string& name) {
    if (auto it = _kernel_structure_voxel_managers.find(name);
        it != _kernel_structure_voxel_managers.end())
        return it->second.get();
    if (auto it = _kernel_camera_perspective_managers.find(name);
        it != _kernel_camera_perspective_managers.end())
        return it->second.get();
    if (auto it = _kernel_camera_stereo_managers.find(name);
        it != _kernel_camera_stereo_managers.end())
        return it->second.get();
    if (auto it = _kernel_ray_sensor_managers.find(name); it != _kernel_ray_sensor_managers.end())
        return it->second.get();
    if (_kernel_floor_manager) {
        if (_kernel_floor_manager->getEntityName() == name) return _kernel_floor_manager.get();
    }
    if (_kernel_cosmic_background_manager) {
        if (_kernel_cosmic_background_manager->getEntityName() == name)
            return _kernel_cosmic_background_manager.get();
    }
    return nullptr;
}

void RS_KernelManager::_stageCommit(
    StagingTransaction& staging,
    RSE_KernelManagerType type,
    const std::string& name,
    RS_KernelDataManager* manager
) {
    PendingChange change;
    change.type = RSE_KERNEL_PENDING_CHANGE_COMMIT;
    change.manager_type = type;
    change.name = name;
    change.manager = manager;
    staging.pending_changes.push_back(std::move(change));
    staging.building_manager = manager;
}

bool RS_KernelManager::_retractPendingCommit(
    StagingTransaction& staging,
    RS_KernelDataManager* manager
) {
    auto& changes = staging.pending_changes;
    auto it = std::remove_if(changes.begin(), changes.end(), [&](const PendingChange& change) {
        return change.type == RSE_KERNEL_PENDING_CHANGE_COMMIT && change.manager == manager;
    });
    bool is_retracted = it != changes.end();
    changes.erase(it, changes.end());
    return is_retracted;
}

template <typename Manager>
void RS_KernelManager::_stageDecommit(
    StagingTransaction& staging,
    RSE_KernelManagerType type,
    const std::string& name,
    std::unique_ptr<Manager>& manager
) {
    // Added earlier in this same transaction, so it never reached the context. Drop it.
    if (_retractPendingCommit(staging, manager.get())) {
        manager.reset();
        return;
    }
    manager->retire();
    PendingChange change;
    change.type = RSE_KERNEL_PENDING_CHANGE_DECOMMIT;
    change.manager_type = type;
    change.name = name;
    change.manager = manager.get();
    staging.pending_changes.push_back(std::move(change));
    RetiredManager retired;
    retired.type = type;
    retired.name = name;
    retired.manager = std::move(manager);
    staging.retired_managers.push_back(std::move(retired));
}

void RS_KernelManager::_flushTransaction(StagingTransaction& staging) {
    // Removals first, so the layout segments they free are reusable by the adds in this flush, and
    // a material's vision slot is freed only after the last structure pointing at it has left.
    for (auto& change : staging.pending_changes) {
        if (change.type != RSE_KERNEL_PENDING_CHANGE_DECOMMIT) continue;
        change.manager->decommit();
        _eraseCommittedManager(change.manager_type, change.name);
    }
    staging.retired_managers.clear();

    // Textures and materials commit before structures and floors so their grid handles and vision
    // material slots resolve.
    _kernel_texture_manager.commit();
    _kernel_material_manager.commit();
    for (auto& change : staging.pending_changes) {
        if (change.type != RSE_KERNEL_PENDING_CHANGE_COMMIT) continue;
        change.manager->commit();
        _insertCommittedManager(change.manager_type, change.name, change.manager);
    }

    for (auto& change : staging.pending_changes) {
        switch (change.type) {
            case RSE_KERNEL_PENDING_CHANGE_FREEZE:
                static_cast<RS_KernelEntityManager*>(change.manager)->freeze();
                break;
            case RSE_KERNEL_PENDING_CHANGE_UNFREEZE:
                static_cast<RS_KernelEntityManager*>(change.manager)->unfreeze();
                break;
            case RSE_KERNEL_PENDING_CHANGE_SET_SIMULATION:
                _applySimulationRSC(change.simulation);
                break;
            default:
                break;
        }
    }
    _kernel_id_manager.syncGidTableIfNeeded(
        _kernel_floor_manager ? _kernel_floor_manager->getGid() : RS_NULL_GID,
        _kernel_cosmic_background_manager ? _kernel_cosmic_background_manager->getGid()
                                          : RS_NULL_GID
    );
    staging.pending_changes.clear();
}

void RS_KernelManager::_rollbackTransaction(StagingTransaction& staging) {
    // Reverse of the order the work was done. Adds go first, which gives back every name and
    // reference they took; then the shared managers put their retired names back; then the
    // retired managers take their names and references back, which is why the materials have to
    // be there before them.
    for (auto it = staging.pending_changes.rbegin(); it != staging.pending_changes.rend(); ++it) {
        if (it->type == RSE_KERNEL_PENDING_CHANGE_COMMIT) _eraseManager(it->manager_type, it->name);
    }
    _kernel_texture_manager.rollback();
    _kernel_material_manager.rollback();
    for (auto& retired : staging.retired_managers) {
        retired.manager->unretire();
        _restoreRetiredManager(retired);
    }
    staging.retired_managers.clear();
    staging.pending_changes.clear();
}

void RS_KernelManager::_eraseManager(RSE_KernelManagerType type, const std::string& name) {
    switch (type) {
        case RSE_KERNEL_MANAGER_STRUCTURE_VOXEL:
            _kernel_structure_voxel_managers.erase(name);
            break;
        case RSE_KERNEL_MANAGER_CAMERA_PERSPECTIVE:
            _kernel_camera_perspective_managers.erase(name);
            break;
        case RSE_KERNEL_MANAGER_CAMERA_STEREO:
            _kernel_camera_stereo_managers.erase(name);
            break;
        case RSE_KERNEL_MANAGER_RAY_SENSOR:
            _kernel_ray_sensor_managers.erase(name);
            break;
        case RSE_KERNEL_MANAGER_FLOOR:
            _kernel_floor_manager.reset();
            break;
        case RSE_KERNEL_MANAGER_COSMIC_BACKGROUND:
            _kernel_cosmic_background_manager.reset();
            break;
        case RSE_KERNEL_MANAGER_FORCE:
            _kernel_force_managers.erase(name);
            break;
        case RSE_KERNEL_MANAGER_TORQUE:
            _kernel_torque_managers.erase(name);
            break;
        case RSE_KERNEL_MANAGER_TRANSFORM:
            _kernel_transform_managers.erase(name);
            break;
        case RSE_KERNEL_MANAGER_INTERSECT_REGION:
            _kernel_intersect_region_managers.erase(name);
            break;
    }
}

void RS_KernelManager::_restoreRetiredManager(RetiredManager& retired) {
    RS_KernelDataManager* raw = retired.manager.release();
    switch (retired.type) {
        case RSE_KERNEL_MANAGER_STRUCTURE_VOXEL:
            _kernel_structure_voxel_managers[retired.name].reset(
                static_cast<RS_KernelStructureVoxelManager*>(raw)
            );
            break;
        case RSE_KERNEL_MANAGER_CAMERA_PERSPECTIVE:
            _kernel_camera_perspective_managers[retired.name].reset(
                static_cast<RS_KernelCameraPerspectiveManager*>(raw)
            );
            break;
        case RSE_KERNEL_MANAGER_CAMERA_STEREO:
            _kernel_camera_stereo_managers[retired.name].reset(
                static_cast<RS_KernelCameraStereoManager*>(raw)
            );
            break;
        case RSE_KERNEL_MANAGER_RAY_SENSOR:
            _kernel_ray_sensor_managers[retired.name].reset(
                static_cast<RS_KernelRaySensorManager*>(raw)
            );
            break;
        case RSE_KERNEL_MANAGER_FLOOR:
            _kernel_floor_manager.reset(static_cast<RS_KernelFloorManager*>(raw));
            break;
        case RSE_KERNEL_MANAGER_COSMIC_BACKGROUND:
            _kernel_cosmic_background_manager.reset(
                static_cast<RS_KernelCosmicBackgroundManager*>(raw)
            );
            break;
        case RSE_KERNEL_MANAGER_FORCE:
            _kernel_force_managers[retired.name].reset(static_cast<RS_KernelForceManager*>(raw));
            break;
        case RSE_KERNEL_MANAGER_TORQUE:
            _kernel_torque_managers[retired.name].reset(static_cast<RS_KernelTorqueManager*>(raw));
            break;
        case RSE_KERNEL_MANAGER_TRANSFORM:
            _kernel_transform_managers[retired.name].reset(
                static_cast<RS_KernelTransformManager*>(raw)
            );
            break;
        case RSE_KERNEL_MANAGER_INTERSECT_REGION:
            _kernel_intersect_region_managers[retired.name].reset(
                static_cast<RS_KernelIntersectRegionManager*>(raw)
            );
            break;
    }
}

void RS_KernelManager::_insertCommittedManager(
    RSE_KernelManagerType type,
    const std::string& name,
    RS_KernelDataManager* manager
) {
    switch (type) {
        case RSE_KERNEL_MANAGER_STRUCTURE_VOXEL:
            _committed_structure_voxel_managers[name] =
                static_cast<RS_KernelStructureVoxelManager*>(manager);
            _is_dynamic_structure_wids_dirty = true;
            break;
        case RSE_KERNEL_MANAGER_CAMERA_PERSPECTIVE:
            _committed_camera_perspective_managers[name] =
                static_cast<RS_KernelCameraPerspectiveManager*>(manager);
            break;
        case RSE_KERNEL_MANAGER_CAMERA_STEREO:
            _committed_camera_stereo_managers[name] =
                static_cast<RS_KernelCameraStereoManager*>(manager);
            break;
        case RSE_KERNEL_MANAGER_RAY_SENSOR:
            _committed_ray_sensor_managers[name] = static_cast<RS_KernelRaySensorManager*>(manager);
            break;
        case RSE_KERNEL_MANAGER_FORCE:
            _committed_force_managers[name] = static_cast<RS_KernelForceManager*>(manager);
            break;
        case RSE_KERNEL_MANAGER_TORQUE:
            _committed_torque_managers[name] = static_cast<RS_KernelTorqueManager*>(manager);
            break;
        case RSE_KERNEL_MANAGER_TRANSFORM:
            _committed_transform_managers[name] = static_cast<RS_KernelTransformManager*>(manager);
            break;
        case RSE_KERNEL_MANAGER_INTERSECT_REGION:
            _committed_intersect_region_managers[name] =
                static_cast<RS_KernelIntersectRegionManager*>(manager);
            break;
        case RSE_KERNEL_MANAGER_FLOOR:
        case RSE_KERNEL_MANAGER_COSMIC_BACKGROUND:
            break;
    }
}

void RS_KernelManager::_eraseCommittedManager(RSE_KernelManagerType type, const std::string& name) {
    switch (type) {
        case RSE_KERNEL_MANAGER_STRUCTURE_VOXEL:
            _committed_structure_voxel_managers.erase(name);
            _is_dynamic_structure_wids_dirty = true;
            break;
        case RSE_KERNEL_MANAGER_CAMERA_PERSPECTIVE:
            _committed_camera_perspective_managers.erase(name);
            break;
        case RSE_KERNEL_MANAGER_CAMERA_STEREO:
            _committed_camera_stereo_managers.erase(name);
            break;
        case RSE_KERNEL_MANAGER_RAY_SENSOR:
            _committed_ray_sensor_managers.erase(name);
            break;
        case RSE_KERNEL_MANAGER_FORCE:
            _committed_force_managers.erase(name);
            break;
        case RSE_KERNEL_MANAGER_TORQUE:
            _committed_torque_managers.erase(name);
            break;
        case RSE_KERNEL_MANAGER_TRANSFORM:
            _committed_transform_managers.erase(name);
            break;
        case RSE_KERNEL_MANAGER_INTERSECT_REGION:
            _committed_intersect_region_managers.erase(name);
            break;
        case RSE_KERNEL_MANAGER_FLOOR:
        case RSE_KERNEL_MANAGER_COSMIC_BACKGROUND:
            break;
    }
}

RS_DeviceLocation RS_KernelManager::_resolveControllerDevice(
    const unordered_map<string, RS_DeviceLocation>& controller_devices,
    const string& controller_name
) {
    auto it = controller_devices.find(controller_name);
    return it != controller_devices.end() ? it->second : RS_DeviceLocation(RSE_DEVICE_TYPE_CPU, 0);
}

}  // namespace rise
