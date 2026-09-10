// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include <algorithm>
#include <new>
#include <set>

#include "rise_origin/device/platform/rs_platform.h"
#include "rise_origin/device/rs_constant_memory.h"
#include "rise_origin/core/common/rs_world_object_group_copy.h"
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

void RS_KernelManager::init(
    RS_MemoryProvider* host_provider,
    RS_MemoryProvider* device_provider,
    RSize record_buffer_frame_num,
    std::function<void(RSE_WorldMessageLevel, const std::string&)> message_sink
) {
    if (logging::get("root")) _logger = logging::get("root")->clone("kernel manager");
    _thread_pool = make_shared<RS_ThreadPool>(RS_MIN(std::thread::hardware_concurrency(), 32));
    _host_provider = host_provider;
    _device_provider = device_provider;
    _kernel_record_buffer_frame_num = record_buffer_frame_num;
    _message_sink = std::move(message_sink);
    _kernel_commit_thread = make_unique<thread>(&RS_KernelManager::_kernelCommitThreadFunc, this);

    // Budget the shared structure build cache at a tenth of the host memory free at startup.
    RS_KernelStructureVoxelManager::setBuildCacheByteSize(RS_System::getAvailableMemory() / 10);
}

void RS_KernelManager::free() {
    // Not inited
    if (!_thread_pool) return;
    // Drop cached body builds while the host provider that backs their hashmaps is still alive, so
    // the scoped providers do not outlive it and free into dangling memory at process exit.
    RS_KernelStructureVoxelManager::clearBuildCache();
    _thread_pool = nullptr;
    _device_provider = nullptr;
    _host_provider = nullptr;
    // Signal the commit thread to terminate
    _transaction_queue_cv.notify_one();
    _kernel_commit_thread->join();
    _kernel_commit_thread = nullptr;
}

void RS_KernelManager::initKernel(RSE_FloatType context_mem_accuracy) {
    RS_Timer timer;

    markKernelModified();
    kernel.host_data = new RS_KernelHostData();
    kernel.ctx_accuracy = context_mem_accuracy;

    // Initialize context.
    castKernelPtrAndCall(&kernel, [](auto k_ptr) {
        using KernelType = std::decay_t<decltype(*k_ptr)>;
        new (&k_ptr->ctx) typename KernelType::ContextType();
    });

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

        k.ctx.host_data = new RS_KernelContextHostData();

        k.ctx.host_data->structure_rigid_body_surface_voxel_to_rigid_body_reduction_layout
            .associateInputLayout(k.ctx.host_data->structure_rigid_body_bound_voxel_layout);
        k.ctx.host_data->structure_rigid_body_surface_voxel_to_rigid_body_reduction_layout
            .associateOutputLayout(k.ctx.host_data->structure_rigid_body_layout);

        _configureLayoutGrowthPolicies(k.ctx.host_data);
    });

    RS_LOG(_logger, debug, "initKernel takes {}", timer.elapsedTimeString());
    is_kernel_inited.store(true, std::memory_order_release);
}

void RS_KernelManager::freeKernel() {
    if (!kernel.isTerminated()) {
        RS_LOG(_logger, error, "Cannot free the kernel: it is not terminated.");
        return;
    }

    RS_Timer timer;

    is_kernel_inited.store(false, std::memory_order_release);

    // Finish remaining operations before tear down.
    if (_host_provider) _host_provider->sync();
    if (_device_provider) _device_provider->sync();

    // Coarse teardown: destroy the kernel data managers. Their destructors release local memory
    // and references without touching the context, which is freed raw below.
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
    _is_dynamic_structure_gids_dirty = true;

    // Cosmic background must release before the texture manager for texture dependencies.
    _kernel_cosmic_background_manager.reset();

    // Material manager frees before texture manager for texture references.
    _kernel_material_manager.free();

    _kernel_spatial_manager.free();
    _kernel_texture_manager.free();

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

        delete k.ctx.host_data;
    });
    delete kernel.host_data;

    RS_LOG(_logger, debug, "freeKernel takes {}", timer.elapsedTimeString());
}

void RS_KernelManager::pauseCommandExecution() {
    std::unique_lock lock(_command_execution_mutex);
    _command_execution_cv.wait(lock, [this]() { return _command_execution_depth == 0; });
    ++_command_pause_count;
}

void RS_KernelManager::resumeCommandExecution() {
    std::unique_lock lock(_command_execution_mutex);
    if (--_command_pause_count == 0) _command_execution_cv.notify_all();
}

void RS_KernelManager::acquireCriticalDataAccess() { _kernel_data_mutex.lock(); }

void RS_KernelManager::releaseCriticalDataAccess() { _kernel_data_mutex.unlock(); }

/*****************************************************************
 * Kernel Management APIs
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
 * World execution APIs
 *****************************************************************/
void RS_KernelManager::syncRecorderRecords() {
    RS_KernelManagerCommandExecutionGuard guard(this);
    for (auto& manager : _kernel_structure_voxel_managers) {
        manager.second->syncRecorderRecords();
    }
    for (auto& manager : _kernel_camera_perspective_managers) {
        manager.second->syncRecorderRecords();
    }
    for (auto& manager : _kernel_camera_stereo_managers) {
        manager.second->syncRecorderRecords();
    }
    for (auto& manager : _kernel_ray_sensor_managers) {
        manager.second->syncRecorderRecords();
    }
    for (auto& manager : _kernel_intersect_region_managers) {
        manager.second->syncRecorderRecords();
    }
}

void RS_KernelManager::waitForRecorderRecordsSync() {
    RS_KernelManagerCommandExecutionGuard guard(this);
    for (auto& manager : _kernel_structure_voxel_managers) {
        manager.second->waitForRecorderRecordsSync();
    }
    for (auto& manager : _kernel_camera_perspective_managers) {
        manager.second->waitForRecorderRecordsSync();
    }
    for (auto& manager : _kernel_camera_stereo_managers) {
        manager.second->waitForRecorderRecordsSync();
    }
    for (auto& manager : _kernel_ray_sensor_managers) {
        manager.second->waitForRecorderRecordsSync();
    }
    for (auto& manager : _kernel_intersect_region_managers) {
        manager.second->waitForRecorderRecordsSync();
    }
}

RS_WorldRecordBatch RS_KernelManager::getRecorderRecords() {
    RS_KernelManagerCommandExecutionGuard guard(this);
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
    gather_records(_kernel_structure_voxel_managers);
    gather_records(_kernel_camera_perspective_managers);
    gather_records(_kernel_camera_stereo_managers);
    gather_records(_kernel_ray_sensor_managers);
    gather_records(_kernel_intersect_region_managers);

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
                copyObjectGroup(
                    *frames[i], copy, batch.memory.toMemoryPtr() + frame_offsets[i]
                );
                *frames[i] = std::move(copy);
            }
        )
        .wait();
    return batch;
}

void RS_KernelManager::syncControllerRecords(
    const unordered_map<string, RS_DeviceLocation>& controller_devices
) {
    RS_KernelManagerCommandExecutionGuard guard(this);
    auto sync_records = [&controller_devices](auto& managers) {
        for (auto& [name, manager] : managers) {
            if (!manager->hasControllerRecord()) continue;
            manager->syncControllerRecord(
                _resolveControllerDevice(controller_devices, manager->getRecordControllerName())
            );
        }
    };
    sync_records(_kernel_structure_voxel_managers);
    sync_records(_kernel_camera_perspective_managers);
    sync_records(_kernel_camera_stereo_managers);
    sync_records(_kernel_ray_sensor_managers);
    sync_records(_kernel_intersect_region_managers);
}

