// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_KERNEL_CONTEXT_H
#define RS_KERNEL_CONTEXT_H

#include <unordered_map>
#include <vector>

#include "rise_origin/core/rs_layout.h"
#include "rise_origin/core/rs_world_record.h"
#include "rise_origin/core/rs_world_signal.h"
#include "rise_origin/device/data/rs_array_tree.h"
#include "rise_origin/device/data/rs_buffer.h"
#include "rise_origin/device/data/rs_bvh.h"
#include "rise_origin/device/data/rs_soa.h"
#include "rise_origin/device/data/rs_sov.h"
#include "rise_origin/device/data/rs_sparse.h"
#include "rise_origin/device/data/rs_vector.h"
#include "rise_origin/logic/data/rs_light_bin.h"
#include "rise_origin/logic/mesh/rs_mesh_triangle_m.h"
#include "rise_origin/logic/ray/rs_ray_sensor_m.h"
#include "rise_origin/logic/record/rs_camera_record_m.h"
#include "rise_origin/logic/record/rs_intersect_region_m.h"
#include "rise_origin/logic/record/rs_ray_sensor_record_m.h"
#include "rise_origin/logic/rigid/rs_constraint_m.h"
#include "rise_origin/logic/rigid/rs_contact_m.h"
#include "rise_origin/logic/rigid/rs_rigid_body_bound_voxel_m.h"
#include "rise_origin/logic/rigid/rs_rigid_body_m.h"
#include "rise_origin/logic/signal/rs_camera_signal_m.h"
#include "rise_origin/logic/signal/rs_force_m.h"
#include "rise_origin/logic/signal/rs_ray_sensor_signal_m.h"
#include "rise_origin/logic/signal/rs_torque_m.h"
#include "rise_origin/logic/signal/rs_transform_m.h"
#include "rise_origin/logic/soft/rs_link_m.h"
#include "rise_origin/logic/soft/rs_link_material_m.h"
#include "rise_origin/logic/soft/rs_voxel_face_normal_m.h"
#include "rise_origin/logic/soft/rs_voxel_m.h"
#include "rise_origin/logic/soft/rs_voxel_material_m.h"
#include "rise_origin/logic/vision/rs_camera_m.h"
#include "rise_origin/logic/vision/rs_vision_cosmic_background_m.h"
#include "rise_origin/logic/vision/rs_vision_floor_m.h"
#include "rise_origin/logic/vision/rs_vision_material_m.h"
#include "rise_origin/logic/vision/rs_vision_texture_m.h"
#include "rise_origin/utils/math/rs_color.h"

namespace rise {

struct RS_FloorMem {
    // Material wid for contact pair-table lookups.
    RIndex material_wid = RS_NULL_INDEX;

    // Flat floor plane height (z, meters).
    RFloat height = 0;

    // Array floor data
    RFloat x_size = 0;
    RFloat y_size = 0;
    RSize x_values = 0;  // cell count after upsampling
    RSize y_values = 0;
    RFloat inv_cell_x = 0;  // x_values / x_size, precomputed
    RFloat inv_cell_y = 0;
    bool is_x_repeat = false;
    bool is_y_repeat = false;
    RFloat height_min = 0;  // min z over heights[], for finite-z slab of array-walk repeat
    RFloat height_max = 0;  // max z over heights[], same purpose
    device::RS_DivMod<RSize> x_divmod{1};
    device::RS_DivMod<RSize> y_divmod{1};
    RSize x_wrap_offset = 0;
    RSize y_wrap_offset = 0;
    device::RS_Array<RFloat, 2> heights;  // absolute Z in meters, shape {y_values, x_values}
    device::RS_Array<RVec3f, 2> normals;  // unit normal per cell, shape {y_values, x_values}
};

struct RS_KernelContextHostData {
    // Texture context data layout
    RS_PooledLayout texture_grid_layout;

    // Structure context data layouts
    RS_PooledLayout structure_link_material_layout;
    RS_PooledLayout structure_voxel_material_layout;
    RS_PooledLayout structure_voxel_face_normal_layout;
    RS_PooledLayout structure_link_layout;
    RS_PooledLayout structure_voxel_layout;
    RS_PooledLayout structure_rigid_body_layout;
    RS_PooledLayout structure_rigid_body_bound_voxel_layout;
    RS_PooledLayout structure_constraint_joint_layout;

    RS_CompactLayout structure_constraint_joint_block_range_layout;

    // Structure signal layout
    RS_PooledLayout structure_signal_layout;

    // Structure record layouts
    RS_CompactLayout structure_record_layout;
    RS_CompactLayout structure_voxel_record_layout;
    RS_CompactLayout structure_link_record_layout;
    RS_CompactLayout structure_rigid_body_record_layout;
    // For joints, because number doesn't match between simulated elements
    // and recorded elements, need two layouts
    RS_CompactLayout structure_joint_record_layout;
    RS_CompactLayout structure_constraint_joint_record_layout;

    // Structure rigid body surface voxel to rigid body reduction layout
    RS_ReductionLayout structure_rigid_body_surface_voxel_to_rigid_body_reduction_layout;

    RS_CompactLayout camera_layout;
    RS_CompactLayout camera_info_ray_layout;
    RS_CompactLayout camera_rgb_ray_layout;
    RS_CompactLayout camera_record_layout;
    RS_CompactLayout camera_rgb_record_layout;
    RS_CompactLayout camera_depth_record_layout;
    RS_CompactLayout camera_normal_record_layout;
    RS_CompactLayout camera_motion_record_layout;
    RS_CompactLayout camera_entity_info_record_layout;
    RS_CompactLayout camera_state_record_layout;

    // Camera signal layout
    RS_PooledLayout camera_signal_layout;

    RS_PooledLayout vision_material_layout;

