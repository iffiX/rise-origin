// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_REMOTE_CONTROL_CODEC_H
#define RS_REMOTE_CONTROL_CODEC_H

#include <initializer_list>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "rise_origin/core/common/rs_world_record_metadata.h"
#include "rise_origin/core/common/rs_world_signal_metadata.h"
#include "rise_origin/core/rs_world_controller.h"
#include "rise_origin/rsc/rsc_simulation.h"
#include "rise_origin/utils/concurrency/rs_thread_pool.h"
#include "rise_origin/utils/memory/rs_nd_memory.h"
#include "rise_origin/utils/rs_def.h"
#include "rise_origin/utils/serialization/rs_fast_pack.h"
#include "rs_remote_control_video_codec.h"

namespace rise {

class RS_MemoryProvider;

/**
 * @brief Packs the records and signals of a step's controllers, and unpacks them back.
 */
class RS_RemoteControlCodec {
   public:
    /**
     * @brief Builds the server's codec, with every setting the world characterizes.
     */
    RS_RemoteControlCodec(
        const rsc::RSC_SimulationRemoteCodec &config,
        RS_MemoryProvider *host_provider
    );

    /**
     * @brief Builds a client's codec, with what the handshake carries and this machine's threads.
     */
    RS_RemoteControlCodec(
        bool is_encoding_enabled,
        RSize video_encode_min_pixel_num,
        RSize video_encode_thread_num,
        RS_MemoryProvider *host_provider
    );

    ~RS_RemoteControlCodec();

    /**
     * @brief Packs the world time, the records, and the signals of the controllers.
     */
    void encodeServer(
        RBigFloat time,
        const std::vector<RS_WorldController> &in,
        RS_NdMemory<RByte> &out
    );

    /**
     * @brief Unpacks the signals into the controllers.
     */
    void decodeServer(const RS_NdMemory<RByte> &in, std::vector<RS_WorldController> &out);

    /**
     * @brief Packs the signals of the controllers.
     */
    void encodeClient(const std::vector<RS_WorldController> &in, RS_NdMemory<RByte> &out);

    /**
     * @brief Unpacks the world time, the records, and the signals into new controllers.
     */
    void decodeClient(
        const RS_NdMemory<RByte> &in,
        RBigFloat &time,
        std::vector<RS_WorldController> &out
    );

   private:
    /// Whether fields are compressed and camera rgb is video encoded.
    bool _is_encoding_enabled = false;

    /// Cameras whose width times height is at or below this pack rgb as a field, not video.
    RSize _video_encode_min_pixel_num = 0;

    /// Threads one camera rgb stream runs its color conversion on.
    RSize _video_encode_thread_num = 0;

    /// Camera rgb codec, read only when a camera is encoded.
    rsc::RSC_SimulationRemoteVideoEncoderVariant _video_encoder;

    /// Memory provider.
    RS_MemoryProvider *_host_provider = nullptr;

    /// Compression threads.
    RS_ThreadPool _pool;

    /// Memory of each unpacked object, indexed by its place in the pack.
    std::vector<RS_NdMemory<RByte>> _unpacked_memory;

    /// One open encoder per camera rgb sub-record, keyed by its field name.
    std::unordered_map<std::string, RS_RemoteControlVideoEncoder> _video_encoders;

    /// One open decoder per camera rgb sub-record, keyed by its field name.
    std::unordered_map<std::string, RS_RemoteControlVideoDecoder> _video_decoders;

    /// Encoded packet of each camera rgb sub-record, keyed by its field name.
    std::unordered_map<std::string, RS_NdMemory<RByte>> _video_packets;

    /// Coding method every camera rgb stream of the pack being unpacked was written with.
    std::string _video_method;

    /**
     * @brief Packs a record.
     */
    void _packRecord(RS_FastPacker &packer, RIndex index, const RS_WorldRecordVariant &record);

    /**
     * @brief Unpacks a record into its own memory.
     */
    void
    _unpackRecord(const RS_FastUnpacker &unpacker, RIndex index, RS_WorldRecordVariant &record);

    /**
     * @brief Allocates memory for a record and unpacks it into that memory.
     */
    void _allocateAndUnpackRecord(
        const RS_FastUnpacker &unpacker,
        RIndex index,
        RS_WorldRecordVariant &record
    );

