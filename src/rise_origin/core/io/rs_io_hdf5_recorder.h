// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_IO_HDF5_RECORDER_H
#define RS_IO_HDF5_RECORDER_H

#include <highfive/highfive.hpp>
#include <vector>

#include "rise_origin/utils/concurrency/rs_thread_pool.h"
#include "rs_io_recorder.h"

namespace rise {

class RS_IOHDF5Recorder : public RS_IORecorder {
   public:
    /**
     * @brief Take the name and the path of the file. The file is opened in build.
     */
    RS_IOHDF5Recorder(const std::string& name, const std::string& file_path);

    /**
     * @brief Recorder name.
     */
    std::string getName() const override;

    /**
     * @brief Open the file, overwriting whatever is there, and start writing.
     * @throws RS_IOException if the file will not open.
     */
    void build() override;

    /**
     * @brief Append the frames of one entity or record, all of one record kind, oldest first.
     */
    void writeRecords(
        const std::string& name,
        const std::vector<RS_WorldRecordVariant>& records
    ) override;

    /**
     * @brief Flush and close the file.
     */
    void finish() override;

   private:
    struct StructureRecordData {
        RBigSize voxel_offset = 0;
        RBigSize link_offset = 0;
        RBigSize rigid_body_offset = 0;
        RBigSize joint_offset = 0;

        std::shared_ptr<HighFive::Group> root_group;
        std::shared_ptr<HighFive::Group> time_group;
        std::shared_ptr<HighFive::Group> voxels_group;
        std::shared_ptr<HighFive::Group> links_group;
        std::shared_ptr<HighFive::Group> rigid_bodies_group;
        std::shared_ptr<HighFive::Group> joints_group;
    };

    struct CameraRecordData {
        RSize width = 0;
        RSize height = 0;

        std::shared_ptr<HighFive::Group> root_group;
        std::shared_ptr<HighFive::Group> time_group;
        std::shared_ptr<HighFive::Group> rgb_group;
        std::shared_ptr<HighFive::Group> depth_group;
        std::shared_ptr<HighFive::Group> normal_group;
        std::shared_ptr<HighFive::Group> motion_group;
        std::shared_ptr<HighFive::Group> entity_info_group;
        std::shared_ptr<HighFive::Group> camera_state_group;
    };

    struct CameraStereoRecordData {
        std::shared_ptr<HighFive::Group> root_group;
        std::shared_ptr<HighFive::Group> time_group;

        CameraRecordData left;
        CameraRecordData right;
    };

    struct RaySensorRecordData {
        RSize ray_num = 0;

        std::shared_ptr<HighFive::Group> root_group;
        std::shared_ptr<HighFive::Group> time_group;
        std::shared_ptr<HighFive::Group> hit_group;
        std::shared_ptr<HighFive::Group> entity_info_group;
        std::shared_ptr<HighFive::Group> entity_detail_group;
        std::shared_ptr<HighFive::Group> material_group;
        std::shared_ptr<HighFive::Group> normal_group;
        std::shared_ptr<HighFive::Group> velocity_group;
        std::shared_ptr<HighFive::Group> sensor_state_group;
    };

    struct IntersectRegionRecordData {
        RBigSize membership_offset = 0;

        std::shared_ptr<HighFive::Group> root_group;
        std::shared_ptr<HighFive::Group> time_group;
        std::shared_ptr<HighFive::Group> memberships_group;
    };

    const int chunk_size = 1024;
    std::string _name;
    std::string _file_path;
    RS_ThreadPool _pool{1};
    HighFive::DataSetAccessProps _dataset_access_props;
    std::unique_ptr<HighFive::File> _hdf5_file;

    /// Note: Root group for entity-embedded records: /entity/<name>/...
    /// Future free-floating record entities would live under /record/<name>.
    std::unique_ptr<HighFive::Group> _entity_root_group;

    /// Entity records.
    std::unordered_map<std::string, StructureRecordData> _structure_record_data;
    std::unordered_map<std::string, CameraRecordData> _camera_record_data;
    std::unordered_map<std::string, CameraStereoRecordData> _camera_stereo_record_data;
    std::unordered_map<std::string, RaySensorRecordData> _ray_sensor_record_data;
    std::unordered_map<std::string, IntersectRegionRecordData> _intersect_region_record_data;

    /**
     * @brief Append one frame per record of the named structure voxel.
     */
    void _writeStructureVoxelRecords(
        const std::string& name,
        const std::vector<RS_WorldStructureVoxelRecord>& records
    );

    /**
     * @brief Append one frame per record of the named perspective camera.
     */
    void _writeCameraPerspectiveRecords(
        const std::string& name,
        const std::vector<RS_WorldCameraPerspectiveRecord>& records
    );