    // Ray sensor layouts
    RS_CompactLayout ray_sensor_layout;
    RS_CompactLayout ray_sensor_ray_layout;
    RS_CompactLayout ray_sensor_record_layout;
    RS_CompactLayout ray_sensor_hit_record_layout;
    RS_CompactLayout ray_sensor_entity_info_record_layout;
    RS_CompactLayout ray_sensor_entity_detail_record_layout;
    RS_CompactLayout ray_sensor_material_record_layout;
    RS_CompactLayout ray_sensor_normal_record_layout;
    RS_CompactLayout ray_sensor_velocity_record_layout;
    RS_CompactLayout ray_sensor_state_record_layout;

    // Ray sensor signal layout
    RS_PooledLayout ray_sensor_signal_layout;

    // Intersect region layout
    RS_CompactLayout intersect_region_record_layout;

    // Force signal layout
    RS_PooledLayout force_signal_layout;
    RS_CompactLayout force_rigid_layout;
    RS_CompactLayout force_soft_layout;

    // Torque signal layout (rigid bodies only)
    RS_PooledLayout torque_signal_layout;
    RS_CompactLayout torque_rigid_layout;

    // Transform signal layout (whole structure)
    RS_PooledLayout transform_signal_layout;
    RS_CompactLayout transform_layout;

    /// Per-structure host map of emissive voxel handles,
    /// maps structure wid -> emissive voxel handles
    std::unordered_map<RIndex, std::vector<RHandle>> structure_emissive_voxel_handles_map;
};

template <RSE_FloatType FloatMemAccuracy_>
struct RS_KernelContext {
    constexpr static RSE_FloatType FloatMemAccuracy = FloatMemAccuracy_;

    using LinkMaterialMemType = logic::RS_LinkMaterialMem<FloatMemAccuracy_>;
    using VoxelMaterialMemType = logic::RS_VoxelMaterialMem<FloatMemAccuracy_>;
    using LinkMemType = logic::RS_LinkMem<FloatMemAccuracy_>;
    using VoxelMemType = logic::RS_VoxelMem<FloatMemAccuracy_>;
    using RigidBodyMemType = logic::RS_RigidBodyMem<FloatMemAccuracy_>;
    using RigidBodyBoundVoxelMemType = logic::RS_RigidBodyBoundVoxelMem<FloatMemAccuracy_>;
    using ConstraintJointMemType = logic::RS_ConstraintJointMem<FloatMemAccuracy_>;
    using RigidContactMemType = logic::RS_RigidContactMem<FloatMemAccuracy_>;

    using CameraMemType = logic::RS_CameraMem<FloatMemAccuracy_>;
    using VisionMaterialMemType = logic::RS_VisionMaterialMem<FloatMemAccuracy_>;

    using RaySensorMemType = logic::RS_RaySensorMem<FloatMemAccuracy_>;

    // Id data: the gid behind each entity wid and each essence wid, for the records.
    device::RS_Vector<RGid> entity_gid_of_wid;
    device::RS_Vector<RGid> essence_gid_of_wid;

    // Spatial data.
    logic::RS_VoxelContactBVH static_voxel_contact_bvh;
    logic::RS_VoxelContactBVH dynamic_voxel_contact_bvh;
    logic::RS_VoxelRayBVH static_voxel_ray_bvh;
    logic::RS_VoxelRayBVH dynamic_voxel_ray_bvh;
    device::RS_BVH floor_triangle_bvh;
    logic::RS_IntersectRegionBVH intersect_region_bvh;

    // Texture data.
    device::RS_Array<logic::RS_TextureGridMem, 1> texture_grids;
    device::RS_DeviceLayout texture_grid_layout;

    // Material data.
    device::RS_Array<float, 2> material_friction_static_table;
    device::RS_Array<float, 2> material_friction_dynamic_table;
    device::RS_Array<float, 2> material_restitution_table;

    // Cosmic background data.
    logic::RS_VisionCosmicBackgroundMem cosmic_background_vision_mem;

    // Floor data.
    logic::RS_VisionFloorMem floor_vision_mem;
    RS_FloorMem floor;

    // Mesh data.
    device::RS_Array<logic::RS_MeshTriangleMem, 1> mesh_triangles;
    device::RS_DeviceLayout mesh_triangle_layout;

    // Structure data.
    device::RS_StructOfArrays<LinkMaterialMemType> structure_link_materials;
    device::RS_StructOfArrays<VoxelMaterialMemType> structure_voxel_materials;
    device::RS_StructOfArrays<logic::RS_VoxelFaceNormalMem> structure_voxel_face_normals;
    device::RS_StructOfArrays<LinkMemType> structure_links;
    device::RS_StructOfArrays<VoxelMemType> structure_voxels;
    device::RS_StructOfArrays<RigidBodyMemType> structure_rigid_bodies;
    device::RS_StructOfArrays<RigidBodyBoundVoxelMemType> structure_rigid_body_bound_voxels;
    device::RS_StructOfArrays<ConstraintJointMemType> structure_constraint_joints;

    device::RS_Vector<logic::RS_ConstraintJointBlockRange> structure_constraint_joint_block_ranges;

    device::RS_StructOfVectors<RigidContactMemType> structure_rigid_contacts;
    device::RS_StructOfVectors<RigidContactMemType> structure_rigid_sorted_contacts;
    device::RS_Vector<logic::RS_RigidContactKey> structure_rigid_contact_keys;
    device::RS_Vector<logic::RS_RigidContactKey> structure_rigid_sorted_contact_keys;
    device::RS_Vector<RIndex> structure_rigid_contact_indices;
    device::RS_Vector<RIndex> structure_rigid_sorted_contact_indices;
    device::RS_Vector<RIndex> structure_rigid_contact_flags;
    device::RS_Vector<RIndex> structure_rigid_contact_prefix_sums;
    device::RS_Vector<logic::RS_RigidManifoldDeepest> structure_rigid_manifold_deepest_in;
    device::RS_Vector<logic::RS_RigidManifoldDeepest> structure_rigid_manifold_deepest_out;
    device::RS_Vector<logic::RS_RigidManifoldFarthest> structure_rigid_manifold_farthest_in;
    device::RS_Vector<logic::RS_RigidManifoldFarthest> structure_rigid_manifold_farthest_out;