    /**
     * @brief Packs a signal.
     */
    void _packSignal(RS_FastPacker &packer, RIndex index, const RS_WorldSignalVariant &signal);

    /**
     * @brief Unpacks a signal into its own memory.
     */
    void
    _unpackSignal(const RS_FastUnpacker &unpacker, RIndex index, RS_WorldSignalVariant &signal);

    /**
     * @brief Allocates memory for a signal and unpacks it into that memory.
     */
    void _allocateAndUnpackSignal(
        const RS_FastUnpacker &unpacker,
        RIndex index,
        RS_WorldSignalVariant &signal
    );

    /// One sub-object's metadata and the memory it describes.
    struct SubObject {
        RS_WorldObjectedClassMetaDataBase::ObjectInfo *info;
        RS_MemoryPtr memory;
    };

    /**
     * @brief Packs an objected class, its memory fields then its metadata field.
     */
    template <typename MetaData, typename Data>
    void _packObject(
        RS_FastPacker &packer,
        const std::string_view &prefix,
        RIndex index,
        MetaData &metadata,
        const Data &data,
        std::initializer_list<SubObject> sub_object
    );

    /**
     * @brief Unpacks an objected class into the memory it already points at.
     */
    template <typename MetaData, typename Data>
    void _unpackObject(
        const RS_FastUnpacker &unpacker,
        MetaData &metadata,
        Data &data,
        std::initializer_list<SubObject> sub_object
    );

    /**
     * @brief Packs a metadata.
     */
    template <typename MetaData>
    void _packMetaData(RS_FastPacker &packer, const std::string &name, MetaData &metadata);

    /**
     * @brief Unpacks a metadata.
     */
    template <typename MetaData>
    void
    _unpackMetaData(const RS_FastUnpacker &unpacker, const std::string &name, MetaData &metadata);

    /**
     * @brief Packs a sub-object.
     */
    void _packSubObject(RS_FastPacker &packer, const std::string &name, const RS_MemoryPtr &memory);

    /**
     * @brief Unpacks a sub-object.
     */
    void _unpackSubObject(
        const RS_FastUnpacker &unpacker,
        const std::string &name,
        const RS_MemoryPtr &memory
    );

    /**
     * @brief Video encodes a camera rgb sub-record into its packet.
     * @note The stream and the packet must already be open, since this runs one camera per
     * thread.
     */
    void _encodeCameraRGB(const std::string &camera_rgb_field_name, const RS_MemoryPtr &rgb);

    /**
     * @brief Packs the packet of a camera rgb sub-record.
     */
    void _packCameraRGB(RS_FastPacker &packer, const std::string &camera_rgb_field_name);

    /**
     * @brief Unpacks the packet of a camera rgb sub-record.
     */
    void
    _unpackCameraRGB(const RS_FastUnpacker &unpacker, const std::string &camera_rgb_field_name);

    /**
     * @brief Video decodes a camera rgb sub-record from its packet.
     * @note The stream must already be open, since this runs one camera per thread.
     */
    void _decodeCameraRGB(const std::string &camera_rgb_field_name, const RS_MemoryPtr &rgb);

    /**
     * @brief Returns the memory an unpacked object is laid over, allocating it when it grew.
     */
    RS_MemoryPtr _getUnpackedMemory(RIndex index, RBigSize required_memory_size);

    /**
     * @brief Returns whether a camera of the given size is video encoded.
     */
    [[nodiscard]] bool _isVideoEncoded(RSize width, RSize height) const;

    /**
     * @brief Closes the video streams whose field name is not among the given ones.
     */
    void _closeUnusedVideoStreams(const std::unordered_set<std::string> &camera_rgb_field_names);

    /**
     * @brief Returns the field name of a metadata.
     */
    static std::string _getMetaDataFieldName(const std::string_view &prefix, RIndex index);

    /**
     * @brief Returns the field name of an object.
     */
    static std::string _getFieldName(const std::string_view &prefix, RIndex index);

    /**
     * @brief Returns the field name of a sub-object.
     */
    static std::string
    _getFieldName(const std::string_view &prefix, RIndex index, RIndex sub_object_index);
};

}  // namespace rise

#endif  // RS_REMOTE_CONTROL_CODEC_H