void RS_KernelManager::syncControllerSignals(
    const unordered_map<string, RS_DeviceLocation>& controller_devices
) {
    RS_KernelManagerCommandExecutionGuard guard(this);
    auto sync_signals = [&controller_devices](auto& managers) {
        for (auto& [name, manager] : managers) {
            if (!manager->hasControllerSignal()) continue;
            manager->syncControllerSignal(
                _resolveControllerDevice(controller_devices, manager->getSignalControllerName())
            );
        }
    };
    sync_signals(_kernel_structure_voxel_managers);
    sync_signals(_kernel_camera_perspective_managers);
    sync_signals(_kernel_camera_stereo_managers);
    sync_signals(_kernel_ray_sensor_managers);
    sync_signals(_kernel_force_managers);
    sync_signals(_kernel_torque_managers);
    sync_signals(_kernel_transform_managers);
}

unordered_map<string, RS_KernelControllerBundle> RS_KernelManager::getControllerSignalsAndRecords(
    const unordered_map<string, RS_DeviceLocation>& controller_devices
) {
    RS_KernelManagerCommandExecutionGuard guard(this);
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
    gather_signals(_kernel_structure_voxel_managers);
    gather_signals(_kernel_camera_perspective_managers);
    gather_signals(_kernel_camera_stereo_managers);
    gather_signals(_kernel_ray_sensor_managers);
    gather_signals(_kernel_force_managers);
    gather_signals(_kernel_torque_managers);
    gather_signals(_kernel_transform_managers);
    gather_records(_kernel_structure_voxel_managers);
    gather_records(_kernel_camera_perspective_managers);
    gather_records(_kernel_camera_stereo_managers);
    gather_records(_kernel_ray_sensor_managers);
    gather_records(_kernel_intersect_region_managers);

    return result;
}

void RS_KernelManager::finalizeTransformSignals() {
    for (auto& manager : _kernel_transform_managers) {
        if (manager.second->isStaticRebuildPending()) markStaticVoxelMoved();
        manager.second->clearStaticRebuildPending();
    }
}

void RS_KernelManager::storeIntersectRegionRecorderRecords() {
    for (auto& [_, manager] : _kernel_intersect_region_managers) {
        manager->storeRecorderRecord();
    }
}

void RS_KernelManager::storeIntersectRegionControllerRecords() {
    for (auto& [_, manager] : _kernel_intersect_region_managers) {
        manager->storeControllerRecord();
    }
}

void RS_KernelManager::setIntersectRegionRecords(
    const std::vector<logic::RS_IntersectRegionPair>& pairs
) {
    // Stamp every record delivered this step with the current world step and time.
    RBigIndex step = kernel.getHostStep();
    RBigFloat time = kernel.getHostTime();

    unordered_map<RIndex, RS_KernelIntersectRegionManager*> manager_by_gid;
    for (auto& [_, rm] : _kernel_intersect_region_managers) {
        manager_by_gid[rm->getRecordGid()] = rm.get();
    }

    // Walk the record-gid-major pairs once; each contiguous run is one record's membership set.
    unordered_set<RIndex> filled;
    RSize n = pairs.size();
    RSize i = 0;
    while (i < n) {
        RIndex gid = pairs[i].record_gid;
        RSize start = i;
        while (i < n && pairs[i].record_gid == gid) i++;
        if (auto it = manager_by_gid.find(gid); it != manager_by_gid.end()) {
            it->second->setIntersectRegionRecord(pairs, start, i - start, step, time);
            filled.insert(gid);
        }
    }

    // Records with no membership this step get an empty set.
    for (auto& [gid, manager] : manager_by_gid) {
        if (filled.find(gid) == filled.end()) {
            manager->setIntersectRegionRecord(pairs, 0, 0, step, time);
        }
    }
}

const std::unordered_set<RIndex>& RS_KernelManager::getDynamicStructureGIDs() {
    if (_is_dynamic_structure_gids_dirty) {
        _dynamic_structure_gids.clear();
        for (auto& [structure_name, mgr] : _kernel_structure_voxel_managers) {
            if (mgr->hasDynamicVoxels()) _dynamic_structure_gids.insert(mgr->getEntityGid());
        }
        _is_dynamic_structure_gids_dirty = false;
    }
    return _dynamic_structure_gids;
}