    device::RS_Vector<RHandle> structure_emissive_voxel_handles;

    device::RS_Array<RS_WorldStructureVoxelSignal, 1> structure_signals;

    device::RS_DeviceLayout structure_link_material_layout;
    device::RS_DeviceLayout structure_voxel_material_layout;
    device::RS_DeviceLayout structure_voxel_face_normal_layout;
    device::RS_DeviceLayout structure_link_layout;
    device::RS_DeviceLayout structure_voxel_layout;
    device::RS_DeviceLayout structure_rigid_body_layout;
    device::RS_DeviceLayout structure_rigid_body_bound_voxel_layout;
    device::RS_DeviceLayout structure_constraint_joint_layout;

    device::RS_DeviceLayout structure_constraint_joint_block_range_layout;

    device::RS_DeviceLayout structure_signal_layout;

    device::RS_Vector<RS_WorldStructureVoxelRecord> structure_records;
    device::RS_Vector<device::RS_DoubleBuffer> structure_recorder_buffers;
    device::RS_Vector<device::RS_DirectBuffer> structure_controller_buffers;
    device::RS_Vector<device::RS_Array<RHandle, 1>> structure_voxel_record_handles;
    device::RS_Vector<device::RS_Array<RHandle, 1>> structure_link_record_handles;
    device::RS_Vector<device::RS_Array<RHandle, 1>> structure_rigid_body_record_handles;
    device::RS_Vector<device::RS_Array<RHandle, 1>> structure_constraint_joint_record_handles;

    device::RS_DeviceLayout structure_voxel_record_layout;
    device::RS_DeviceLayout structure_link_record_layout;
    device::RS_DeviceLayout structure_rigid_body_record_layout;
    device::RS_DeviceLayout structure_joint_record_layout;
    device::RS_DeviceLayout structure_constraint_joint_record_layout;

    device::RS_DeviceLayout structure_rigid_body_surface_voxel_to_rigid_body_reduction_input_layout;
    device::RS_DeviceLayout
        structure_rigid_body_surface_voxel_to_rigid_body_reduction_output_layout;

    // Camera data.
    device::RS_Vector<CameraMemType> cameras;
    device::RS_Vector<logic::RS_CameraRecordMem> camera_records;
    device::RS_Vector<device::RS_DoubleBuffer> camera_recorder_buffers;
    device::RS_Vector<device::RS_DirectBuffer> camera_controller_buffers;
    device::RS_Vector<logic::RS_CameraRGBCanvas> camera_current_rgb_canvas;
    device::RS_Vector<logic::RS_CameraRGBCanvas> camera_next_rgb_canvas;
    /// Basic and restir shared primary aux buffers.
    device::RS_Vector<logic::RS_CameraAuxNormal> camera_aux_normal;
    device::RS_Vector<logic::RS_CameraAuxDepthZ> camera_aux_depth_z;
    device::RS_Vector<logic::RS_CameraAuxHitPosition> camera_aux_hit_position;
    device::RS_Vector<logic::RS_CameraAuxObjectKey> camera_aux_object_key;
    device::RS_Vector<logic::RS_CameraAuxRoughness> camera_aux_roughness;
    device::RS_Vector<logic::RS_CameraAuxScreenMotion> camera_aux_screen_motion;
    /// Restir only aux buffers.
    device::RS_Vector<logic::RS_CameraAuxHitPosition> camera_aux_endpoint_hit_position;
    device::RS_Vector<logic::RS_CameraAuxNormal> camera_aux_endpoint_normal;
    device::RS_Vector<logic::RS_CameraAuxObjectKey> camera_aux_endpoint_object_key;
    device::RS_Vector<logic::RS_CameraAuxAlbedo> camera_aux_endpoint_albedo;
    device::RS_Vector<logic::RS_CameraAuxRoughness> camera_aux_endpoint_roughness;
    device::RS_Vector<logic::RS_CameraAuxMetalness> camera_aux_endpoint_metalness;
    device::RS_Vector<logic::RS_CameraAuxEmissionRadiance> camera_aux_endpoint_emission_radiance;
    device::RS_Vector<logic::RS_CameraAuxMaterialType> camera_aux_endpoint_material_type;
    device::RS_Vector<logic::RS_CameraAuxScreenMotion> camera_aux_endpoint_screen_motion;
    device::RS_Vector<logic::RS_CameraAuxChainThroughput> camera_aux_chain_throughput;
    device::RS_Vector<logic::RS_CameraAuxChainTerminalType> camera_aux_chain_terminal_type;
    device::RS_Vector<logic::RS_CameraReservoirDI> camera_prev_reservoir_di;
    device::RS_Vector<logic::RS_CameraReservoirDI> camera_current_reservoir_di;
    device::RS_Vector<logic::RS_CameraReservoirGI> camera_prev_reservoir_gi;
    device::RS_Vector<logic::RS_CameraReservoirGI> camera_current_reservoir_gi;
    device::RS_Vector<logic::RS_CameraReservoirDI> camera_spatial_reservoir_di;
    device::RS_Vector<logic::RS_CameraReservoirGI> camera_spatial_reservoir_gi;
    /// SVGF prev-frame aux snapshots.
    device::RS_Vector<logic::RS_CameraPrevAuxNormal> camera_prev_aux_normal;
    device::RS_Vector<logic::RS_CameraPrevAuxDepthZ> camera_prev_aux_depth_z;
    device::RS_Vector<logic::RS_CameraPrevAuxObjectKey> camera_prev_aux_object_key;
    /// SVGF temporal history (current and ping-pong prev).
    device::RS_Vector<logic::RS_CameraDenoiserRGBHistory> camera_denoiser_rgb_history;
    device::RS_Vector<logic::RS_CameraDenoiserMomentHistory> camera_denoiser_moment_history;
    device::RS_Vector<logic::RS_CameraDenoiserHistoryLength> camera_denoiser_history_length;
    device::RS_Vector<logic::RS_CameraDenoiserRGBHistory> camera_prev_denoiser_rgb_history;
    device::RS_Vector<logic::RS_CameraDenoiserMomentHistory> camera_prev_denoiser_moment_history;
    device::RS_Vector<logic::RS_CameraDenoiserHistoryLength> camera_prev_denoiser_history_length;
    /// SVGF variance propagation (ping-pong scratch across a-trous passes).
    device::RS_Vector<logic::RS_CameraDenoiserVariance> camera_denoiser_variance;
    device::RS_Vector<logic::RS_CameraDenoiserVariance> camera_next_denoiser_variance;

