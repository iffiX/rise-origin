// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_REMOTE_CONTROL_VIDEO_CODEC_H
#define RS_REMOTE_CONTROL_VIDEO_CODEC_H

#include <memory>
#include <string>

#include "rise_origin/rsc/rsc_simulation.h"
#include "rise_origin/utils/concurrency/rs_thread_pool.h"
#include "rise_origin/utils/memory/rs_memory.h"
#include "rise_origin/utils/memory/rs_nd_memory.h"
#include "rise_origin/utils/rs_def.h"
#include "rise_origin/utils/rs_exception.h"

struct EbComponentType;
struct EbBufferHeaderType;
struct EbSvtIOFormat;
typedef struct Dav1dContext Dav1dContext;

namespace rise {

/**
 * @brief Encodes the rgb frames of one camera as an AV1 stream.
 */
class RS_RemoteControlVideoEncoder {
   public:
    RS_RemoteControlVideoEncoder(
        const rsc::RSC_SimulationRemoteVideoEncoderVariant &config,
        RSize width,
        RSize height
    );

    RS_RemoteControlVideoEncoder(const RS_RemoteControlVideoEncoder &) = delete;
    RS_RemoteControlVideoEncoder &operator=(const RS_RemoteControlVideoEncoder &) = delete;
    RS_RemoteControlVideoEncoder(RS_RemoteControlVideoEncoder &&other) noexcept;
    RS_RemoteControlVideoEncoder &operator=(RS_RemoteControlVideoEncoder &&other) noexcept;

    ~RS_RemoteControlVideoEncoder();

    /**
     * @brief Encodes one rgb frame into a packet.
     */
    void encode(const RS_MemoryPtr &rgb, RS_NdMemory<RByte> &out);

    /**
     * @brief Returns the coding method the encoder writes, which is av1.
     */
    [[nodiscard]] std::string getMethod() const;

   private:
    /// Frame width in pixels.
    RSize _width = 0;

    /// Frame height in pixels.
    RSize _height = 0;

    /// Threads the color conversion runs on.
    std::unique_ptr<RS_ThreadPool> _pool;

    /// Opened encoder.
    EbComponentType *_handle = nullptr;

    /// Reused input header.
    EbBufferHeaderType *_input = nullptr;

    /// Reused input planes.
    EbSvtIOFormat *_input_picture = nullptr;

    /// Memory holding the y, cb, and cr planes of one converted frame.
    RS_NdMemory<RByte> _yuv;

    /// Whether the sequence header has gone out.
    bool _is_stream_header_sent = false;

    /// Sequence header of the stream.
    RS_NdMemory<RByte> _stream_header;

    /// Place of the next frame in the stream.
    RBigIndex _frame_index = 0;

    /**
     * @brief Converts the rgb frame into the staging planes, at BT.709 studio range.
     */
    void _convertRGBToYUV(const RS_MemoryPtr &rgb);
};

/**
 * @brief Decodes the AV1 stream of one camera back into rgb frames.
 */
class RS_RemoteControlVideoDecoder {
   public:
    RS_RemoteControlVideoDecoder(
        const std::string &method,
        RSize width,
        RSize height,
        RSize thread_num = 0
    );

    RS_RemoteControlVideoDecoder(const RS_RemoteControlVideoDecoder &) = delete;
    RS_RemoteControlVideoDecoder &operator=(const RS_RemoteControlVideoDecoder &) = delete;
    RS_RemoteControlVideoDecoder(RS_RemoteControlVideoDecoder &&other) noexcept;
    RS_RemoteControlVideoDecoder &operator=(RS_RemoteControlVideoDecoder &&other) noexcept;

    ~RS_RemoteControlVideoDecoder();

    /**
     * @brief Decodes one packet into an rgb frame.
     */
    void decode(const RS_MemoryPtr &in, const RS_MemoryPtr &rgb);

   private:
    /// Frame width in pixels.
    RSize _width = 0;

    /// Frame height in pixels.
    RSize _height = 0;

    /// Threads the color conversion runs on.
    std::unique_ptr<RS_ThreadPool> _pool;

    /// Opened decoder.
    Dav1dContext *_context = nullptr;

    /**
     * @brief Converts the decoded planes into the rgb frame, at BT.709 studio range.
     */
    void _convertYUVToRGB(
        const RByte *y,
        const RByte *cb,
        const RByte *cr,
        RBigSize y_stride,
        RBigSize chroma_stride,
        const RS_MemoryPtr &rgb
    );
};

}  // namespace rise

#endif  // RS_REMOTE_CONTROL_VIDEO_CODEC_H