std::string RS_KernelManager::purgeStructure(RIndex structure_gid) {
    RS_KernelManagerCommandExecutionGuard guard(this);
    StagingTransaction staging;

    // Resolve the structure name from its gid.
    std::string name;
    for (auto& [structure_name, mgr] : _kernel_structure_voxel_managers) {
        if (mgr->getEntityGid() == structure_gid) {
            name = structure_name;
            break;
        }
    }
    if (name.empty()) {
        RS_LOG(_logger, error, "Cannot purge structure with gid {}: not found.", structure_gid);
        return name;
    }

    // Gather the dependents that hold a reference on this structure.
    std::vector<std::string> dependent_signals;
    std::vector<std::string> dependent_cameras;
    std::vector<std::string> dependent_records;

    for (auto& [key, mgr] : _kernel_force_managers) {
        if (mgr->getStructureGid() == structure_gid)
            dependent_signals.push_back(mgr->getSignalName());
    }
    for (auto& [key, mgr] : _kernel_torque_managers) {
        if (mgr->getStructureGid() == structure_gid)
            dependent_signals.push_back(mgr->getSignalName());
    }
    for (auto& [key, mgr] : _kernel_transform_managers) {
        if (mgr->getStructureGid() == structure_gid)
            dependent_signals.push_back(mgr->getSignalName());
    }
    for (auto& [key, mgr] : _kernel_camera_perspective_managers) {
        if (mgr->getStructureGid() == structure_gid)
            dependent_cameras.push_back(mgr->getEntityName());
    }
    for (auto& [key, mgr] : _kernel_camera_stereo_managers) {
        if (mgr->getStructureGid() == structure_gid)
            dependent_cameras.push_back(mgr->getEntityName());
    }
    for (auto& [key, mgr] : _kernel_ray_sensor_managers) {
        if (mgr->getStructureGid() == structure_gid)
            dependent_cameras.push_back(mgr->getEntityName());
    }
    for (auto& [key, mgr] : _kernel_intersect_region_managers) {
        if (mgr->getStructureGid() == structure_gid)
            dependent_records.push_back(mgr->getRecordName());
    }

    RS_LOG(
        _logger,
        warn,
        "Purging structure name: {}, gid: {}, dependent signals: [{}], cameras: [{}], records: "
        "[{}]",
        name,
        structure_gid,
        join(", ", dependent_signals),
        join(", ", dependent_cameras),
        join(", ", dependent_records)
    );

    // Tear down the dependents, then the structure itself. A purge runs on the executor thread,
    // where a throw would end the process, and the dependents were gathered a moment ago, so one
    // that refuses is logged on its own and the rest still go. A refusal is raised before the
    // kernel context is touched, so a zone left entered is instead a corrupted context, which ends
    // the world.
    for (auto& signal_name : dependent_signals) {
        try {
            _removeSignal(signal_name, staging);
            RS_LOG(_logger, warn, "Removed signal: {}", signal_name);
        } catch (const std::exception& error) {
            if (isInKernelDataCriticalZone()) {
                _terminateOnBrokenKernelData();
                return name;
            }
            RS_LOG(_logger, error, "Cannot remove signal '{}': {}.", signal_name, error.what());
        }
    }
    for (auto& camera_name : dependent_cameras) {
        try {
            _removeEntity(camera_name, staging);
            RS_LOG(_logger, warn, "Removed camera: {}", camera_name);
        } catch (const std::exception& error) {
            if (isInKernelDataCriticalZone()) {
                _terminateOnBrokenKernelData();
                return name;
            }
            RS_LOG(_logger, error, "Cannot remove camera '{}': {}.", camera_name, error.what());
        }
    }
    for (auto& record_name : dependent_records) {
        try {
            _removeRecord(record_name, staging);
            RS_LOG(_logger, warn, "Removed record: {}", record_name);
        } catch (const std::exception& error) {
            if (isInKernelDataCriticalZone()) {
                _terminateOnBrokenKernelData();
                return name;
            }
            RS_LOG(_logger, error, "Cannot remove record '{}': {}.", record_name, error.what());
        }
    }
    try {
        _removeEntity(name, staging);
        RS_LOG(_logger, warn, "Removed structure: {}", name);
    } catch (const std::exception& error) {
        if (isInKernelDataCriticalZone()) {
            _terminateOnBrokenKernelData();
            return name;
        }
        RS_LOG(_logger, error, "Cannot remove structure '{}': {}.", name, error.what());
    }

    // Flush the pending changes to the kernel data.
    try {
        _flushTransaction(staging);
    } catch (const std::exception& error) {
        if (isInKernelDataCriticalZone()) {
            _terminateOnBrokenKernelData();
            return name;
        }
        RS_LOG(_logger, error, "Cannot flush the purge of '{}': {}.", name, error.what());
    }

    return name;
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

/*****************************************************************
 * Handle APIs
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

void RS_KernelManager::pauseKernel() {
    if (kernel.isTerminated()) return;
    RS_KernelManagerCriticalDataAccessGuard guard(this);
    markKernelModified();
    kernel.pause();
    RS_LOG(_logger, debug, "Pause kernel.");
}

void RS_KernelManager::resumeKernel() {
    if (kernel.isTerminated()) return;
    RS_KernelManagerCriticalDataAccessGuard guard(this);
    markKernelModified();
    kernel.resume();
    RS_LOG(_logger, debug, "Resume kernel.");
}

void RS_KernelManager::terminateKernel() {
    if (kernel.isTerminated()) return;

    // Terminating takes effect at once rather than in queue order, since freeKernel refuses a live
    // kernel and the commit thread leaves on the flag.
    {
        RS_KernelManagerCommandExecutionGuard guard(this);
        _terminateKernel();
    }

    // The commit thread waits on the queue or on a decision, so it is woken to see the flag, close
    // the queues and report every transaction still waiting on a world that is gone.
    _transaction_queue_cv.notify_one();
    _transaction_decision_cv.notify_one();
}

void RS_KernelManager::submitTransaction(RS_WorldTransaction transaction) {
    RS_WorldTransactionReport refused;
    {
        lock_guard lock(_transaction_queue_mutex);
        // The commit thread has left, so nothing would ever run this one or report it. The check
        // shares the queue's lock with the closing, so a transaction cannot land after the sweep.
        if (!_is_transaction_queue_closed) {
            _transaction_queue.push(std::move(transaction));
            _transaction_queue_cv.notify_one();
            return;
        }
        refused.id = transaction.id;
        refused.reports.resize(transaction.commands.size());
        for (auto& report : refused.reports) report.reason = "world has terminated";
    }
    _pushTransactionReport(std::move(refused));
}

bool RS_KernelManager::takeTransactionReport(RS_WorldTransactionReport& report) {
    unique_lock lock(_report_queue_mutex);
    _report_queue_cv.wait(lock, [this]() {
        return !_report_queue.empty() || _is_report_queue_closed;
    });
    if (_report_queue.empty()) return false;
    report = std::move(_report_queue.front());
    _report_queue.pop();
    return true;
}

void RS_KernelManager::commitTransaction(RBigIndex id) {
    {
        lock_guard lock(_transaction_decision_mutex);
        _decided_transaction_id = id;
        _transaction_decision = RSE_WORLD_TRANSACTION_DECISION_COMMIT;
    }
    _transaction_decision_cv.notify_one();
}

void RS_KernelManager::rollbackTransaction(RBigIndex id) {
    {
        lock_guard lock(_transaction_decision_mutex);
        _decided_transaction_id = id;
        _transaction_decision = RSE_WORLD_TRANSACTION_DECISION_ROLLBACK;
    }
    _transaction_decision_cv.notify_one();
}

void RS_KernelManager::closeTransactions() {
    _closeTransactionQueue();
    _closeReportQueue();
}

const RSC_Simulation& RS_KernelManager::getSimulationRSC() const { return _simulation_rsc; }

RSC_ResourceVariant RS_KernelManager::findResource(const std::string& name) {
    RS_KernelManagerCommandExecutionGuard guard(this);
    auto cfg = _kernel_texture_manager.findTextureRSC(name);
    return cfg.visit([](auto& c) { return RSC_ResourceVariant(c); });
}

RIndex RS_KernelManager::findResourceGID(const std::string& name) {
    RS_KernelManagerCommandExecutionGuard guard(this);
    if (auto it = _resource_gids.find(name); it != _resource_gids.end()) return it->second;
    return RS_NULL_INDEX;
}

std::string RS_KernelManager::findResourceName(RIndex gid) {
    RS_KernelManagerCommandExecutionGuard guard(this);
    for (const auto& [name, one] : _resource_gids) {
        if (one == gid) return name;
    }
    return "";
}

RSC_EssenceVariant RS_KernelManager::findEssence(const std::string& name) {
    RS_KernelManagerCommandExecutionGuard guard(this);
    // Materials and their unary and pair properties are the essences materialised on the kernel;
    // the material manager owns the name->data lookup for each.
    if (const auto* mat = _kernel_material_manager.getMaterialRSCByName(name)) {
        return RSC_EssenceVariant(*mat);
    }
    if (const auto* unary = _kernel_material_manager.getMaterialUnaryPropertyRSCByName(name)) {
        return unary->visit([](const auto& p) { return RSC_EssenceVariant(p); });
    }
    if (const auto* pair = _kernel_material_manager.getMaterialPairPropertyRSCByName(name)) {
        return pair->visit([](const auto& p) { return RSC_EssenceVariant(p); });
    }
    RS_THROW(RS_NotFoundException("Essence '{}' not found", name));
}

RIndex RS_KernelManager::findEssenceGID(const std::string& name) {
    RS_KernelManagerCommandExecutionGuard guard(this);
    if (auto it = _essence_gids.find(name); it != _essence_gids.end()) return it->second;
    return RS_NULL_INDEX;
}

std::string RS_KernelManager::findEssenceName(RIndex gid) {
    RS_KernelManagerCommandExecutionGuard guard(this);
    for (const auto& [name, one] : _essence_gids) {
        if (one == gid) return name;
    }
    return "";
}

bool RS_KernelManager::isEntityFrozen(const std::string& name) {
    RS_KernelManagerCommandExecutionGuard guard(this);
    if (auto it = _kernel_structure_voxel_managers.find(name);
        it != _kernel_structure_voxel_managers.end())
        return it->second->isFrozen();
    if (auto it = _kernel_camera_perspective_managers.find(name);
        it != _kernel_camera_perspective_managers.end())
        return it->second->isFrozen();
    if (auto it = _kernel_camera_stereo_managers.find(name);
        it != _kernel_camera_stereo_managers.end())
        return it->second->isFrozen();
    if (auto it = _kernel_ray_sensor_managers.find(name); it != _kernel_ray_sensor_managers.end())
        return it->second->isFrozen();
    if (_kernel_floor_manager) {
        bool matched = false;
        _kernel_floor_manager->getRSC().visit([&](auto& c) {
            if (c.name == name) matched = true;
        });
        if (matched) return _kernel_floor_manager->isFrozen();
    }
    if (_kernel_cosmic_background_manager) {
        bool matched = false;
        _kernel_cosmic_background_manager->getRSC().visit([&](auto& c) {
            if (c.name == name) matched = true;
        });
        if (matched) return _kernel_cosmic_background_manager->isFrozen();
    }
    RS_THROW(RS_NotFoundException("Entity '{}' not found", name));
}

RSC_EntityVariant RS_KernelManager::findEntity(const std::string& name) {
    RS_KernelManagerCommandExecutionGuard guard(this);
    if (auto it = _kernel_structure_voxel_managers.find(name);
        it != _kernel_structure_voxel_managers.end())
        return it->second->getRSC().visit([](auto& c) { return RSC_EntityVariant(c); });
    if (auto it = _kernel_camera_perspective_managers.find(name);
        it != _kernel_camera_perspective_managers.end()) {
        return it->second->getRSC().visit([](auto& c) { return RSC_EntityVariant(c); });
    }
    if (auto it = _kernel_camera_stereo_managers.find(name);
        it != _kernel_camera_stereo_managers.end()) {
        return it->second->getRSC().visit([](auto& c) { return RSC_EntityVariant(c); });
    }
    if (auto it = _kernel_ray_sensor_managers.find(name); it != _kernel_ray_sensor_managers.end()) {
        return it->second->getRSC().visit([](auto& c) { return RSC_EntityVariant(c); });
    }
    if (_kernel_floor_manager) {
        RSC_EntityVariant result;
        bool found = false;
        _kernel_floor_manager->getRSC().visit([&](auto& c) {
            if (c.name == name) {
                result = RSC_EntityVariant(c);
                found = true;
            }
        });
        if (found) return result;
    }
    if (_kernel_cosmic_background_manager) {
        RSC_EntityVariant result;
        bool found = false;
        _kernel_cosmic_background_manager->getRSC().visit([&](auto& c) {
            if (c.name == name) {
                result = RSC_EntityVariant(c);
                found = true;
            }
        });
        if (found) return result;
    }
    RS_THROW(RS_NotFoundException("Entity '{}' not found", name));
}

RIndex RS_KernelManager::findEntityGID(const std::string& name) {
    RS_KernelManagerCommandExecutionGuard guard(this);
    if (_kernel_floor_manager) {
        bool matched = false;
        _kernel_floor_manager->getRSC().visit([&](auto& c) {
            if (c.name == name) matched = true;
        });
        if (matched) return RS_WORLD_RSC_FLOOR_GID;
    }
    if (_kernel_cosmic_background_manager) {
        bool matched = false;
        _kernel_cosmic_background_manager->getRSC().visit([&](auto& c) {
            if (c.name == name) matched = true;
        });
        if (matched) return RS_WORLD_RSC_COSMIC_BACKGROUND_GID;
    }
    if (auto it = _entity_gids.find(name); it != _entity_gids.end()) return it->second;
    return RS_NULL_INDEX;
}

std::string RS_KernelManager::findEntityName(RIndex gid) {
    RS_KernelManagerCommandExecutionGuard guard(this);
    if (gid == RS_WORLD_RSC_FLOOR_GID && _kernel_floor_manager) {
        std::string name;
        _kernel_floor_manager->getRSC().visit([&](auto& c) { name = c.name; });
        return name;
    }
    if (gid == RS_WORLD_RSC_COSMIC_BACKGROUND_GID && _kernel_cosmic_background_manager) {
        std::string name;
        _kernel_cosmic_background_manager->getRSC().visit([&](auto& c) { name = c.name; });
        return name;
    }
    if (auto it = _entity_names.find(gid); it != _entity_names.end()) {
        return it->second;
    }
    return "";
}

RSC_RecordVariant RS_KernelManager::findRecord(const std::string& name) {
    RS_KernelManagerCommandExecutionGuard guard(this);
    for (auto& [_, rm] : _kernel_intersect_region_managers) {
        if (rm->getRecordName() == name) {
            return rm->getRSC().visit([](auto& c) { return RSC_RecordVariant(c); });
        }
    }
    RS_THROW(RS_NotFoundException("Record '{}' not found", name));
}

RIndex RS_KernelManager::findRecordGID(const std::string& name) {
    RS_KernelManagerCommandExecutionGuard guard(this);
    if (auto it = _record_gids.find(name); it != _record_gids.end()) return it->second;
    return RS_NULL_INDEX;
}

std::string RS_KernelManager::findRecordName(RIndex gid) {
    RS_KernelManagerCommandExecutionGuard guard(this);
    for (const auto& [name, one] : _record_gids) {
        if (one == gid) return name;
    }
    return "";
}

RSC_SignalVariant RS_KernelManager::findSignal(const std::string& name) {
    RS_KernelManagerCommandExecutionGuard guard(this);
    for (auto& [_, fm] : _kernel_force_managers) {
        if (fm->getSignalName() == name) {
            return RSC_SignalVariant(fm->getRSC().as<RSC_Force>());
        }
    }
    for (auto& [_, tm] : _kernel_torque_managers) {
        if (tm->getSignalName() == name) {
            return RSC_SignalVariant(tm->getRSC().as<RSC_Torque>());
        }
    }
    for (auto& [_, xm] : _kernel_transform_managers) {
        if (xm->getSignalName() == name) {
            return RSC_SignalVariant(xm->getRSC().as<RSC_Transform>());
        }
    }
    RS_THROW(RS_NotFoundException("Signal '{}' not found", name));
}

RIndex RS_KernelManager::findSignalGID(const std::string& name) {
    RS_KernelManagerCommandExecutionGuard guard(this);
    if (auto it = _signal_gids.find(name); it != _signal_gids.end()) return it->second;
    return RS_NULL_INDEX;
}

std::string RS_KernelManager::findSignalName(RIndex gid) {
    RS_KernelManagerCommandExecutionGuard guard(this);
    for (const auto& [name, one] : _signal_gids) {
        if (one == gid) return name;
    }
    return "";
}

RSC_World RS_KernelManager::getWorld() {
    if (kernel.isTerminated()) return {};
    RS_KernelManagerCommandExecutionGuard guard(this);

    RSC_World world;
    world.simulation = _simulation_rsc;

    // Entities
    for (auto& [_, sm] : _kernel_structure_voxel_managers) {
        sm->getRSC().visit([&](auto& c) { world.entities.emplace_back(c); });
    }
    for (auto& [_, cm] : _kernel_camera_perspective_managers) {
        cm->getRSC().visit([&](auto& c) { world.entities.emplace_back(c); });
    }
    for (auto& [_, cm] : _kernel_camera_stereo_managers) {
        cm->getRSC().visit([&](auto& c) { world.entities.emplace_back(c); });
    }
    for (auto& [_, sm] : _kernel_ray_sensor_managers) {
        sm->getRSC().visit([&](auto& c) { world.entities.emplace_back(c); });
    }
    if (_kernel_floor_manager) {
        _kernel_floor_manager->getRSC().visit([&](auto& c) { world.entities.emplace_back(c); });
    }
    if (_kernel_cosmic_background_manager) {
        _kernel_cosmic_background_manager->getRSC().visit([&](auto& c) {
            world.entities.emplace_back(c);
        });
    }

    // Essences (materials + unary properties + pair properties).
    for (auto& m : _kernel_material_manager.getMaterialRSCs()) {
        world.essences.emplace_back(m);
    }
    for (auto& p : _kernel_material_manager.getMaterialUnaryPropertyRSCs()) {
        p.visit([&](auto& c) { world.essences.emplace_back(c); });
    }
    for (auto& p : _kernel_material_manager.getMaterialPairPropertyRSCs()) {
        p.visit([&](auto& c) { world.essences.emplace_back(c); });
    }

    // Resources (textures).
    for (auto& r : _kernel_texture_manager.getTextureRSCs()) {
        r.visit([&](auto& c) { world.resources.emplace_back(c); });
    }

    // Signals (free-standing force / torque). Controllers and recorders live on
    // RS_World and are merged in by the handle's getWorld().
    for (auto& [_, fm] : _kernel_force_managers) {
        world.signals.emplace_back(fm->getRSC().as<RSC_Force>());
    }
    for (auto& [_, tm] : _kernel_torque_managers) {
        world.signals.emplace_back(tm->getRSC().as<RSC_Torque>());
    }
    for (auto& [_, xm] : _kernel_transform_managers) {
        world.signals.emplace_back(xm->getRSC().as<RSC_Transform>());
    }

    return world;
}

RS_WorldCharacterizationNames RS_KernelManager::getWorldCharacterizationNames() {
    if (kernel.isTerminated()) return {};
    RS_KernelManagerCommandExecutionGuard guard(this);

    RS_WorldCharacterizationNames characterization_names;
    characterization_names.resources.reserve(_resource_gids.size());
    for (const auto& [name, _] : _resource_gids) characterization_names.resources.push_back(name);
    characterization_names.essences.reserve(_essence_gids.size());
    for (const auto& [name, _] : _essence_gids) characterization_names.essences.push_back(name);
    // Note, the floor and the cosmic background hold a reserved gid and are not in the table.
    characterization_names.entities.reserve(_entity_gids.size());
    for (const auto& [name, _] : _entity_gids) characterization_names.entities.push_back(name);
    if (_kernel_floor_manager) {
        _kernel_floor_manager->getRSC().visit([&](auto& c) {
            characterization_names.entities.push_back(c.name);
        });
    }
    if (_kernel_cosmic_background_manager) {
        _kernel_cosmic_background_manager->getRSC().visit([&](auto& c) {
            characterization_names.entities.push_back(c.name);
        });
    }
    characterization_names.records.reserve(_record_gids.size());
    for (const auto& [name, _] : _record_gids) characterization_names.records.push_back(name);
    characterization_names.signals.reserve(_signal_gids.size());
    for (const auto& [name, _] : _signal_gids) characterization_names.signals.push_back(name);
    return characterization_names;
}

/****************************************************************
 * Data manager APIs
 ****************************************************************/
RS_MemoryProvider* RS_KernelManager::getHostProvider() const { return _host_provider; }

RS_MemoryProvider* RS_KernelManager::getDeviceProvider() const { return _device_provider; }

shared_ptr<logging::logger> RS_KernelManager::getLogger() const { return _logger; }

std::shared_ptr<RS_ThreadPool> RS_KernelManager::getThreadPool() const { return _thread_pool; }

RSize RS_KernelManager::getKernelRecordBufferFrameNum() const {
    return _kernel_record_buffer_frame_num;
}

RIndex RS_KernelManager::getEntityCounter() const { return _entity_counter; }
RIndex RS_KernelManager::getEssenceCounter() const { return _essence_counter; }
RIndex RS_KernelManager::getResourceCounter() const { return _resource_counter; }
RIndex RS_KernelManager::getRecordCounter() const { return _record_counter; }
RIndex RS_KernelManager::getSignalCounter() const { return _signal_counter; }

RIndex RS_KernelManager::registerEntity(const string& name) {
    RIndex gid = _registerByName(_entity_gids, _entity_counter, name, "entity");
    _entity_names.emplace(gid, name);
    return gid;
}
RIndex RS_KernelManager::registerEssence(const string& name) {
    return _registerByName(_essence_gids, _essence_counter, name, "essence");
}
RIndex RS_KernelManager::registerResource(const string& name) {
    return _registerByName(_resource_gids, _resource_counter, name, "resource");
}
RIndex RS_KernelManager::registerRecord(const string& name) {
    return _registerByName(_record_gids, _record_counter, name, "record");
}
RIndex RS_KernelManager::registerSignal(const string& name) {
    return _registerByName(_signal_gids, _signal_counter, name, "signal");
}

void RS_KernelManager::deregisterEntity(const string& name) {
    if (auto it = _entity_gids.find(name); it != _entity_gids.end())
        _entity_names.erase(it->second);
    _deregisterByName(_entity_gids, name, "entity");
}
void RS_KernelManager::deregisterEssence(const string& name) {
    _deregisterByName(_essence_gids, name, "essence");
}
void RS_KernelManager::deregisterResource(const string& name) {
    _deregisterByName(_resource_gids, name, "resource");
}
void RS_KernelManager::deregisterRecord(const string& name) {
    _deregisterByName(_record_gids, name, "record");
}
void RS_KernelManager::deregisterSignal(const string& name) {
    _deregisterByName(_signal_gids, name, "signal");
}

void RS_KernelManager::restoreEntity(const string& name, RIndex gid) {
    _restoreByName(_entity_gids, name, gid, "entity");
    _entity_names.emplace(gid, name);
}
void RS_KernelManager::restoreEssence(const string& name, RIndex gid) {
    _restoreByName(_essence_gids, name, gid, "essence");
}
void RS_KernelManager::restoreResource(const string& name, RIndex gid) {
    _restoreByName(_resource_gids, name, gid, "resource");
}
void RS_KernelManager::restoreRecord(const string& name, RIndex gid) {
    _restoreByName(_record_gids, name, gid, "record");
}
void RS_KernelManager::restoreSignal(const string& name, RIndex gid) {
    _restoreByName(_signal_gids, name, gid, "signal");
}

// Kernel data managers — singletons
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

// Kernel data managers — name-keyed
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

unordered_map<string, unique_ptr<RS_KernelForceManager>>& RS_KernelManager::getKernelForceManagers(
) {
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
    _kernel_data_mutex.lock();
    _kernel_data_critical_zone_depth += 1;
    // Sync to make sure all operations in memory provider stream are finished.
    if (_kernel_data_critical_zone_depth == 1) _device_provider->sync();
}

void RS_KernelManager::exitKernelDataCriticalZone() {
    _kernel_data_critical_zone_depth -= 1;
    _kernel_data_mutex.unlock();
}

void RS_KernelManager::_kernelCommitThreadFunc() {
    while (!is_kernel_inited.load(std::memory_order_acquire)) std::this_thread::yield();
    RS_LOG(_logger, debug, "Kernel manager commit thread running.");
    while (true) {
        unique_lock lock(_transaction_queue_mutex);
        _transaction_queue_cv.wait(lock, [this]() {
            return !_transaction_queue.empty() || kernel.isTerminated();
        });

        if (kernel.isTerminated()) {
            // Termination case 1: synchronized termination
            RS_LOG(_logger, debug, "Kernel manager commit thread entering termination.");
            lock.unlock();
            _closeTransactionQueue();
            _closeReportQueue();
            RS_LOG(_logger, debug, "Kernel manager commit thread terminated.");
            break;
        }

        RS_WorldTransaction transaction = std::move(_transaction_queue.front());
        _transaction_queue.pop();
        lock.unlock();

        _runTransaction(transaction);
    }
}

void RS_KernelManager::_runTransaction(const RS_WorldTransaction& transaction) {
    RS_LOG(
        _logger,
        debug,
        "Kernel manager commit thread fetched transaction {} with {} commands, entering execution "
        "barrier.",
        transaction.id,
        transaction.commands.size()
    );

    // Raise the execution depth for the whole transaction: every build and the flush. Finders and
    // the callback wait on it, so none of them runs while a transaction executes.
    CommandExecutionScope execution_scope(this);

    // Reset before dispatch; a sub-manager that enters a kernel-data critical zone and throws
    // before exiting leaves this nonzero, marking an unrecoverable failure.
    _kernel_data_critical_zone_depth = 0;

    StagingTransaction staging;
    RS_WorldTransactionReport report;
    report.id = transaction.id;
    report.reports.resize(transaction.commands.size());
    bool is_failed = false;

    for (RSize i = 0; i < transaction.commands.size(); ++i) {
        if (is_failed) {
            report.reports[i].reason = "aborted because of previous unsuccessful command";
            continue;
        }
        try {
            report.reports[i] = _runCommand(transaction.commands[i], staging);
        } catch (const std::exception& e) {
            RS_LOG(
                _logger,
                error,
                "While executing command {} of transaction {}: {}.",
                enumToString(transaction.commands[i].type),
                transaction.id,
                e.what()
            );
            if (_message_sink) _message_sink(RSE_WORLD_MESSAGE_ERROR, e.what());
            report.reports[i].reason = e.what();
            is_failed = true;
            // A failure before the kernel-data critical zone is a recoverable characterization
            // error. A failure inside it leaves the context corrupted, so the world ends here
            // and freeKernel does the coarse teardown.
            if (isInKernelDataCriticalZone()) {
                _terminateOnBrokenKernelData();
                return;
            }
        }
    }

    // A prepared transaction is reported and held, scope and all, until the supervisor decides.
    report.is_prepared = !is_failed;
    _pushTransactionReport(std::move(report));
    bool is_committed = false;
    if (!is_failed) {
        is_committed =
            _waitForTransactionDecision(transaction.id) == RSE_WORLD_TRANSACTION_DECISION_COMMIT;
    }

    try {
        if (is_committed) {
            _flushTransaction(staging);
        } else {
            _rollbackTransaction(staging);
        }
    } catch (const std::exception& e) {
        // A flush or a rollback touches the context, so a throw here is a corrupted context.
        RS_LOG(_logger, error, "While landing transaction {}: {}.", transaction.id, e.what());
        _terminateOnBrokenKernelData();
        return;
    }
    RS_LOG(
        _logger,
        debug,
        "Kernel manager commit thread {} transaction {}.",
        is_committed ? "committed" : "rolled back",
        transaction.id
    );
}

RSE_WorldTransactionDecision RS_KernelManager::_waitForTransactionDecision(RBigIndex id) {
    unique_lock lock(_transaction_decision_mutex);
    _transaction_decision_cv.wait(lock, [this, id]() {
        return (_decided_transaction_id == id &&
                _transaction_decision != RSE_WORLD_TRANSACTION_DECISION_NONE) ||
               kernel.isTerminated();
    });
    RSE_WorldTransactionDecision decision = _decided_transaction_id == id
                                                ? _transaction_decision
                                                : RSE_WORLD_TRANSACTION_DECISION_ROLLBACK;
    _decided_transaction_id = RS_NULL_BIG_INDEX;
    _transaction_decision = RSE_WORLD_TRANSACTION_DECISION_NONE;
    return decision;
}

void RS_KernelManager::_pushTransactionReport(RS_WorldTransactionReport report) {
    {
        lock_guard lock(_report_queue_mutex);
        _report_queue.push(std::move(report));
    }
    _report_queue_cv.notify_all();
}

void RS_KernelManager::_closeTransactionQueue() {
    std::queue<RS_WorldTransaction> queued;
    {
        lock_guard lock(_transaction_queue_mutex);
        _is_transaction_queue_closed = true;
        queued.swap(_transaction_queue);
    }

    // Report every transaction still waiting as rolled back, so nothing waits on a world that is
    // gone.
    while (!queued.empty()) {
        RS_WorldTransactionReport report;
        report.id = queued.front().id;
        report.reports.resize(queued.front().commands.size());
        for (auto& one : report.reports) one.reason = "world has terminated";
        _pushTransactionReport(std::move(report));
        queued.pop();
    }
}

void RS_KernelManager::_closeReportQueue() {
    {
        lock_guard lock(_report_queue_mutex);
        _is_report_queue_closed = true;
    }
    _report_queue_cv.notify_all();
}

void RS_KernelManager::_terminateOnBrokenKernelData() {
    RS_LOG(_logger, error, "Critical failure in modifying kernel data, terminating.");
    if (_message_sink) {
        _message_sink(
            RSE_WORLD_MESSAGE_ERROR, "Critical failure in modifying kernel data, terminating"
        );
    }

    // The kernel is marked terminated before the zone is left, so no thread takes the data mutex
    // and reads the corrupted context in the gap.
    kernel.terminate();
    while (isInKernelDataCriticalZone()) exitKernelDataCriticalZone();
    _closeTransactionQueue();
    _closeReportQueue();
}

void RS_KernelManager::_acquireCommandExecution() {
    std::unique_lock lock(_command_execution_mutex);
    if (_command_execution_depth == 0) {
        _command_execution_cv.wait(lock, [this]() { return _command_pause_count == 0; });
    }
    ++_command_execution_depth;
}

void RS_KernelManager::_releaseCommandExecution() {
    std::unique_lock lock(_command_execution_mutex);
    if (--_command_execution_depth == 0) _command_execution_cv.notify_all();
}

RIndex RS_KernelManager::_registerByName(
    std::unordered_map<std::string, RIndex>& map,
    RIndex& counter,
    const std::string& name,
    const char* kind
) {
    auto [it, inserted] = map.emplace(name, counter);
    if (!inserted) {
        RS_THROW(RS_InvalidCharacterizationException(
            "Duplicate {} name '{}' (already registered with gid {})", kind, name, it->second
        ));
    }
    return counter++;
}

void RS_KernelManager::_deregisterByName(
    std::unordered_map<std::string, RIndex>& map,
    const std::string& name,
    const char* kind
) {
    auto it = map.find(name);
    if (it == map.end()) {
        RS_LOG(_logger, error, "Cannot deregister {} '{}': not registered.", kind, name);
        return;
    }
    map.erase(it);
}

void RS_KernelManager::_restoreByName(
    std::unordered_map<std::string, RIndex>& map,
    const std::string& name,
    RIndex gid,
    const char* kind
) {
    auto [it, inserted] = map.emplace(name, gid);
    if (!inserted) {
        RS_THROW(RS_InvalidCharacterizationException(
            "Duplicate {} name '{}' (already registered with gid {})", kind, name, it->second
        ));
    }
}

void RS_KernelManager::_terminateKernel() {
    if (is_kernel_inited.load(std::memory_order_acquire)) {
        RS_KernelManagerCriticalDataAccessGuard guard(this);
        markKernelModified();
        kernel.terminate();
    } else {
        // The kernel initialization is not completed, just mark it as terminated
        kernel.terminate();
    }
    RS_LOG(_logger, debug, "Terminate kernel.");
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
            return _addResource(command.argument.as<RSC_ResourceVariant>(), staging);
        case RSE_WORLD_COMMAND_UPDATE_RESOURCE: {
            auto& p = command.argument.as<std::pair<std::string, RSC_ResourceVariant>>();
            return _updateResource(p.first, p.second, staging);
        }
        case RSE_WORLD_COMMAND_REMOVE_RESOURCE:
            return _removeResource(command.argument.as<std::string>(), staging);
        case RSE_WORLD_COMMAND_ADD_ESSENCE:
            return _addEssence(command.argument.as<RSC_EssenceVariant>(), staging);
        case RSE_WORLD_COMMAND_UPDATE_ESSENCE: {
            auto& p = command.argument.as<std::pair<std::string, RSC_EssenceVariant>>();
            return _updateEssence(p.first, p.second, staging);
        }
        case RSE_WORLD_COMMAND_REMOVE_ESSENCE:
            return _removeEssence(command.argument.as<std::string>(), staging);
        case RSE_WORLD_COMMAND_ADD_ENTITY:
            return _addEntity(command.argument.as<RSC_EntityVariant>(), staging);
        case RSE_WORLD_COMMAND_REMOVE_ENTITY:
            return _removeEntity(command.argument.as<std::string>(), staging);
        case RSE_WORLD_COMMAND_FREEZE_ENTITY:
            return _freezeEntity(command.argument.as<std::string>(), staging);
        case RSE_WORLD_COMMAND_UNFREEZE_ENTITY:
            return _unfreezeEntity(command.argument.as<std::string>(), staging);
        case RSE_WORLD_COMMAND_ADD_RECORD:
            return _addRecord(command.argument.as<RSC_RecordVariant>(), staging);
        case RSE_WORLD_COMMAND_REMOVE_RECORD:
            return _removeRecord(command.argument.as<std::string>(), staging);
        case RSE_WORLD_COMMAND_ADD_SIGNAL:
            return _addSignal(command.argument.as<RSC_SignalVariant>(), staging);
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
    RS_KernelManagerCriticalDataAccessGuard guard(this);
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
RS_WorldCommandReport
RS_KernelManager::_addResource(const RSC_ResourceVariant& resource, StagingTransaction& staging) {
    std::string name;
    resource.visit([&](auto& r) {
        using T = std::decay_t<decltype(r)>;
        name = r.name;
        if constexpr (std::is_same_v<T, RSC_TextureConstant> || std::is_same_v<T, RSC_TextureGrid>) {
            _kernel_texture_manager.addTexture(RS_KernelTextureManager::SupportedRSC(r));
        }
    });
    RIndex gid = RS_NULL_INDEX;
    if (auto it = _resource_gids.find(name); it != _resource_gids.end()) gid = it->second;
    RS_WorldCommandReport report;
    report.is_success = true;
    report.rsc_name = {RSE_WORLD_RSC_RESOURCE, name};
    report.gid = gid;
    return report;
}

RS_WorldCommandReport RS_KernelManager::_updateResource(
    const std::string& name,
    const RSC_ResourceVariant& resource,
    StagingTransaction& staging
) {
    _removeResource(name, staging);
    return _addResource(resource, staging);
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
RS_WorldCommandReport
RS_KernelManager::_addEssence(const RSC_EssenceVariant& essence, StagingTransaction& staging) {
    std::string name;
    essence.visit([&](auto& c) {
        using T = std::decay_t<decltype(c)>;
        name = c.name;
        if constexpr (std::is_same_v<T, RSC_Material>) {
            _kernel_material_manager.addMaterial(c);
        } else if constexpr (std::is_same_v<T, RSC_MaterialPairPropertyCoulombFriction> || std::is_same_v<T, RSC_MaterialPairPropertyRestitution>) {
            _kernel_material_manager.addMaterialProperty(
                RS_KernelMaterialManager::PairPropertyVariant(c)
            );
        } else {
            _kernel_material_manager.addMaterialProperty(
                RS_KernelMaterialManager::UnaryPropertyVariant(c)
            );
        }
    });
    RIndex gid = RS_NULL_INDEX;
    if (auto it = _essence_gids.find(name); it != _essence_gids.end()) gid = it->second;
    RS_WorldCommandReport report;
    report.is_success = true;
    report.rsc_name = {RSE_WORLD_RSC_ESSENCE, name};
    report.gid = gid;
    return report;
}

RS_WorldCommandReport RS_KernelManager::_updateEssence(
    const std::string& name,
    const RSC_EssenceVariant& essence,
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
    return _addEssence(essence, staging);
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
RS_WorldCommandReport
RS_KernelManager::_addEntity(const RSC_EntityVariant& entity, StagingTransaction& staging) {
    std::string name;
    entity.visit([&](auto& c) {
        using T = std::decay_t<decltype(c)>;
        name = c.name;
        if constexpr (std::is_same_v<T, RSC_StructureVoxel>) {
            auto mgr = std::make_unique<RS_KernelStructureVoxelManager>(this, c);
            _kernel_structure_voxel_managers[c.name] = std::move(mgr);
            _is_dynamic_structure_gids_dirty = true;
            _stageCommit(
                staging,
                RSE_KERNEL_MANAGER_STRUCTURE_VOXEL,
                c.name,
                _kernel_structure_voxel_managers[c.name].get()
            );
        } else if constexpr (std::is_same_v<T, RSC_CameraPerspectiveFree> || std::is_same_v<T, RSC_CameraPerspectiveRigidBodyLinked>) {
            auto mgr = std::make_unique<RS_KernelCameraPerspectiveManager>(this, c);
            _kernel_camera_perspective_managers[c.name] = std::move(mgr);
            _stageCommit(
                staging,
                RSE_KERNEL_MANAGER_CAMERA_PERSPECTIVE,
                c.name,
                _kernel_camera_perspective_managers[c.name].get()
            );
        } else if constexpr (std::is_same_v<T, RSC_CameraStereoFree> || std::is_same_v<T, RSC_CameraStereoRigidBodyLinked>) {
            auto mgr = std::make_unique<RS_KernelCameraStereoManager>(this, c);
            _kernel_camera_stereo_managers[c.name] = std::move(mgr);
            _stageCommit(
                staging,
                RSE_KERNEL_MANAGER_CAMERA_STEREO,
                c.name,
                _kernel_camera_stereo_managers[c.name].get()
            );
        } else if constexpr (std::is_same_v<T, RSC_RaySensorFree> || std::is_same_v<T, RSC_RaySensorRigidBodyLinked>) {
            auto mgr = std::make_unique<RS_KernelRaySensorManager>(this, c);
            _kernel_ray_sensor_managers[c.name] = std::move(mgr);
            _stageCommit(
                staging,
                RSE_KERNEL_MANAGER_RAY_SENSOR,
                c.name,
                _kernel_ray_sensor_managers[c.name].get()
            );
        } else if constexpr (std::is_same_v<T, RSC_FloorFlat> || std::is_same_v<T, RSC_FloorArray>) {
            if (_kernel_floor_manager) {
                RS_THROW(RS_DuplicateException("Floor entity already exists"));
            }
            _kernel_floor_manager = std::make_unique<RS_KernelFloorManager>(this, c);
            _stageCommit(staging, RSE_KERNEL_MANAGER_FLOOR, c.name, _kernel_floor_manager.get());
        } else if constexpr (std::is_same_v<T, RSC_CosmicBackgroundUniform> || std::is_same_v<T, RSC_CosmicBackgroundGradient> || std::is_same_v<T, RSC_CosmicBackgroundHosekWilkie>) {
            if (_kernel_cosmic_background_manager) {
                RS_THROW(RS_DuplicateException("Cosmic background entity already exists"));
            }
            _kernel_cosmic_background_manager =
                std::make_unique<RS_KernelCosmicBackgroundManager>(this, c);
            _stageCommit(
                staging,
                RSE_KERNEL_MANAGER_COSMIC_BACKGROUND,
                c.name,
                _kernel_cosmic_background_manager.get()
            );
        }
    });
    RIndex gid = RS_NULL_INDEX;
    if (auto it = _entity_gids.find(name); it != _entity_gids.end()) gid = it->second;
    RS_WorldCommandReport report;
    report.is_success = true;
    report.rsc_name = {RSE_WORLD_RSC_ENTITY, name};
    report.gid = gid;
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
        _is_dynamic_structure_gids_dirty = true;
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
        bool matched = false;
        _kernel_floor_manager->getRSC().visit([&](auto& c) {
            if (c.name == name) matched = true;
        });
        if (matched) {
            _stageDecommit(staging, RSE_KERNEL_MANAGER_FLOOR, name, _kernel_floor_manager);
            return report;
        }
    }
    if (_kernel_cosmic_background_manager) {
        bool matched = false;
        _kernel_cosmic_background_manager->getRSC().visit([&](auto& c) {
            if (c.name == name) matched = true;
        });
        if (matched) {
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
RS_WorldCommandReport
RS_KernelManager::_addRecord(const RSC_RecordVariant& record, StagingTransaction& staging) {
    std::string name;
    record.visit([&](auto& r) {
        using T = std::decay_t<decltype(r)>;
        name = r.name;
        if constexpr (std::is_same_v<T, RSC_IntersectRegionCuboid> || std::is_same_v<T, RSC_IntersectRegionCuboidRigidBodyLinked> || std::is_same_v<T, RSC_IntersectRegionSphere> || std::is_same_v<T, RSC_IntersectRegionSphereRigidBodyLinked>) {
            auto mgr = std::make_unique<RS_KernelIntersectRegionManager>(
                this, RS_KernelIntersectRegionManager::SupportedRSC(r)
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
    RIndex gid = RS_NULL_INDEX;
    if (auto it = _record_gids.find(name); it != _record_gids.end()) gid = it->second;
    RS_WorldCommandReport report;
    report.is_success = true;
    report.rsc_name = {RSE_WORLD_RSC_RECORD, name};
    report.gid = gid;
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
RS_WorldCommandReport
RS_KernelManager::_addSignal(const RSC_SignalVariant& signal, StagingTransaction& staging) {
    std::string name;
    signal.visit([&](auto& s) {
        using T = std::decay_t<decltype(s)>;
        name = s.name;
        if constexpr (std::is_same_v<T, RSC_Force>) {
            auto mgr = std::make_unique<RS_KernelForceManager>(this, s);
            _kernel_force_managers[s.name] = std::move(mgr);
            _stageCommit(
                staging, RSE_KERNEL_MANAGER_FORCE, s.name, _kernel_force_managers[s.name].get()
            );
        } else if constexpr (std::is_same_v<T, RSC_Torque>) {
            auto mgr = std::make_unique<RS_KernelTorqueManager>(this, s);
            _kernel_torque_managers[s.name] = std::move(mgr);
            _stageCommit(
                staging, RSE_KERNEL_MANAGER_TORQUE, s.name, _kernel_torque_managers[s.name].get()
            );
        } else if constexpr (std::is_same_v<T, RSC_Transform>) {
            auto mgr = std::make_unique<RS_KernelTransformManager>(this, s);
            _kernel_transform_managers[s.name] = std::move(mgr);
            _stageCommit(
                staging,
                RSE_KERNEL_MANAGER_TRANSFORM,
                s.name,
                _kernel_transform_managers[s.name].get()
            );
        }
    });
    RIndex gid = RS_NULL_INDEX;
    if (auto it = _signal_gids.find(name); it != _signal_gids.end()) gid = it->second;
    RS_WorldCommandReport report;
    report.is_success = true;
    report.rsc_name = {RSE_WORLD_RSC_SIGNAL, name};
    report.gid = gid;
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
        bool is_matched = false;
        _kernel_floor_manager->getRSC().visit([&](auto& c) {
            if (c.name == name) is_matched = true;
        });
        if (is_matched) return _kernel_floor_manager.get();
    }
    if (_kernel_cosmic_background_manager) {
        bool is_matched = false;
        _kernel_cosmic_background_manager->getRSC().visit([&](auto& c) {
            if (c.name == name) is_matched = true;
        });
        if (is_matched) return _kernel_cosmic_background_manager.get();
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
        if (change.type == RSE_KERNEL_PENDING_CHANGE_DECOMMIT) change.manager->decommit();
    }
    staging.retired_managers.clear();

    // Textures and materials commit before structures and floors so their grid handles and vision
    // material slots resolve.
    _kernel_texture_manager.commit();
    _kernel_material_manager.commit();
    for (auto& change : staging.pending_changes) {
        if (change.type == RSE_KERNEL_PENDING_CHANGE_COMMIT) change.manager->commit();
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
            _is_dynamic_structure_gids_dirty = true;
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
            _is_dynamic_structure_gids_dirty = true;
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

RS_DeviceLocation RS_KernelManager::_resolveControllerDevice(
    const unordered_map<string, RS_DeviceLocation>& controller_devices,
    const string& controller_name
) {
    auto it = controller_devices.find(controller_name);
    return it != controller_devices.end() ? it->second : RS_DeviceLocation(RSE_DEVICE_TYPE_CPU, 0);
}

}  // namespace rise