    device::RS_Array<logic::RS_CameraSignalMem, 1> camera_signals;

    device::RS_DeviceLayout camera_layout;
    device::RS_DeviceLayout camera_info_ray_layout;
    device::RS_DeviceLayout camera_rgb_ray_layout;
    device::RS_DeviceLayout camera_record_layout;
    device::RS_DeviceLayout camera_rgb_record_layout;
    device::RS_DeviceLayout camera_depth_record_layout;
    device::RS_DeviceLayout camera_normal_record_layout;
    device::RS_DeviceLayout camera_motion_record_layout;
    device::RS_DeviceLayout camera_entity_info_record_layout;
    device::RS_DeviceLayout camera_state_record_layout;
    device::RS_DeviceLayout camera_signal_layout;

    // Vision data.
    device::RS_StructOfArrays<VisionMaterialMemType> vision_materials;
    device::RS_DeviceLayout vision_material_layout;

    /// Emissive voxels binned by the cell they sit in, so a shading point picks
    /// among the lights it can reach. Each light carries its voxel handle, and
    /// the sun is not binned at all. Rebuilt every step from
    /// structure_emissive_voxel_handles, since a light that moves changes cell.
    logic::RS_LightBin light_bin;

    // Ray sensor data.
    device::RS_Vector<RaySensorMemType> ray_sensors;
    device::RS_Vector<logic::RS_RaySensorRecordMem> ray_sensor_records;
    device::RS_Vector<device::RS_DoubleBuffer> ray_sensor_recorder_buffers;
    device::RS_Vector<device::RS_DirectBuffer> ray_sensor_controller_buffers;
    device::RS_Vector<device::RS_Array<RVec3rf, 1>> ray_sensor_directions;
    device::RS_Array<logic::RS_RaySensorSignalMem, 1> ray_sensor_signals;

    device::RS_DeviceLayout ray_sensor_layout;
    device::RS_DeviceLayout ray_sensor_ray_layout;
    device::RS_DeviceLayout ray_sensor_record_layout;
    device::RS_DeviceLayout ray_sensor_hit_record_layout;
    device::RS_DeviceLayout ray_sensor_entity_info_record_layout;
    device::RS_DeviceLayout ray_sensor_entity_detail_record_layout;
    device::RS_DeviceLayout ray_sensor_material_record_layout;
    device::RS_DeviceLayout ray_sensor_normal_record_layout;
    device::RS_DeviceLayout ray_sensor_velocity_record_layout;
    device::RS_DeviceLayout ray_sensor_state_record_layout;
    device::RS_DeviceLayout ray_sensor_signal_layout;

    // Intersect region data.
    device::RS_StructOfVectors<logic::RS_IntersectRegionMem> intersect_regions;
    device::RS_Vector<RSize> intersect_region_counts;
    device::RS_Vector<RSize> intersect_region_offsets;
    device::RS_Vector<logic::RS_IntersectRegionPair> intersect_region_pairs;
    device::RS_Vector<logic::RS_IntersectRegionPair> intersect_region_unique_pairs;
    device::RS_Vector<logic::RS_IntersectRegionSortKey> intersect_region_keys;
    device::RS_Vector<logic::RS_IntersectRegionSortKey> intersect_region_sorted_keys;
    device::RS_Vector<RIndex> intersect_region_indices;
    device::RS_Vector<RIndex> intersect_region_sorted_indices;
    device::RS_Vector<RIndex> intersect_region_flags;
    device::RS_Vector<RIndex> intersect_region_prefix_sums;

    // Force data.
    device::RS_Array<RS_WorldForceSignal, 1> force_signals;
    device::RS_DeviceLayout force_signal_layout;
    device::RS_Vector<logic::RS_RigidForceMem> force_rigid;
    device::RS_Vector<logic::RS_SoftForceMem> force_soft;

    // Torque data.
    device::RS_Array<RS_WorldTorqueSignal, 1> torque_signals;
    device::RS_DeviceLayout torque_signal_layout;
    device::RS_Vector<logic::RS_RigidTorqueMem> torque_rigid;

    // Transform data.
    device::RS_Array<RS_WorldTransformSignal, 1> transform_signals;
    device::RS_DeviceLayout transform_signal_layout;
    device::RS_Vector<logic::RS_TransformMem> transform_mem;

    RS_KernelContextHostData *host_data = nullptr;
};

struct RS_KernelAnyContext {
    char data[20480];
};

}  // namespace rise

#ifndef DEBUG_SOA
#define DEBUG_ARGS(method)
#else
#define DEBUG_ARGS(method) , #method ": @file " __FILE__ " @line " TOSTRING(__LINE__)
#endif