    /**
     * @brief Append one frame per record of the named stereo camera, once per eye.
     */
    void _writeCameraStereoRecords(
        const std::string& name,
        const std::vector<RS_WorldCameraStereoRecord>& records
    );

    /**
     * @brief Append one frame per record of the named ray sensor.
     */
    void _writeRaySensorRecords(
        const std::string& name,
        const std::vector<RS_WorldRaySensorRecord>& records
    );

    /**
     * @brief Append one frame per record of the named intersect region.
     */
    void _writeIntersectRegionRecords(
        const std::string& name,
        const std::vector<RS_WorldIntersectRegionRecord>& records
    );

    StructureRecordData& _createOrGetStructureRecordData(
        const std::string& structure_name,
        bool has_voxel,
        bool has_link,
        bool has_rigid_body,
        bool has_joint
    );

    CameraRecordData& _createOrGetCameraRecordData(
        const std::string& camera_name,
        RSize width,
        RSize height,
        bool has_rgb,
        bool has_depth,
        bool has_normal,
        bool has_motion,
        bool has_entity_info,
        bool has_camera_state
    );

    CameraStereoRecordData& _createOrGetCameraStereoRecordData(
        const std::string& camera_name,
        RSize width,
        RSize height,
        bool has_rgb,
        bool has_depth,
        bool has_normal,
        bool has_motion,
        bool has_entity_info,
        bool has_camera_state
    );

    RaySensorRecordData& _createOrGetRaySensorRecordData(
        const std::string& sensor_name,
        RSize ray_num,
        bool has_hit,
        bool has_entity_info,
        bool has_entity_detail,
        bool has_material,
        bool has_normal,
        bool has_velocity
    );

    IntersectRegionRecordData& _createOrGetIntersectRegionRecordData(
        const std::string& region_name
    );

    void
    _writeStructureVoxelFrame(StructureRecordData& d, const RS_WorldStructureRecordBase::Voxel& v);

    void
    _writeStructureLinkFrame(StructureRecordData& d, const RS_WorldStructureRecordBase::Link& l);

    void _writeStructureRigidBodyFrame(
        StructureRecordData& d,
        const RS_WorldStructureRecordBase::RigidBody& rb
    );

    void
    _writeStructureJointFrame(StructureRecordData& d, const RS_WorldStructureRecordBase::Joint& j);

    void _writeCameraRgbFrame(CameraRecordData& d, const RS_WorldCameraRecordBase::RGB& rgb);

    void _writeCameraDepthFrame(CameraRecordData& d, const RS_WorldCameraRecordBase::Depth& depth);

    void
    _writeCameraNormalFrame(CameraRecordData& d, const RS_WorldCameraRecordBase::Normal& normal);

    void
    _writeCameraMotionFrame(CameraRecordData& d, const RS_WorldCameraRecordBase::Motion& motion);

    void _writeCameraEntityInfoFrame(
        CameraRecordData& d,
        const RS_WorldCameraRecordBase::EntityInfo& entity_info
    );

    void _writeCameraStateFrame(
        CameraRecordData& d,
        const RS_WorldCameraRecordBase::State& camera_state
    );

    void
    _writeRaySensorHitFrame(RaySensorRecordData& d, const RS_WorldRaySensorRecordBase::Hit& hit);

    void _writeRaySensorEntityInfoFrame(
        RaySensorRecordData& d,
        const RS_WorldRaySensorRecordBase::EntityInfo& entity_info
    );

    void _writeRaySensorEntityDetailFrame(
        RaySensorRecordData& d,
        const RS_WorldRaySensorRecordBase::EntityDetail& entity_detail
    );

    void _writeRaySensorMaterialFrame(
        RaySensorRecordData& d,
        const RS_WorldRaySensorRecordBase::Material& material
    );

    void _writeRaySensorNormalFrame(
        RaySensorRecordData& d,
        const RS_WorldRaySensorRecordBase::Normal& normal
    );

    void _writeRaySensorVelocityFrame(
        RaySensorRecordData& d,
        const RS_WorldRaySensorRecordBase::Velocity& velocity
    );

    void _writeRaySensorStateFrame(
        RaySensorRecordData& d,
        const RS_WorldRaySensorRecordBase::State& sensor_state
    );

    void _writeIntersectRegionMembershipFrame(
        IntersectRegionRecordData& d,
        const RS_WorldIntersectRegionRecordBase::Membership& memberships
    );

    template <typename T>
    void _appendToGroupNd(
        std::shared_ptr<HighFive::Group>& group,
        const std::string& dataset_name,
        T* data,
        size_t num,
        size_t dim
    );
};

}  // namespace rise

#endif  // RS_IO_HDF5_RECORDER_H
