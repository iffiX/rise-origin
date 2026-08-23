// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rs_remote_control_codec.h"

#include "rise_origin/utils/interchange/rs_json.h"
#include "rise_origin/utils/memory/rs_memory.h"
#include "rise_origin/utils/serialization/rs_fast_serialization.h"
#include "rise_origin/utils/string/rs_format.h"

namespace rise {

RS_RemoteControlCodec::RS_RemoteControlCodec(
    const rsc::RSC_SimulationRemoteCodec &config,
    RS_MemoryProvider *host_provider
)
    : _is_encoding_enabled(config.is_encoding_enabled),
      _video_encode_min_pixel_num(config.video_encode_min_pixel_num),
      _video_encode_thread_num(
          config.video_encoder.as<rsc::RSC_SimulationRemoteVideoEncoderSoftwareAv1>().thread_num
      ),
      _video_encoder(config.video_encoder),
      _host_provider(host_provider),
      _pool(config.basic_encoder.as<rsc::RSC_SimulationRemoteBasicEncoderZstd>().thread_num) {}

RS_RemoteControlCodec::RS_RemoteControlCodec(
    bool is_encoding_enabled,
    RSize video_encode_min_pixel_num,
    RSize video_encode_thread_num,
    RS_MemoryProvider *host_provider
)
    : _is_encoding_enabled(is_encoding_enabled),
      _video_encode_min_pixel_num(video_encode_min_pixel_num),
      _video_encode_thread_num(video_encode_thread_num),
      _host_provider(host_provider) {}

RS_RemoteControlCodec::~RS_RemoteControlCodec() = default;

void RS_RemoteControlCodec::encodeServer(
    RBigFloat time,
    const std::vector<RS_WorldController> &in,
    RS_NdMemory<RByte> &out
) {
    // Every camera stream is encoded at once, before any field is added, since a packer takes its
    // fields one at a time.
    std::vector<std::string> stream_name;
    std::vector<RS_MemoryPtr> stream_rgb;
    std::vector<RSize> stream_width;
    std::vector<RSize> stream_height;
    RIndex index = 0;
    for (const RS_WorldController &controller : in) {
        for (const RS_WorldRecordVariant &record : controller.records) {
            if (record.is<RS_WorldCameraPerspectiveRecord>()) {
                const auto &r = record.as<RS_WorldCameraPerspectiveRecord>();
                if (r.is_valid && _isVideoEncoded(r.width, r.height)) {
                    stream_name.push_back(_getFieldName("r", index, 1));
                    stream_rgb.push_back(r.rgb.root);
                    stream_width.push_back(r.width);
                    stream_height.push_back(r.height);
                }
            } else if (record.is<RS_WorldCameraStereoRecord>()) {
                const auto &r = record.as<RS_WorldCameraStereoRecord>();
                if (r.is_valid && _isVideoEncoded(r.width, r.height)) {
                    stream_name.push_back(_getFieldName("r", index, 1));
                    stream_rgb.push_back(r.left_rgb.root);
                    stream_width.push_back(r.width);
                    stream_height.push_back(r.height);
                    stream_name.push_back(_getFieldName("r", index, 2));
                    stream_rgb.push_back(r.right_rgb.root);
                    stream_width.push_back(r.width);
                    stream_height.push_back(r.height);
                }
            }
            index++;
        }
        index += RIndex(controller.signals.size());
    }

    // Ensure video encoders and output packet arena exists per stream.
    for (RIndex i = 0; i < RIndex(stream_name.size()); i++) {
        if (_video_packets.find(stream_name[i]) == _video_packets.end()) {
            _video_packets.emplace(stream_name[i], RS_NdMemory<RByte>(0, _host_provider));
        }
        if (_video_encoders.find(stream_name[i]) == _video_encoders.end()) {
            _video_encoders.emplace(
                stream_name[i],
                RS_RemoteControlVideoEncoder(_video_encoder, stream_width[i], stream_height[i])
            );
        }
    }
    _pool
        .submitLoop(
            0,
            RIndex(stream_name.size()),
            [&](RIndex i) { _encodeCameraRGB(stream_name[i], stream_rgb[i]); }
        )
        .wait();

    RS_JSON meta;
    meta["time"] = time;
    meta["video_method"] = _video_encoders.empty() ? std::string()
                                                   : _video_encoders.begin()->second.getMethod();
    meta["controllers"] = RS_JSON::array();
    for (const RS_WorldController &controller : in) {
        RS_JSON entry;
        entry["name"] = controller.name;
        entry["record_types"] = RS_JSON::array();
        entry["signal_types"] = RS_JSON::array();
        for (const RS_WorldRecordVariant &record : controller.records) {
            record.visit([&entry](const auto &r) {
                using T = std::decay_t<decltype(r)>;
                if constexpr (std::is_same_v<T, RS_WorldStructureVoxelRecord>) {
                    entry["record_types"].push_back("RS_WorldStructureVoxelRecord");
                } else if constexpr (std::is_same_v<T, RS_WorldCameraPerspectiveRecord>) {
                    entry["record_types"].push_back("RS_WorldCameraPerspectiveRecord");
                } else if constexpr (std::is_same_v<T, RS_WorldCameraStereoRecord>) {
                    entry["record_types"].push_back("RS_WorldCameraStereoRecord");
                } else if constexpr (std::is_same_v<T, RS_WorldRaySensorRecord>) {
                    entry["record_types"].push_back("RS_WorldRaySensorRecord");
                } else if constexpr (std::is_same_v<T, RS_WorldIntersectRegionRecord>) {
                    entry["record_types"].push_back("RS_WorldIntersectRegionRecord");
                }
            });
        }
        for (const RS_WorldSignalVariant &signal : controller.signals) {
            signal.visit([&entry](const auto &g) {
                using T = std::decay_t<decltype(g)>;
                if constexpr (std::is_same_v<T, RS_WorldStructureVoxelSignal>) {
                    entry["signal_types"].push_back("RS_WorldStructureVoxelSignal");
                } else if constexpr (std::is_same_v<T, RS_WorldCameraPerspectiveSignal>) {
                    entry["signal_types"].push_back("RS_WorldCameraPerspectiveSignal");
                } else if constexpr (std::is_same_v<T, RS_WorldCameraStereoSignal>) {
                    entry["signal_types"].push_back("RS_WorldCameraStereoSignal");
                } else if constexpr (std::is_same_v<T, RS_WorldRaySensorSignal>) {
                    entry["signal_types"].push_back("RS_WorldRaySensorSignal");
                } else if constexpr (std::is_same_v<T, RS_WorldForceSignal>) {
                    entry["signal_types"].push_back("RS_WorldForceSignal");
                } else if constexpr (std::is_same_v<T, RS_WorldTorqueSignal>) {
                    entry["signal_types"].push_back("RS_WorldTorqueSignal");
                } else if constexpr (std::is_same_v<T, RS_WorldTransformSignal>) {
                    entry["signal_types"].push_back("RS_WorldTransformSignal");
                }
            });
        }
        meta["controllers"].push_back(entry);
    }

    RS_FastPacker packer(
        _host_provider, &_pool, RS_MAX(RS_WORLD_RECORD_ALIGN_SIZE, RS_WORLD_SIGNAL_ALIGN_SIZE)
    );
    packer.setMetaData(meta);

    index = 0;
    for (const RS_WorldController &controller : in) {
        for (const RS_WorldRecordVariant &record : controller.records) {
            _packRecord(packer, index++, record);
        }
        for (const RS_WorldSignalVariant &signal : controller.signals) {
            _packSignal(packer, index++, signal);
        }
    }

    out.resize(packer.packSize(), false);
    packer.pack(out.toMemoryPtr());

    std::unordered_set<std::string> camera_rgb_field_names(stream_name.begin(), stream_name.end());
    _closeUnusedVideoStreams(camera_rgb_field_names);
}

void RS_RemoteControlCodec::decodeServer(
    const RS_NdMemory<RByte> &in,
    std::vector<RS_WorldController> &out
) {
    RS_FastUnpacker unpacker(_host_provider, &_pool);
    unpacker.unpack(in.toMemoryPtr(), false);

    // The frame answers the step the client last saw, so a controller it does not know of yet, or
    // one it no longer holds, is passed over rather than refused.
    RS_JSON meta = unpacker.getMetaData()["controllers"];
    RIndex index = 0;
    for (RBigIndex i = 0; i < meta.size(); i++) {
        index += RIndex(meta[i]["record_types"].size());

        RS_WorldController *matched = nullptr;
        for (RS_WorldController &controller : out) {
            if (controller.name == meta[i]["name"]) matched = &controller;
        }
        if (matched == nullptr || matched->signals.size() != meta[i]["signal_types"].size()) {
            index += RIndex(meta[i]["signal_types"].size());
            continue;
        }
        for (RS_WorldSignalVariant &signal : matched->signals) {
            _unpackSignal(unpacker, index++, signal);
        }
    }
}

void RS_RemoteControlCodec::encodeClient(
    const std::vector<RS_WorldController> &in,
    RS_NdMemory<RByte> &out
) {
    RS_JSON meta;
    meta["video_method"] = std::string();
    meta["controllers"] = RS_JSON::array();
    for (const RS_WorldController &controller : in) {
        RS_JSON entry;
        entry["name"] = controller.name;
        entry["record_types"] = RS_JSON::array();
        entry["signal_types"] = RS_JSON::array();
        for (const RS_WorldRecordVariant &record : controller.records) {
            record.visit([&entry](const auto &r) {
                using T = std::decay_t<decltype(r)>;
                if constexpr (std::is_same_v<T, RS_WorldStructureVoxelRecord>) {
                    entry["record_types"].push_back("RS_WorldStructureVoxelRecord");
                } else if constexpr (std::is_same_v<T, RS_WorldCameraPerspectiveRecord>) {
                    entry["record_types"].push_back("RS_WorldCameraPerspectiveRecord");
                } else if constexpr (std::is_same_v<T, RS_WorldCameraStereoRecord>) {
                    entry["record_types"].push_back("RS_WorldCameraStereoRecord");
                } else if constexpr (std::is_same_v<T, RS_WorldRaySensorRecord>) {
                    entry["record_types"].push_back("RS_WorldRaySensorRecord");
                } else if constexpr (std::is_same_v<T, RS_WorldIntersectRegionRecord>) {
                    entry["record_types"].push_back("RS_WorldIntersectRegionRecord");
                }
            });
        }
        for (const RS_WorldSignalVariant &signal : controller.signals) {
            signal.visit([&entry](const auto &g) {
                using T = std::decay_t<decltype(g)>;
                if constexpr (std::is_same_v<T, RS_WorldStructureVoxelSignal>) {
                    entry["signal_types"].push_back("RS_WorldStructureVoxelSignal");
                } else if constexpr (std::is_same_v<T, RS_WorldCameraPerspectiveSignal>) {
                    entry["signal_types"].push_back("RS_WorldCameraPerspectiveSignal");
                } else if constexpr (std::is_same_v<T, RS_WorldCameraStereoSignal>) {
                    entry["signal_types"].push_back("RS_WorldCameraStereoSignal");
                } else if constexpr (std::is_same_v<T, RS_WorldRaySensorSignal>) {
                    entry["signal_types"].push_back("RS_WorldRaySensorSignal");
                } else if constexpr (std::is_same_v<T, RS_WorldForceSignal>) {
                    entry["signal_types"].push_back("RS_WorldForceSignal");
                } else if constexpr (std::is_same_v<T, RS_WorldTorqueSignal>) {
                    entry["signal_types"].push_back("RS_WorldTorqueSignal");
                } else if constexpr (std::is_same_v<T, RS_WorldTransformSignal>) {
                    entry["signal_types"].push_back("RS_WorldTransformSignal");
                }
            });
        }
        meta["controllers"].push_back(entry);
    }

    RS_FastPacker packer(
        _host_provider, &_pool, RS_MAX(RS_WORLD_RECORD_ALIGN_SIZE, RS_WORLD_SIGNAL_ALIGN_SIZE)
    );
    packer.setMetaData(meta);

    RIndex index = 0;
    for (const RS_WorldController &controller : in) {
        index += RIndex(controller.records.size());
        for (const RS_WorldSignalVariant &signal : controller.signals) {
            _packSignal(packer, index++, signal);
        }
    }

    out.resize(packer.packSize(), false);
    packer.pack(out.toMemoryPtr());
}

void RS_RemoteControlCodec::decodeClient(
    const RS_NdMemory<RByte> &in,
    RBigFloat &time,
    std::vector<RS_WorldController> &out
) {
    RS_FastUnpacker unpacker(_host_provider, &_pool);
    unpacker.unpack(in.toMemoryPtr(), false);

    RS_JSON pack_meta = unpacker.getMetaData();
    time = pack_meta["time"].get<RBigFloat>();
    _video_method = pack_meta["video_method"].get<std::string>();
    RS_JSON meta = pack_meta["controllers"];
    out.clear();
    out.resize(meta.size());
    RIndex object_num = 0;
    for (RBigIndex i = 0; i < meta.size(); i++) {
        out[i].name = meta[i]["name"].get<std::string>();
        for (const auto &entry : meta[i]["record_types"]) {
            std::string type = entry.get<std::string>();
            if (type == "RS_WorldStructureVoxelRecord") {
                out[i].records.emplace_back(RS_WorldStructureVoxelRecord{});
            } else if (type == "RS_WorldCameraPerspectiveRecord") {
                out[i].records.emplace_back(RS_WorldCameraPerspectiveRecord{});
            } else if (type == "RS_WorldCameraStereoRecord") {
                out[i].records.emplace_back(RS_WorldCameraStereoRecord{});
            } else if (type == "RS_WorldRaySensorRecord") {
                out[i].records.emplace_back(RS_WorldRaySensorRecord{});
            } else if (type == "RS_WorldIntersectRegionRecord") {
                out[i].records.emplace_back(RS_WorldIntersectRegionRecord{});
            } else {
                RS_THROW(RS_SerializationException("Unknown record type [{}]", type));
            }
        }
        for (const auto &entry : meta[i]["signal_types"]) {
            std::string type = entry.get<std::string>();
            if (type == "RS_WorldStructureVoxelSignal") {
                out[i].signals.emplace_back(RS_WorldStructureVoxelSignal{});
            } else if (type == "RS_WorldCameraPerspectiveSignal") {
                out[i].signals.emplace_back(RS_WorldCameraPerspectiveSignal{});
            } else if (type == "RS_WorldCameraStereoSignal") {
                out[i].signals.emplace_back(RS_WorldCameraStereoSignal{});
            } else if (type == "RS_WorldRaySensorSignal") {
                out[i].signals.emplace_back(RS_WorldRaySensorSignal{});
            } else if (type == "RS_WorldForceSignal") {
                out[i].signals.emplace_back(RS_WorldForceSignal{});
            } else if (type == "RS_WorldTorqueSignal") {
                out[i].signals.emplace_back(RS_WorldTorqueSignal{});
            } else if (type == "RS_WorldTransformSignal") {
                out[i].signals.emplace_back(RS_WorldTransformSignal{});
            } else {
                RS_THROW(RS_SerializationException("Unknown signal type [{}]", type));
            }
        }
        object_num += RIndex(out[i].records.size() + out[i].signals.size());
    }
    // Only ever grows, since shrinking frees the memory the records of the step before are laid
    // over, and a caller still reading them would be reading memory the provider gave away.
    if (object_num > _unpacked_memory.size()) _unpacked_memory.resize(object_num);

    RIndex index = 0;
    for (RS_WorldController &controller : out) {
        for (RS_WorldRecordVariant &record : controller.records) {
            _allocateAndUnpackRecord(unpacker, index++, record);
        }
        for (RS_WorldSignalVariant &signal : controller.signals) {
            _allocateAndUnpackSignal(unpacker, index++, signal);
        }
    }

    // Every camera stream is decoded at once, after every field has been read, since an unpacker
    // loads its fields one at a time.
    std::vector<std::string> stream_name;
    std::vector<RS_MemoryPtr> stream_rgb;
    std::vector<RSize> stream_width;
    std::vector<RSize> stream_height;
    index = 0;
    for (RS_WorldController &controller : out) {
        for (RS_WorldRecordVariant &record : controller.records) {
            if (record.is<RS_WorldCameraPerspectiveRecord>()) {
                auto &r = record.as<RS_WorldCameraPerspectiveRecord>();
                if (r.is_valid && _isVideoEncoded(r.width, r.height)) {
                    stream_name.push_back(_getFieldName("r", index, 1));
                    stream_rgb.push_back(r.rgb.root);
                    stream_width.push_back(r.width);
                    stream_height.push_back(r.height);
                }
            } else if (record.is<RS_WorldCameraStereoRecord>()) {
                auto &r = record.as<RS_WorldCameraStereoRecord>();
                if (r.is_valid && _isVideoEncoded(r.width, r.height)) {
                    stream_name.push_back(_getFieldName("r", index, 1));
                    stream_rgb.push_back(r.left_rgb.root);
                    stream_width.push_back(r.width);
                    stream_height.push_back(r.height);
                    stream_name.push_back(_getFieldName("r", index, 2));
                    stream_rgb.push_back(r.right_rgb.root);
                    stream_width.push_back(r.width);
                    stream_height.push_back(r.height);
                }
            }
            index++;
        }
        index += RIndex(controller.signals.size());
    }

    // Ensure video decoders exists per stream.
    for (RIndex i = 0; i < RIndex(stream_name.size()); i++) {
        if (_video_decoders.find(stream_name[i]) == _video_decoders.end()) {
            _video_decoders.emplace(
                stream_name[i],
                RS_RemoteControlVideoDecoder(
                    "av1", stream_width[i], stream_height[i], _video_encode_thread_num
                )
            );
        }
    }

    _pool
        .submitLoop(
            0,
            RIndex(stream_name.size()),
            [&](RIndex i) { _decodeCameraRGB(stream_name[i], stream_rgb[i]); }
        )
        .wait();

    std::unordered_set<std::string> camera_rgb_field_names(stream_name.begin(), stream_name.end());
    _closeUnusedVideoStreams(camera_rgb_field_names);
}

void RS_RemoteControlCodec::_packRecord(
    RS_FastPacker &packer,
    RIndex index,
    const RS_WorldRecordVariant &record
) {
    record.visit([&](const auto &r) {
        using T = std::decay_t<decltype(r)>;
        if constexpr (std::is_same_v<T, RS_WorldStructureVoxelRecord>) {
            RS_WorldStructureVoxelRecordMetaData metadata;
            _packGroup(
                packer,
                "r",
                index,
                metadata,
                r,
                {{&metadata.voxels, r.voxels.root},
                 {&metadata.links, r.links.root},
                 {&metadata.rigid_bodies, r.rigid_bodies.root},
                 {&metadata.joints, r.joints.root}}
            );
        } else if constexpr (std::is_same_v<T, RS_WorldCameraPerspectiveRecord>) {
            RS_WorldCameraPerspectiveRecordMetaData metadata;
            _packGroup(
                packer,
                "r",
                index,
                metadata,
                r,
                {{&metadata.rgb, r.rgb.root},
                 {&metadata.depth, r.depth.root},
                 {&metadata.normal, r.normal.root},
                 {&metadata.motion, r.motion.root},
                 {&metadata.entity_info, r.entity_info.root},
                 {&metadata.camera_state, r.camera_state.root}}
            );
        } else if constexpr (std::is_same_v<T, RS_WorldCameraStereoRecord>) {
            RS_WorldCameraStereoRecordMetaData metadata;
            _packGroup(
                packer,
                "r",
                index,
                metadata,
                r,
                {{&metadata.left_rgb, r.left_rgb.root},
                 {&metadata.right_rgb, r.right_rgb.root},
                 {&metadata.left_depth, r.left_depth.root},
                 {&metadata.right_depth, r.right_depth.root},
                 {&metadata.left_normal, r.left_normal.root},
                 {&metadata.right_normal, r.right_normal.root},
                 {&metadata.left_motion, r.left_motion.root},
                 {&metadata.right_motion, r.right_motion.root},
                 {&metadata.left_entity_info, r.left_entity_info.root},
                 {&metadata.right_entity_info, r.right_entity_info.root},
                 {&metadata.left_camera_state, r.left_camera_state.root},
                 {&metadata.right_camera_state, r.right_camera_state.root}}
            );
        } else if constexpr (std::is_same_v<T, RS_WorldRaySensorRecord>) {
            RS_WorldRaySensorRecordMetaData metadata;
            _packGroup(
                packer,
                "r",
                index,
                metadata,
                r,
                {{&metadata.hit, r.hit.root},
                 {&metadata.entity_info, r.entity_info.root},
                 {&metadata.entity_detail, r.entity_detail.root},
                 {&metadata.material, r.material.root},
                 {&metadata.normal, r.normal.root},
                 {&metadata.velocity, r.velocity.root},
                 {&metadata.sensor_state, r.sensor_state.root}}
            );
        } else if constexpr (std::is_same_v<T, RS_WorldIntersectRegionRecord>) {
            RS_WorldIntersectRegionRecordMetaData metadata;
            _packGroup(
                packer, "r", index, metadata, r, {{&metadata.memberships, r.memberships.root}}
            );
        }
    });
}

void RS_RemoteControlCodec::_unpackRecord(
    const RS_FastUnpacker &unpacker,
    RIndex index,
    RS_WorldRecordVariant &record
) {
    record.visit([&](auto &r) {
        using T = std::decay_t<decltype(r)>;
        if constexpr (std::is_same_v<T, RS_WorldStructureVoxelRecord>) {
            RS_WorldStructureVoxelRecordMetaData metadata;
            _unpackMetaData(unpacker, _getMetaDataFieldName("r", index), metadata);
            _unpackGroup(
                unpacker,
                metadata,
                r,
                {{&metadata.voxels, r.voxels.root},
                 {&metadata.links, r.links.root},
                 {&metadata.rigid_bodies, r.rigid_bodies.root},
                 {&metadata.joints, r.joints.root}}
            );
        } else if constexpr (std::is_same_v<T, RS_WorldCameraPerspectiveRecord>) {
            RS_WorldCameraPerspectiveRecordMetaData metadata;
            _unpackMetaData(unpacker, _getMetaDataFieldName("r", index), metadata);
            _unpackGroup(
                unpacker,
                metadata,
                r,
                {{&metadata.rgb, r.rgb.root},
                 {&metadata.depth, r.depth.root},
                 {&metadata.normal, r.normal.root},
                 {&metadata.motion, r.motion.root},
                 {&metadata.entity_info, r.entity_info.root},
                 {&metadata.camera_state, r.camera_state.root}}
            );
        } else if constexpr (std::is_same_v<T, RS_WorldCameraStereoRecord>) {
            RS_WorldCameraStereoRecordMetaData metadata;
            _unpackMetaData(unpacker, _getMetaDataFieldName("r", index), metadata);
            _unpackGroup(
                unpacker,
                metadata,
                r,
                {{&metadata.left_rgb, r.left_rgb.root},
                 {&metadata.right_rgb, r.right_rgb.root},
                 {&metadata.left_depth, r.left_depth.root},
                 {&metadata.right_depth, r.right_depth.root},
                 {&metadata.left_normal, r.left_normal.root},
                 {&metadata.right_normal, r.right_normal.root},
                 {&metadata.left_motion, r.left_motion.root},
                 {&metadata.right_motion, r.right_motion.root},
                 {&metadata.left_entity_info, r.left_entity_info.root},
                 {&metadata.right_entity_info, r.right_entity_info.root},
                 {&metadata.left_camera_state, r.left_camera_state.root},
                 {&metadata.right_camera_state, r.right_camera_state.root}}
            );
        } else if constexpr (std::is_same_v<T, RS_WorldRaySensorRecord>) {
            RS_WorldRaySensorRecordMetaData metadata;
            _unpackMetaData(unpacker, _getMetaDataFieldName("r", index), metadata);
            _unpackGroup(
                unpacker,
                metadata,
                r,
                {{&metadata.hit, r.hit.root},
                 {&metadata.entity_info, r.entity_info.root},
                 {&metadata.entity_detail, r.entity_detail.root},
                 {&metadata.material, r.material.root},
                 {&metadata.normal, r.normal.root},
                 {&metadata.velocity, r.velocity.root},
                 {&metadata.sensor_state, r.sensor_state.root}}
            );
        } else if constexpr (std::is_same_v<T, RS_WorldIntersectRegionRecord>) {
            RS_WorldIntersectRegionRecordMetaData metadata;
            _unpackMetaData(unpacker, _getMetaDataFieldName("r", index), metadata);
            _unpackGroup(unpacker, metadata, r, {{&metadata.memberships, r.memberships.root}});
        }
    });
}

void RS_RemoteControlCodec::_allocateAndUnpackRecord(
    const RS_FastUnpacker &unpacker,
    RIndex index,
    RS_WorldRecordVariant &record
) {
    record.visit([&](auto &r) {
        using T = std::decay_t<decltype(r)>;
        if constexpr (std::is_same_v<T, RS_WorldStructureVoxelRecord>) {
            RS_WorldStructureVoxelRecordMetaData metadata;
            _unpackMetaData(unpacker, _getMetaDataFieldName("r", index), metadata);
            metadata.toData(_getUnpackedMemory(index, metadata.required_memory_size), r);
        } else if constexpr (std::is_same_v<T, RS_WorldCameraPerspectiveRecord>) {
            RS_WorldCameraPerspectiveRecordMetaData metadata;
            _unpackMetaData(unpacker, _getMetaDataFieldName("r", index), metadata);
            metadata.toData(_getUnpackedMemory(index, metadata.required_memory_size), r);
        } else if constexpr (std::is_same_v<T, RS_WorldCameraStereoRecord>) {
            RS_WorldCameraStereoRecordMetaData metadata;
            _unpackMetaData(unpacker, _getMetaDataFieldName("r", index), metadata);
            metadata.toData(_getUnpackedMemory(index, metadata.required_memory_size), r);
        } else if constexpr (std::is_same_v<T, RS_WorldRaySensorRecord>) {
            RS_WorldRaySensorRecordMetaData metadata;
            _unpackMetaData(unpacker, _getMetaDataFieldName("r", index), metadata);
            metadata.toData(_getUnpackedMemory(index, metadata.required_memory_size), r);
        } else if constexpr (std::is_same_v<T, RS_WorldIntersectRegionRecord>) {
            RS_WorldIntersectRegionRecordMetaData metadata;
            _unpackMetaData(unpacker, _getMetaDataFieldName("r", index), metadata);
            metadata.toData(_getUnpackedMemory(index, metadata.required_memory_size), r);
        }
    });
    _unpackRecord(unpacker, index, record);
}

void RS_RemoteControlCodec::_packSignal(
    RS_FastPacker &packer,
    RIndex index,
    const RS_WorldSignalVariant &signal
) {
    signal.visit([&](const auto &g) {
        using T = std::decay_t<decltype(g)>;
        if constexpr (std::is_same_v<T, RS_WorldStructureVoxelSignal>) {
            RS_WorldStructureVoxelSignalMetaData metadata;
            _packGroup(
                packer,
                "s",
                index,
                metadata,
                g,
                {{&metadata.expansion_signals, g.expansion_signals.root},
                 {&metadata.hinge_signals, g.hinge_signals.root},
                 {&metadata.prismatic_signals, g.prismatic_signals.root}}
            );
        } else if constexpr (std::is_same_v<T, RS_WorldCameraPerspectiveSignal>) {
            RS_WorldCameraPerspectiveSignalMetaData metadata;
            _packGroup(
                packer,
                "s",
                index,
                metadata,
                g,
                {{&metadata.position_signals, g.position_signals.root},
                 {&metadata.orientation_signals, g.orientation_signals.root},
                 {&metadata.optics_signals, g.optics_signals.root}}
            );
        } else if constexpr (std::is_same_v<T, RS_WorldCameraStereoSignal>) {
            RS_WorldCameraStereoSignalMetaData metadata;
            _packGroup(
                packer,
                "s",
                index,
                metadata,
                g,
                {{&metadata.left_position_signals, g.left_position_signals.root},
                 {&metadata.right_position_signals, g.right_position_signals.root},
                 {&metadata.left_orientation_signals, g.left_orientation_signals.root},
                 {&metadata.right_orientation_signals, g.right_orientation_signals.root},
                 {&metadata.left_optics_signals, g.left_optics_signals.root},
                 {&metadata.right_optics_signals, g.right_optics_signals.root}}
            );
        } else if constexpr (std::is_same_v<T, RS_WorldRaySensorSignal>) {
            RS_WorldRaySensorSignalMetaData metadata;
            _packGroup(
                packer,
                "s",
                index,
                metadata,
                g,
                {{&metadata.position_signals, g.position_signals.root},
                 {&metadata.orientation_signals, g.orientation_signals.root}}
            );
        } else if constexpr (std::is_same_v<T, RS_WorldForceSignal>) {
            RS_WorldForceSignalMetaData metadata;
            _packGroup(
                packer, "s", index, metadata, g, {{&metadata.force_signals, g.force_signals.root}}
            );
        } else if constexpr (std::is_same_v<T, RS_WorldTorqueSignal>) {
            RS_WorldTorqueSignalMetaData metadata;
            _packGroup(
                packer, "s", index, metadata, g, {{&metadata.torque_signals, g.torque_signals.root}}
            );
        } else if constexpr (std::is_same_v<T, RS_WorldTransformSignal>) {
            RS_WorldTransformSignalMetaData metadata;
            _packGroup(
                packer,
                "s",
                index,
                metadata,
                g,
                {{&metadata.translation_signals, g.translation_signals.root},
                 {&metadata.rotation_signals, g.rotation_signals.root}}
            );
        }
    });
}

void RS_RemoteControlCodec::_unpackSignal(
    const RS_FastUnpacker &unpacker,
    RIndex index,
    RS_WorldSignalVariant &signal
) {
    signal.visit([&](auto &g) {
        using T = std::decay_t<decltype(g)>;
        if constexpr (std::is_same_v<T, RS_WorldStructureVoxelSignal>) {
            RS_WorldStructureVoxelSignalMetaData metadata;
            _unpackMetaData(unpacker, _getMetaDataFieldName("s", index), metadata);
            _unpackGroup(
                unpacker,
                metadata,
                g,
                {{&metadata.expansion_signals, g.expansion_signals.root},
                 {&metadata.hinge_signals, g.hinge_signals.root},
                 {&metadata.prismatic_signals, g.prismatic_signals.root}}
            );
        } else if constexpr (std::is_same_v<T, RS_WorldCameraPerspectiveSignal>) {
            RS_WorldCameraPerspectiveSignalMetaData metadata;
            _unpackMetaData(unpacker, _getMetaDataFieldName("s", index), metadata);
            _unpackGroup(
                unpacker,
                metadata,
                g,
                {{&metadata.position_signals, g.position_signals.root},
                 {&metadata.orientation_signals, g.orientation_signals.root},
                 {&metadata.optics_signals, g.optics_signals.root}}
            );
        } else if constexpr (std::is_same_v<T, RS_WorldCameraStereoSignal>) {
            RS_WorldCameraStereoSignalMetaData metadata;
            _unpackMetaData(unpacker, _getMetaDataFieldName("s", index), metadata);
            _unpackGroup(
                unpacker,
                metadata,
                g,
                {{&metadata.left_position_signals, g.left_position_signals.root},
                 {&metadata.right_position_signals, g.right_position_signals.root},
                 {&metadata.left_orientation_signals, g.left_orientation_signals.root},
                 {&metadata.right_orientation_signals, g.right_orientation_signals.root},
                 {&metadata.left_optics_signals, g.left_optics_signals.root},
                 {&metadata.right_optics_signals, g.right_optics_signals.root}}
            );
        } else if constexpr (std::is_same_v<T, RS_WorldRaySensorSignal>) {
            RS_WorldRaySensorSignalMetaData metadata;
            _unpackMetaData(unpacker, _getMetaDataFieldName("s", index), metadata);
            _unpackGroup(
                unpacker,
                metadata,
                g,
                {{&metadata.position_signals, g.position_signals.root},
                 {&metadata.orientation_signals, g.orientation_signals.root}}
            );
        } else if constexpr (std::is_same_v<T, RS_WorldForceSignal>) {
            RS_WorldForceSignalMetaData metadata;
            _unpackMetaData(unpacker, _getMetaDataFieldName("s", index), metadata);
            _unpackGroup(unpacker, metadata, g, {{&metadata.force_signals, g.force_signals.root}});
        } else if constexpr (std::is_same_v<T, RS_WorldTorqueSignal>) {
            RS_WorldTorqueSignalMetaData metadata;
            _unpackMetaData(unpacker, _getMetaDataFieldName("s", index), metadata);
            _unpackGroup(
                unpacker, metadata, g, {{&metadata.torque_signals, g.torque_signals.root}}
            );
        } else if constexpr (std::is_same_v<T, RS_WorldTransformSignal>) {
            RS_WorldTransformSignalMetaData metadata;
            _unpackMetaData(unpacker, _getMetaDataFieldName("s", index), metadata);
            _unpackGroup(
                unpacker,
                metadata,
                g,
                {{&metadata.translation_signals, g.translation_signals.root},
                 {&metadata.rotation_signals, g.rotation_signals.root}}
            );
        }
    });
}

void RS_RemoteControlCodec::_allocateAndUnpackSignal(
    const RS_FastUnpacker &unpacker,
    RIndex index,
    RS_WorldSignalVariant &signal
) {
    signal.visit([&](auto &g) {
        using T = std::decay_t<decltype(g)>;
        if constexpr (std::is_same_v<T, RS_WorldStructureVoxelSignal>) {
            RS_WorldStructureVoxelSignalMetaData metadata;
            _unpackMetaData(unpacker, _getMetaDataFieldName("s", index), metadata);
            metadata.toData(_getUnpackedMemory(index, metadata.required_memory_size), g);
        } else if constexpr (std::is_same_v<T, RS_WorldCameraPerspectiveSignal>) {
            RS_WorldCameraPerspectiveSignalMetaData metadata;
            _unpackMetaData(unpacker, _getMetaDataFieldName("s", index), metadata);
            metadata.toData(_getUnpackedMemory(index, metadata.required_memory_size), g);
        } else if constexpr (std::is_same_v<T, RS_WorldCameraStereoSignal>) {
            RS_WorldCameraStereoSignalMetaData metadata;
            _unpackMetaData(unpacker, _getMetaDataFieldName("s", index), metadata);
            metadata.toData(_getUnpackedMemory(index, metadata.required_memory_size), g);
        } else if constexpr (std::is_same_v<T, RS_WorldRaySensorSignal>) {
            RS_WorldRaySensorSignalMetaData metadata;
            _unpackMetaData(unpacker, _getMetaDataFieldName("s", index), metadata);
            metadata.toData(_getUnpackedMemory(index, metadata.required_memory_size), g);
        } else if constexpr (std::is_same_v<T, RS_WorldForceSignal>) {
            RS_WorldForceSignalMetaData metadata;
            _unpackMetaData(unpacker, _getMetaDataFieldName("s", index), metadata);
            metadata.toData(_getUnpackedMemory(index, metadata.required_memory_size), g);
        } else if constexpr (std::is_same_v<T, RS_WorldTorqueSignal>) {
            RS_WorldTorqueSignalMetaData metadata;
            _unpackMetaData(unpacker, _getMetaDataFieldName("s", index), metadata);
            metadata.toData(_getUnpackedMemory(index, metadata.required_memory_size), g);
        } else if constexpr (std::is_same_v<T, RS_WorldTransformSignal>) {
            RS_WorldTransformSignalMetaData metadata;
            _unpackMetaData(unpacker, _getMetaDataFieldName("s", index), metadata);
            metadata.toData(_getUnpackedMemory(index, metadata.required_memory_size), g);
        }
    });
    _unpackSignal(unpacker, index, signal);
}

template <typename MetaData, typename Data>
void RS_RemoteControlCodec::_packGroup(
    RS_FastPacker &packer,
    const std::string_view &prefix,
    RIndex index,
    MetaData &metadata,
    const Data &data,
    std::initializer_list<Object> objects
) {
    metadata.fromData(data);
    if (metadata.is_valid) {
        if (!_is_encoding_enabled && data.is_contiguous) {
            // One section holds the root and every object, so they all name the one field it was
            // stored in.
            std::string name = _getFieldName(prefix, index);
            metadata.field_name = name;
            for (const Object &object : objects) object.info->field_name = name;
            _packObject(packer, name, data.root);
        } else {
            RBigSize head_size = 0;
            if constexpr (std::is_base_of_v<RS_WorldRootRecord, Data>) {
                head_size = RS_WorldRootRecord::getRequiredMemorySize();
            } else {
                head_size = RS_WorldRootSignal::getRequiredMemorySize();
            }
            if (head_size > 0) {
                metadata.field_name = _getFieldName(prefix, index, 0);
                _packObject(packer, metadata.field_name, data.root.slice(0, head_size));
            }
            RIndex object_index = 0;
            for (const Object &object : objects) {
                RIndex i = object_index++;
                if (object.memory.empty()) continue;
                object.info->field_name = _getFieldName(prefix, index, i + 1);

                // A camera holds its color streams first, so those are the ones the video encoder
                // may have taken.
                bool is_rgb = false;
                if constexpr (std::is_same_v<Data, RS_WorldCameraPerspectiveRecord>) {
                    is_rgb = i == 0;
                } else if constexpr (std::is_same_v<Data, RS_WorldCameraStereoRecord>) {
                    is_rgb = i < 2;
                }
                if constexpr (std::is_base_of_v<RS_WorldCameraRecordBase, Data>) {
                    if (is_rgb && _isVideoEncoded(data.width, data.height)) {
                        _packCameraRGB(packer, object.info->field_name);
                        continue;
                    }
                }
                _packObject(packer, object.info->field_name, object.memory);
            }
        }
    }
    _packMetaData(packer, _getMetaDataFieldName(prefix, index), metadata);
}

template <typename MetaData, typename Data>
void RS_RemoteControlCodec::_unpackGroup(
    const RS_FastUnpacker &unpacker,
    MetaData &metadata,
    Data &data,
    std::initializer_list<Object> objects
) {
    if (!metadata.is_valid) return;

    // Every object sharing the root's field means one section holds them all.
    if (objects.size() > 0 && !metadata.field_name.empty() &&
        objects.begin()->info->field_name == metadata.field_name) {
        _unpackObject(unpacker, metadata.field_name, data.root);
        return;
    }

    if (!metadata.field_name.empty()) {
        RBigSize head_size = 0;
        if constexpr (std::is_base_of_v<RS_WorldRootRecord, Data>) {
            head_size = RS_WorldRootRecord::getRequiredMemorySize();
        } else {
            head_size = RS_WorldRootSignal::getRequiredMemorySize();
        }
        _unpackObject(unpacker, metadata.field_name, data.root.slice(0, head_size));
    }
    RIndex object_index = 0;
    for (const Object &object : objects) {
        RIndex i = object_index++;
        if (object.info->field_name.empty()) continue;

        bool is_rgb = false;
        if constexpr (std::is_same_v<Data, RS_WorldCameraPerspectiveRecord>) {
            is_rgb = i == 0;
        } else if constexpr (std::is_same_v<Data, RS_WorldCameraStereoRecord>) {
            is_rgb = i < 2;
        }
        if constexpr (std::is_base_of_v<RS_WorldCameraRecordBase, Data>) {
            if (is_rgb && _isVideoEncoded(data.width, data.height)) {
                _unpackCameraRGB(unpacker, object.info->field_name);
                continue;
            }
        }
        _unpackObject(unpacker, object.info->field_name, object.memory);
    }
}

template <typename MetaData>
void RS_RemoteControlCodec::_packMetaData(
    RS_FastPacker &packer,
    const std::string &name,
    MetaData &metadata
) {
    RS_NdMemory<RByte> bytes(RBigSize(0), _host_provider, true);
    RS_FastSerializer serializer{RS_FastSerializationContainer(bytes)};
    serializer("metadata", metadata);
    packer.addField(name, bytes);
}

template <typename MetaData>
void RS_RemoteControlCodec::_unpackMetaData(
    const RS_FastUnpacker &unpacker,
    const std::string &name,
    MetaData &metadata
) {
    RS_MemoryPtr field = unpacker.getField(name);
    RS_FastDeserializer deserializer;
    deserializer.setData(RS_BytesView(field.as<RByte>(), field.size()));
    deserializer("metadata", metadata);
}

void RS_RemoteControlCodec::_packObject(
    RS_FastPacker &packer,
    const std::string &name,
    const RS_MemoryPtr &memory
) {
    if (memory.empty()) return;
    RSE_FastPackingCompressionMethod method = _is_encoding_enabled
                                                  ? RSE_FAST_PACKING_COMPRESSION_METHOD_ZSTD
                                                  : RSE_FAST_PACKING_COMPRESSION_METHOD_NONE;
    RSE_FastPackingCompressionFilter filter = _is_encoding_enabled
                                                  ? RSE_FAST_PACKING_COMPRESSION_FILTER_SHUFFLE
                                                  : RSE_FAST_PACKING_COMPRESSION_FILTER_NONE;
    packer.addField(name, RS_NdMemory<RByte>(memory, memory.size(), false), method, filter);
}

void RS_RemoteControlCodec::_unpackObject(
    const RS_FastUnpacker &unpacker,
    const std::string &name,
    const RS_MemoryPtr &memory
) {
    if (memory.empty() || !unpacker.hasField(name)) return;
    RS_MemoryPtr field = unpacker.getField(name);
    if (field.size() != memory.size()) {
        RS_THROW(RS_SerializationException(
            "Field [{}] carries {} bytes, expected {}", name, field.size(), memory.size()
        ));
    }
    memory.copyFrom(field, field.size());
}

void RS_RemoteControlCodec::_encodeCameraRGB(
    const std::string &camera_rgb_field_name,
    const RS_MemoryPtr &rgb
) {
    _video_encoders.at(camera_rgb_field_name).encode(rgb, _video_packets.at(camera_rgb_field_name));
}

void RS_RemoteControlCodec::_packCameraRGB(
    RS_FastPacker &packer,
    const std::string &camera_rgb_field_name
) {
    packer.addField(camera_rgb_field_name, _video_packets[camera_rgb_field_name]);
}

void RS_RemoteControlCodec::_unpackCameraRGB(
    const RS_FastUnpacker &unpacker,
    const std::string &camera_rgb_field_name
) {
    auto entry = _video_packets.find(camera_rgb_field_name);
    if (entry == _video_packets.end()) {
        entry = _video_packets.emplace(camera_rgb_field_name, RS_NdMemory<RByte>(0, _host_provider))
                    .first;
    }
    RS_NdMemory<RByte> &packet = entry->second;
    if (!unpacker.hasField(camera_rgb_field_name)) {
        packet.resize(0, false);
        return;
    }
    RS_MemoryPtr field = unpacker.getField(camera_rgb_field_name);
    packet.resize(field.size(), false);
    if (!field.empty()) packet.toMemoryPtr().copyFrom(field, field.size());
}

void RS_RemoteControlCodec::_decodeCameraRGB(
    const std::string &camera_rgb_field_name,
    const RS_MemoryPtr &rgb
) {
    _video_decoders.at(camera_rgb_field_name)
        .decode(_video_packets.at(camera_rgb_field_name).toMemoryPtr(), rgb);
}

RS_MemoryPtr
RS_RemoteControlCodec::_getUnpackedMemory(RIndex index, RBigSize required_memory_size) {
    if (required_memory_size == 0) return {};
    RS_NdMemory<RByte> &memory = _unpacked_memory[index];
    if (memory.size() != required_memory_size) {
        memory = RS_NdMemory<RByte>(required_memory_size, _host_provider, true);
    }
    return memory.toMemoryPtr();
}

bool RS_RemoteControlCodec::_isVideoEncoded(RSize width, RSize height) const {
    return _is_encoding_enabled && RBigSize(width) * height > RBigSize(_video_encode_min_pixel_num);
}

void RS_RemoteControlCodec::_closeUnusedVideoStreams(
    const std::unordered_set<std::string> &camera_rgb_field_names
) {
    for (auto it = _video_encoders.begin(); it != _video_encoders.end();) {
        it = camera_rgb_field_names.count(it->first) == 0 ? _video_encoders.erase(it)
                                                          : std::next(it);
    }
    for (auto it = _video_decoders.begin(); it != _video_decoders.end();) {
        it = camera_rgb_field_names.count(it->first) == 0 ? _video_decoders.erase(it)
                                                          : std::next(it);
    }
    for (auto it = _video_packets.begin(); it != _video_packets.end();) {
        it = camera_rgb_field_names.count(it->first) == 0 ? _video_packets.erase(it)
                                                          : std::next(it);
    }
}

std::string
RS_RemoteControlCodec::_getMetaDataFieldName(const std::string_view &prefix, RIndex index) {
    return format("m_{}{}", prefix, index);
}

std::string RS_RemoteControlCodec::_getFieldName(const std::string_view &prefix, RIndex index) {
    return format("{}{}", prefix, index);
}

std::string RS_RemoteControlCodec::_getFieldName(
    const std::string_view &prefix,
    RIndex index,
    RIndex object_index
) {
    return format("{}{}_f{}", prefix, index, object_index);
}

}  // namespace rise