#define CTX_G(context, object, property, index)                                                \
    (context.object.template get<Pr(typename decltype(context.object)::ObjectType, property)>( \
        index DEBUG_ARGS(object_get)                                                           \
    ))

#define CTX_S(context, object, property, index, value)                                        \
    context.object.template set<Pr(typename decltype(context.object)::ObjectType, property)>( \
        index, value DEBUG_ARGS(object_get)                                                   \
    )

// See https://stackoverflow.com/questions/3046889/optional-parameters-with-c-macros
// Empty macro are placed there for safely clear replacements when argument number is
// invalid. voxel get
#define V_G_0()
#define V_G_1(property)                                                                    \
    (ctx.structure_voxels                                                                  \
         .template get<Pr(typename decltype(ctx.structure_voxels)::ObjectType, property)>( \
             voxel DEBUG_ARGS(voxel_get)                                                   \
         ))
#define V_G_2(voxel_idx, property)                                                         \
    (ctx.structure_voxels                                                                  \
         .template get<Pr(typename decltype(ctx.structure_voxels)::ObjectType, property)>( \
             voxel_idx DEBUG_ARGS(voxel_get)                                               \
         ))
#define V_G_X(x, A, B, FUNC, ...) FUNC
#define V_G(...) V_G_X(, ##__VA_ARGS__, V_G_2(__VA_ARGS__), V_G_1(__VA_ARGS__), V_G_0(__VA_ARGS__))

#define V_S_0()
#define V_S_1()
#define V_S_2(property, value)                                                            \
    ctx.structure_voxels                                                                  \
        .template set<Pr(typename decltype(ctx.structure_voxels)::ObjectType, property)>( \
            voxel, value DEBUG_ARGS(voxel_set)                                            \
        )
#define V_S_3(voxel_idx, property, value)                                                 \
    ctx.structure_voxels                                                                  \
        .template set<Pr(typename decltype(ctx.structure_voxels)::ObjectType, property)>( \
            voxel_idx, value DEBUG_ARGS(voxel_set)                                        \
        )
#define V_S_X(x, A, B, C, FUNC, ...) FUNC
#define V_S(...)            \
    V_S_X(                  \
        ,                   \
        ##__VA_ARGS__,      \
        V_S_3(__VA_ARGS__), \
        V_S_2(__VA_ARGS__), \
        V_S_1(__VA_ARGS__), \
        V_S_0(__VA_ARGS__)  \
    )

#define RB_G_0()
#define RB_G_1(property)                                                                         \
    (ctx.structure_rigid_bodies                                                                  \
         .template get<Pr(typename decltype(ctx.structure_rigid_bodies)::ObjectType, property)>( \
             rigid_body DEBUG_ARGS(rigid_body_get)                                               \
         ))
#define RB_G_2(rigid_body_idx, property)                                                         \
    (ctx.structure_rigid_bodies                                                                  \
         .template get<Pr(typename decltype(ctx.structure_rigid_bodies)::ObjectType, property)>( \
             rigid_body_idx DEBUG_ARGS(rigid_body_get)                                           \
         ))
#define RB_G_X(x, A, B, FUNC, ...) FUNC
#define RB_G(...) \
    RB_G_X(, ##__VA_ARGS__, RB_G_2(__VA_ARGS__), RB_G_1(__VA_ARGS__), RB_G_0(__VA_ARGS__))

#define RB_S_0()
#define RB_S_1()
#define RB_S_2(property, value)                                                                 \
    ctx.structure_rigid_bodies                                                                  \
        .template set<Pr(typename decltype(ctx.structure_rigid_bodies)::ObjectType, property)>( \
            rigid_body, value DEBUG_ARGS(rigid_body_set)                                        \
        )
#define RB_S_3(rigid_body_idx, property, value)                                                 \
    ctx.structure_rigid_bodies                                                                  \
        .template set<Pr(typename decltype(ctx.structure_rigid_bodies)::ObjectType, property)>( \
            rigid_body_idx, value DEBUG_ARGS(rigid_body_set)                                    \
        )
#define RB_S_X(x, A, B, C, FUNC, ...) FUNC
#define RB_S(...)            \
    RB_S_X(                  \
        ,                    \
        ##__VA_ARGS__,       \
        RB_S_3(__VA_ARGS__), \
        RB_S_2(__VA_ARGS__), \
        RB_S_1(__VA_ARGS__), \
        RB_S_0(__VA_ARGS__)  \
    )

#define RBBV_G_0()
#define RBBV_G_1(property)                                                                   \
    (ctx.structure_rigid_body_bound_voxels.template get<                                     \
        Pr(typename decltype(ctx.structure_rigid_body_bound_voxels)::ObjectType, property)>( \
        rigid_body_bound_voxel DEBUG_ARGS(rigid_body_bound_voxel_get)                        \
    ))
#define RBBV_G_2(rigid_body_bound_voxel_idx, property)                                       \
    (ctx.structure_rigid_body_bound_voxels.template get<                                     \
        Pr(typename decltype(ctx.structure_rigid_body_bound_voxels)::ObjectType, property)>( \
        rigid_body_bound_voxel_idx DEBUG_ARGS(rigid_body_bound_voxel_get)                    \
    ))
#define RBBV_G_X(x, A, B, FUNC, ...) FUNC
#define RBBV_G(...) \
    RBBV_G_X(, ##__VA_ARGS__, RBBV_G_2(__VA_ARGS__), RBBV_G_1(__VA_ARGS__), RBBV_G_0(__VA_ARGS__))

#define RBBV_S_0()
#define RBBV_S_1()
#define RBBV_S_2(property, value)                                                            \
    ctx.structure_rigid_body_bound_voxels.template set<                                      \
        Pr(typename decltype(ctx.structure_rigid_body_bound_voxels)::ObjectType, property)>( \
        rigid_body_bound_voxel, value DEBUG_ARGS(rigid_body_bound_voxel_set)                 \
    )
#define RBBV_S_3(rigid_body_bound_voxel_idx, property, value)                                \
    ctx.structure_rigid_body_bound_voxels.template set<                                      \
        Pr(typename decltype(ctx.structure_rigid_body_bound_voxels)::ObjectType, property)>( \
        rigid_body_bound_voxel_idx, value DEBUG_ARGS(rigid_body_bound_voxel_set)             \
    )
#define RBBV_S_X(x, A, B, C, FUNC, ...) FUNC
#define RBBV_S(...)            \
    RBBV_S_X(                  \
        ,                      \
        ##__VA_ARGS__,         \
        RBBV_S_3(__VA_ARGS__), \
        RBBV_S_2(__VA_ARGS__), \
        RBBV_S_1(__VA_ARGS__), \
        RBBV_S_0(__VA_ARGS__)  \
    )

#define CJ_G_0()
#define CJ_G_1(property)                                                               \
    (ctx.structure_constraint_joints.template get<                                     \
        Pr(typename decltype(ctx.structure_constraint_joints)::ObjectType, property)>( \
        constraint_joint DEBUG_ARGS(constraint_joint_get)                              \
    ))
#define CJ_G_2(constraint_joint_idx, property)                                         \
    (ctx.structure_constraint_joints.template get<                                     \
        Pr(typename decltype(ctx.structure_constraint_joints)::ObjectType, property)>( \
        constraint_joint_idx DEBUG_ARGS(constraint_joint_get)                          \
    ))
#define CJ_G_X(x, A, B, FUNC, ...) FUNC
#define CJ_G(...) \
    CJ_G_X(, ##__VA_ARGS__, CJ_G_2(__VA_ARGS__), CJ_G_1(__VA_ARGS__), CJ_G_0(__VA_ARGS__))

#define CJ_S_0()
#define CJ_S_1()
#define CJ_S_2(property, value)                                                        \
    ctx.structure_constraint_joints.template set<                                      \
        Pr(typename decltype(ctx.structure_constraint_joints)::ObjectType, property)>( \
        constraint_joint, value DEBUG_ARGS(constraint_joint_set)                       \
    )
#define CJ_S_3(constraint_joint_idx, property, value)                                  \
    ctx.structure_constraint_joints.template set<                                      \
        Pr(typename decltype(ctx.structure_constraint_joints)::ObjectType, property)>( \
        constraint_joint_idx, value DEBUG_ARGS(constraint_joint_set)                   \
    )
#define CJ_S_X(x, A, B, C, FUNC, ...) FUNC
#define CJ_S(...)            \
    CJ_S_X(                  \
        ,                    \
        ##__VA_ARGS__,       \
        CJ_S_3(__VA_ARGS__), \
        CJ_S_2(__VA_ARGS__), \
        CJ_S_1(__VA_ARGS__), \
        CJ_S_0(__VA_ARGS__)  \
    )

#define L_G_0()
#define L_G_1(property)                                                                   \
    (ctx.structure_links                                                                  \
         .template get<Pr(typename decltype(ctx.structure_links)::ObjectType, property)>( \
             link DEBUG_ARGS(link_get)                                                    \
         ))
#define L_G_2(link_idx, property)                                                         \
    (ctx.structure_links                                                                  \
         .template get<Pr(typename decltype(ctx.structure_links)::ObjectType, property)>( \
             link_idx DEBUG_ARGS(link_get)                                                \
         ))
#define L_G_X(x, A, B, FUNC, ...) FUNC
#define L_G(...) L_G_X(, ##__VA_ARGS__, L_G_2(__VA_ARGS__), L_G_1(__VA_ARGS__), L_G_0(__VA_ARGS__))

#define L_S_0()
#define L_S_1()
#define L_S_2(property, value)                                                           \
    ctx.structure_links                                                                  \
        .template set<Pr(typename decltype(ctx.structure_links)::ObjectType, property)>( \
            link, value DEBUG_ARGS(link_set)                                             \
        )
#define L_S_3(link_idx, property, value)                                                 \
    ctx.structure_links                                                                  \
        .template set<Pr(typename decltype(ctx.structure_links)::ObjectType, property)>( \
            link_idx, value DEBUG_ARGS(link_set)                                         \
        )
#define L_S_X(x, A, B, C, FUNC, ...) FUNC
#define L_S(...)            \
    L_S_X(                  \
        ,                   \
        ##__VA_ARGS__,      \
        L_S_3(__VA_ARGS__), \
        L_S_2(__VA_ARGS__), \
        L_S_1(__VA_ARGS__), \
        L_S_0(__VA_ARGS__)  \
    )

#define LM_G_0()
#define LM_G_1(property)                                                                           \
    (ctx.structure_link_materials                                                                  \
         .template get<Pr(typename decltype(ctx.structure_link_materials)::ObjectType, property)>( \
             link_material DEBUG_ARGS(link_material_get)                                           \
         ))

#define LM_G_2(link_material_idx, property)                                                        \
    (ctx.structure_link_materials                                                                  \
         .template get<Pr(typename decltype(ctx.structure_link_materials)::ObjectType, property)>( \
             link_material_idx DEBUG_ARGS(link_material_get)                                       \
         ))
#define LM_G_X(x, A, B, FUNC, ...) FUNC
#define LM_G(...) \
    LM_G_X(, ##__VA_ARGS__, LM_G_2(__VA_ARGS__), LM_G_1(__VA_ARGS__), LM_G_0(__VA_ARGS__))

#define LM_S_0()
#define LM_S_1()
#define LM_S_2(property, value)                                                                   \
    ctx.structure_link_materials                                                                  \
        .template set<Pr(typename decltype(ctx.structure_link_materials)::ObjectType, property)>( \
            link_material, value DEBUG_ARGS(link_material_set)                                    \
        )

#define LM_S_3(link_material_idx, property, value)                                                \
    ctx.structure_link_materials                                                                  \
        .template set<Pr(typename decltype(ctx.structure_link_materials)::ObjectType, property)>( \
            link_material_idx, value DEBUG_ARGS(link_material_set)                                \
        )

#define LM_S_X(x, A, B, C, FUNC, ...) FUNC
#define LM_S(...)            \
    LM_S_X(                  \
        ,                    \
        ##__VA_ARGS__,       \
        LM_S_3(__VA_ARGS__), \
        LM_S_2(__VA_ARGS__), \
        LM_S_1(__VA_ARGS__), \
        LM_S_0(__VA_ARGS__)  \
    )

#define VM_G_0()
#define VM_G_1(property)                                                             \
    (ctx.structure_voxel_materials.template get<                                     \
        Pr(typename decltype(ctx.structure_voxel_materials)::ObjectType, property)>( \
        voxel_material DEBUG_ARGS(voxel_material_get)                                \
    ))

#define VM_G_2(voxel_material_idx, property)                                         \
    (ctx.structure_voxel_materials.template get<                                     \
        Pr(typename decltype(ctx.structure_voxel_materials)::ObjectType, property)>( \
        voxel_material_idx DEBUG_ARGS(voxel_material_get)                            \
    ))

#define VM_G_X(x, A, B, FUNC, ...) FUNC
#define VM_G(...) \
    VM_G_X(, ##__VA_ARGS__, VM_G_2(__VA_ARGS__), VM_G_1(__VA_ARGS__), VM_G_0(__VA_ARGS__))

#define VM_S_0()
#define VM_S_1()
#define VM_S_2(property, value)                                                                    \
    ctx.structure_voxel_materials                                                                  \
        .template set<Pr(typename decltype(ctx.structure_voxel_materials)::ObjectType, property)>( \
            voxel_material, value DEBUG_ARGS(voxel_material_set)                                   \
        )

#define VM_S_3(voxel_material_idx, property, value)                                                \
    ctx.structure_voxel_materials                                                                  \
        .template set<Pr(typename decltype(ctx.structure_voxel_materials)::ObjectType, property)>( \
            voxel_material_idx, value DEBUG_ARGS(voxel_material_set)                               \
        )
#define VM_S_X(x, A, B, C, FUNC, ...) FUNC
#define VM_S(...)            \
    VM_S_X(                  \
        ,                    \
        ##__VA_ARGS__,       \
        VM_S_3(__VA_ARGS__), \
        VM_S_2(__VA_ARGS__), \
        VM_S_1(__VA_ARGS__), \
        VM_S_0(__VA_ARGS__)  \
    )

#define VFN_G_0()
#define VFN_G_1(property)                                                               \
    (ctx.structure_voxel_face_normals.template get<                                     \
        Pr(typename decltype(ctx.structure_voxel_face_normals)::ObjectType, property)>( \
        voxel_face_normal DEBUG_ARGS(voxel_face_normal_get)                             \
    ))

#define VFN_G_2(voxel_face_normal_idx, property)                                        \
    (ctx.structure_voxel_face_normals.template get<                                     \
        Pr(typename decltype(ctx.structure_voxel_face_normals)::ObjectType, property)>( \
        voxel_face_normal_idx DEBUG_ARGS(voxel_face_normal_get)                         \
    ))

#define VFN_G_X(x, A, B, FUNC, ...) FUNC
#define VFN_G(...) \
    VFN_G_X(, ##__VA_ARGS__, VFN_G_2(__VA_ARGS__), VFN_G_1(__VA_ARGS__), VFN_G_0(__VA_ARGS__))

#define VFN_S_0()
#define VFN_S_1()
#define VFN_S_2(property, value)                                                        \
    ctx.structure_voxel_face_normals.template set<                                      \
        Pr(typename decltype(ctx.structure_voxel_face_normals)::ObjectType, property)>( \
        voxel_face_normal, value DEBUG_ARGS(voxel_face_normal_set)                      \
    )

#define VFN_S_3(voxel_face_normal_idx, property, value)                                 \
    ctx.structure_voxel_face_normals.template set<                                      \
        Pr(typename decltype(ctx.structure_voxel_face_normals)::ObjectType, property)>( \
        voxel_face_normal_idx, value DEBUG_ARGS(voxel_face_normal_set)                  \
    )
#define VFN_S_X(x, A, B, C, FUNC, ...) FUNC
#define VFN_S(...)            \
    VFN_S_X(                  \
        ,                     \
        ##__VA_ARGS__,        \
        VFN_S_3(__VA_ARGS__), \
        VFN_S_2(__VA_ARGS__), \
        VFN_S_1(__VA_ARGS__), \
        VFN_S_0(__VA_ARGS__)  \
    )

#define CA_G_0()
#define CA_G_1(property) ctx.cameras[camera].property
#define CA_G_2(camera_idx, property) ctx.cameras[camera_idx].property
#define CA_G_X(x, A, B, FUNC, ...) FUNC
#define CA_G(...) \
    CA_G_X(, ##__VA_ARGS__, CA_G_2(__VA_ARGS__), CA_G_1(__VA_ARGS__), CA_G_0(__VA_ARGS__))

#define CA_S_0()
#define CA_S_1()
#define CA_S_2(property, value) ctx.cameras[camera].property = value
#define CA_S_3(camera_idx, property, value) ctx.cameras[camera_idx].property = value
#define CA_S_X(x, A, B, C, FUNC, ...) FUNC
#define CA_S(...)            \
    CA_S_X(                  \
        ,                    \
        ##__VA_ARGS__,       \
        CA_S_3(__VA_ARGS__), \
        CA_S_2(__VA_ARGS__), \
        CA_S_1(__VA_ARGS__), \
        CA_S_0(__VA_ARGS__)  \
    )

#define VSM_G_0()
#define VSM_G_1(property)                                                                  \
    (ctx.vision_materials                                                                  \
         .template get<Pr(typename decltype(ctx.vision_materials)::ObjectType, property)>( \
             vision_material DEBUG_ARGS(vision_material_get)                               \
         ))

#define VSM_G_2(vision_material_idx, property)                                             \
    (ctx.vision_materials                                                                  \
         .template get<Pr(typename decltype(ctx.vision_materials)::ObjectType, property)>( \
             vision_material_idx DEBUG_ARGS(vision_material_get)                           \
         ))
#define VSM_G_X(x, A, B, FUNC, ...) FUNC
#define VSM_G(...) \
    VSM_G_X(, ##__VA_ARGS__, VSM_G_2(__VA_ARGS__), VSM_G_1(__VA_ARGS__), VSM_G_0(__VA_ARGS__))

#define VSM_S_0()
#define VSM_S_1()
#define VSM_S_2(property, value)                                                          \
    ctx.vision_materials                                                                  \
        .template set<Pr(typename decltype(ctx.vision_materials)::ObjectType, property)>( \
            vision_material, value DEBUG_ARGS(vision_material_set)                        \
        )
#define VSM_S_3(vision_material_idx, property, value)                                     \
    ctx.vision_materials                                                                  \
        .template set<Pr(typename decltype(ctx.vision_materials)::ObjectType, property)>( \
            vision_material_idx, value DEBUG_ARGS(vision_material_set)                    \
        )

#define VSM_S_X(x, A, B, C, FUNC, ...) FUNC
#define VSM_S(...)            \
    VSM_S_X(                  \
        ,                     \
        ##__VA_ARGS__,        \
        VSM_S_3(__VA_ARGS__), \
        VSM_S_2(__VA_ARGS__), \
        VSM_S_1(__VA_ARGS__), \
        VSM_S_0(__VA_ARGS__)  \
    )

// ray sensor get
#define RAY_SENSOR_G_0()
#define RAY_SENSOR_G_1(property) ctx.ray_sensors[ray_sensor].property
#define RAY_SENSOR_G_2(ray_sensor_idx, property) ctx.ray_sensors[ray_sensor_idx].property
#define RAY_SENSOR_G_X(x, A, B, FUNC, ...) FUNC
#define RAY_SENSOR_G(...)            \
    RAY_SENSOR_G_X(                  \
        ,                            \
        ##__VA_ARGS__,               \
        RAY_SENSOR_G_2(__VA_ARGS__), \
        RAY_SENSOR_G_1(__VA_ARGS__), \
        RAY_SENSOR_G_0(__VA_ARGS__)  \
    )

#define RAY_SENSOR_S_0()
#define RAY_SENSOR_S_1()
#define RAY_SENSOR_S_2(property, value) ctx.ray_sensors[ray_sensor].property = value
#define RAY_SENSOR_S_3(ray_sensor_idx, property, value) \
    ctx.ray_sensors[ray_sensor_idx].property = value
#define RAY_SENSOR_S_X(x, A, B, C, FUNC, ...) FUNC
#define RAY_SENSOR_S(...)            \
    RAY_SENSOR_S_X(                  \
        ,                            \
        ##__VA_ARGS__,               \
        RAY_SENSOR_S_3(__VA_ARGS__), \
        RAY_SENSOR_S_2(__VA_ARGS__), \
        RAY_SENSOR_S_1(__VA_ARGS__), \
        RAY_SENSOR_S_0(__VA_ARGS__)  \
    )

#define IR_G_0()
#define IR_G_1(property)                                                                    \
    (ctx.intersect_regions                                                                  \
         .template get<Pr(typename decltype(ctx.intersect_regions)::ObjectType, property)>( \
             intersect_region DEBUG_ARGS(intersect_region_get)                              \
         ))
#define IR_G_2(intersect_region_idx, property)                                              \
    (ctx.intersect_regions                                                                  \
         .template get<Pr(typename decltype(ctx.intersect_regions)::ObjectType, property)>( \
             intersect_region_idx DEBUG_ARGS(intersect_region_get)                          \
         ))
#define IR_G_X(x, A, B, FUNC, ...) FUNC
#define IR_G(...) \
    IR_G_X(, ##__VA_ARGS__, IR_G_2(__VA_ARGS__), IR_G_1(__VA_ARGS__), IR_G_0(__VA_ARGS__))

#define IR_S_0()
#define IR_S_1()
#define IR_S_2(property, value)                                                            \
    ctx.intersect_regions                                                                  \
        .template set<Pr(typename decltype(ctx.intersect_regions)::ObjectType, property)>( \
            intersect_region, value DEBUG_ARGS(intersect_region_set)                       \
        )
#define IR_S_3(intersect_region_idx, property, value)                                      \
    ctx.intersect_regions                                                                  \
        .template set<Pr(typename decltype(ctx.intersect_regions)::ObjectType, property)>( \
            intersect_region_idx, value DEBUG_ARGS(intersect_region_set)                   \
        )
#define IR_S_X(x, A, B, C, FUNC, ...) FUNC
#define IR_S(...)            \
    IR_S_X(                  \
        ,                    \
        ##__VA_ARGS__,       \
        IR_S_3(__VA_ARGS__), \
        IR_S_2(__VA_ARGS__), \
        IR_S_1(__VA_ARGS__), \
        IR_S_0(__VA_ARGS__)  \
    )

#endif  // RS_KERNEL_CONTEXT_H
