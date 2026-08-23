// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rs_remote_control_video_codec.h"

#include <EbSvtAv1Enc.h>
#include <dav1d/dav1d.h>

#include <cstring>
#include <utility>

#include "rise_origin/utils/math/rs_color.h"

namespace rise {

namespace {

/// Core counts SVT-AV1 itself reads a parallelism level from, indexed by that level.
const RSize PARALLEL_LEVEL_CORE_NUM[] = {0, 1, 2, 5, 11, 23, 47};

/// Returns the parallelism level that assumes no more machine than the given threads.
RSize getParallelLevel(RSize thread_num) {
    if (thread_num == 0) return 0;
    for (RSize level = 1; level < 6; level++) {
        if (thread_num <= PARALLEL_LEVEL_CORE_NUM[level]) return level;
    }
    return 6;
}

/// Throws when an encoder call did not succeed.
void checkEncoderStatus(EbErrorType status, const std::string &what) {
    if (status != EB_ErrorNone) {
        RS_THROW(RS_ExecutionException("Cannot {} ({})", what, RIndex(status)));
    }
}

}  // namespace

RS_RemoteControlVideoEncoder::RS_RemoteControlVideoEncoder(
    const rsc::RSC_SimulationRemoteVideoEncoderVariant &config,
    RSize width,
    RSize height
)
    : _width(width), _height(height) {
    // Chroma is shared by every two by two block of pixels, so an odd side has no whole block.
    if (_width % 2 != 0 || _height % 2 != 0) {
        RS_THROW(RS_InvalidCharacterizationException(
            "Camera is {}x{}, and an av1 stream needs both sides even", _width, _height
        ));
    }

    const auto &settings = config.as<rsc::RSC_SimulationRemoteVideoEncoderSoftwareAv1>();
    _pool = std::make_unique<RS_ThreadPool>(settings.thread_num);

    EbSvtAv1EncConfiguration parameter;
    checkEncoderStatus(svt_av1_enc_init_handle(&_handle, &parameter), "take an av1 encoder handle");

    parameter.source_width = uint32_t(_width);
    parameter.source_height = uint32_t(_height);
    parameter.encoder_bit_depth = 8;
    parameter.enc_mode = int8_t(settings.preset);
    parameter.lossless = settings.is_lossless;
    parameter.level_of_parallelism = uint32_t(getParallelLevel(settings.thread_num));

    // One frame in gives one packet out, which is what makes get_packet below blocking rather
    // than a queue that has to be drained.
    parameter.pred_structure = LOW_DELAY;
    parameter.rate_control_mode = SVT_AV1_RC_MODE_CBR;
    parameter.target_bit_rate = uint32_t(settings.bitrate);

    // Tag the stream with the matrix the conversion below uses, so a decoder undoes what we did.
    parameter.color_primaries = EB_CICP_CP_BT_709;
    parameter.transfer_characteristics = EB_CICP_TC_BT_709;
    parameter.matrix_coefficients = EB_CICP_MC_BT_709;
    parameter.color_range = EB_CR_STUDIO_RANGE;

    checkEncoderStatus(
        svt_av1_enc_set_parameter(_handle, &parameter), "set the av1 encoder parameters"
    );
    checkEncoderStatus(svt_av1_enc_init(_handle), "start the av1 encoder");

    // The sequence header describes the stream, so a decoder cannot read a frame without it.
    EbBufferHeaderType *stream_header = nullptr;
    checkEncoderStatus(
        svt_av1_enc_stream_header(_handle, &stream_header), "read the av1 sequence header"
    );
    _stream_header.resize(RBigSize(stream_header->n_filled_len), false);
    _stream_header.writeSlice(
        reinterpret_cast<const RByte *>(stream_header->p_buffer),
        RBigSize(stream_header->n_filled_len),
        0
    );
    svt_av1_enc_stream_header_release(stream_header);

    RBigSize luma_size = RBigSize(_width) * _height;
    RBigSize chroma_size = luma_size / 4;
    _yuv.resize(luma_size + chroma_size * 2, false);

    _input_picture = new EbSvtIOFormat{};
    _input_picture->luma = _yuv.toMemoryPtr().as<RByte>();
    _input_picture->cb = _input_picture->luma + luma_size;
    _input_picture->cr = _input_picture->cb + chroma_size;
    _input_picture->y_stride = uint32_t(_width);
    _input_picture->cb_stride = uint32_t(_width / 2);
    _input_picture->cr_stride = uint32_t(_width / 2);

    _input = new EbBufferHeaderType{};
    _input->size = sizeof(EbBufferHeaderType);
    _input->p_buffer = reinterpret_cast<RByte *>(_input_picture);
    _input->n_filled_len = uint32_t(luma_size + chroma_size * 2);
    _input->n_alloc_len = _input->n_filled_len;
    _input->pic_type = EB_AV1_INVALID_PICTURE;
}

RS_RemoteControlVideoEncoder::RS_RemoteControlVideoEncoder(
    RS_RemoteControlVideoEncoder &&other
) noexcept
    : _width(other._width),
      _height(other._height),
      _pool(std::move(other._pool)),
      _handle(std::exchange(other._handle, nullptr)),
      _input(std::exchange(other._input, nullptr)),
      _input_picture(std::exchange(other._input_picture, nullptr)),
      _yuv(std::move(other._yuv)),
      _stream_header(std::move(other._stream_header)),
      _is_stream_header_sent(other._is_stream_header_sent),
      _frame_index(other._frame_index) {}

RS_RemoteControlVideoEncoder &RS_RemoteControlVideoEncoder::operator=(
    RS_RemoteControlVideoEncoder &&other
) noexcept {
    if (this != &other) {
        if (_handle != nullptr) {
            svt_av1_enc_deinit(_handle);
            svt_av1_enc_deinit_handle(_handle);
        }
        delete _input;
        delete _input_picture;
        _width = other._width;
        _height = other._height;
        _pool = std::move(other._pool);
        _handle = std::exchange(other._handle, nullptr);
        _input = std::exchange(other._input, nullptr);
        _input_picture = std::exchange(other._input_picture, nullptr);
        _yuv = std::move(other._yuv);
        _stream_header = std::move(other._stream_header);
        _is_stream_header_sent = other._is_stream_header_sent;
        _frame_index = other._frame_index;
    }
    return *this;
}

RS_RemoteControlVideoEncoder::~RS_RemoteControlVideoEncoder() {
    if (_handle != nullptr) {
        svt_av1_enc_deinit(_handle);
        svt_av1_enc_deinit_handle(_handle);
    }
    delete _input;
    delete _input_picture;
}

void RS_RemoteControlVideoEncoder::encode(const RS_MemoryPtr &rgb, RS_NdMemory<RByte> &out) {
    RBigSize rgb_size = RBigSize(_width) * _height * RBigSize(sizeof(RColor3b));
    if (rgb.size() < rgb_size) {
        RS_THROW(RS_InvalidArgumentException("Rgb memory is smaller than one frame"));
    }
    _convertRGBToYUV(rgb);

    _input->pts = int64_t(_frame_index++);
    checkEncoderStatus(svt_av1_enc_send_picture(_handle, _input), "send a frame to the encoder");

    // A low delay encoder answers every frame, so this blocks rather than returning empty.
    EbBufferHeaderType *packet = nullptr;
    EbErrorType status = svt_av1_enc_get_packet(_handle, &packet, 0);
    if (status == EB_NoErrorEmptyQueue || packet == nullptr) {
        out.resize(0, false);
        return;
    }
    checkEncoderStatus(status, "read a packet from the encoder");

    RBigSize header_size = _is_stream_header_sent ? 0 : _stream_header.size();
    out.resize(header_size + RBigSize(packet->n_filled_len), false);
    if (header_size > 0) {
        out.writeSlice(_stream_header.toMemoryPtr().as<RByte>(), header_size, 0);
        _is_stream_header_sent = true;
    }
    out.writeSlice(
        reinterpret_cast<const RByte *>(packet->p_buffer),
        RBigSize(packet->n_filled_len),
        header_size
    );
    svt_av1_enc_release_out_buffer(&packet);
}

std::string RS_RemoteControlVideoEncoder::getMethod() const { return "av1"; }

void RS_RemoteControlVideoEncoder::_convertRGBToYUV(const RS_MemoryPtr &rgb) {
    const RColor3b *pixel = rgb.as<RColor3b>();
    RSize width = _width;
    RByte *luma = _input_picture->luma;
    RByte *cb = _input_picture->cb;
    RByte *cr = _input_picture->cr;

    // Chroma is one sample per two by two block, so rows are walked in pairs and a pair is
    // whole within one block of the loop.
    _pool
        ->submitBlocks(
            0,
            RIndex(_height / 2),
            [&](RIndex pair_start, RIndex pair_end) {
                for (RIndex pair = pair_start; pair < pair_end; pair++) {
                    RBigSize top = RBigSize(pair) * 2;
                    for (RSize column = 0; column < width; column += 2) {
                        RColor3f sum = RColor3f::zero();
                        for (RBigSize row = top; row < top + 2; row++) {
                            for (RSize side = column; side < column + 2; side++) {
                                RColor3f color = RColor3f(pixel[row * width + side]);
                                sum = sum + color;

                                // Luma keeps the full resolution, so it is written per pixel.
                                float y = 0.2126f * color.r + 0.7152f * color.g + 0.0722f * color.b;
                                luma[row * width + side] = RByte(16.0f + 219.0f * y + 0.5f);
                            }
                        }

                        // The block's four pixels share one chroma sample, so they average first.
                        RColor3f mean = sum / 4.0f;
                        float mean_y = 0.2126f * mean.r + 0.7152f * mean.g + 0.0722f * mean.b;
                        RBigSize chroma_index =
                            RBigSize(pair) * RBigSize(width / 2) + RBigSize(column / 2);
                        cb[chroma_index] =
                            RByte(128.0f + 224.0f * (mean.b - mean_y) / 1.8556f + 0.5f);
                        cr[chroma_index] =
                            RByte(128.0f + 224.0f * (mean.r - mean_y) / 1.5748f + 0.5f);
                    }
                }
            }
        )
        .wait();
}

RS_RemoteControlVideoDecoder::RS_RemoteControlVideoDecoder(
    const std::string &method,
    RSize width,
    RSize height,
    RSize thread_num
)
    : _width(width), _height(height), _pool(std::make_unique<RS_ThreadPool>(thread_num)) {
    // Only AV1 is written, so the method travels to keep the format open rather than to choose.
    if (method != "av1") {
        RS_THROW(RS_NotSupportedException("Unknown coding method [{}]", method));
    }

    Dav1dSettings settings;
    dav1d_default_settings(&settings);
    settings.n_threads = int(thread_num);
    settings.max_frame_delay = 1;
    settings.apply_grain = 0;
    if (dav1d_open(&_context, &settings) != 0) {
        RS_THROW(RS_ExecutionException("Cannot open the av1 decoder"));
    }
}

RS_RemoteControlVideoDecoder::RS_RemoteControlVideoDecoder(
    RS_RemoteControlVideoDecoder &&other
) noexcept
    : _width(other._width),
      _height(other._height),
      _pool(std::move(other._pool)),
      _context(std::exchange(other._context, nullptr)) {}

RS_RemoteControlVideoDecoder &RS_RemoteControlVideoDecoder::operator=(
    RS_RemoteControlVideoDecoder &&other
) noexcept {
    if (this != &other) {
        if (_context != nullptr) dav1d_close(&_context);
        _width = other._width;
        _height = other._height;
        _pool = std::move(other._pool);
        _context = std::exchange(other._context, nullptr);
    }
    return *this;
}

RS_RemoteControlVideoDecoder::~RS_RemoteControlVideoDecoder() {
    if (_context != nullptr) dav1d_close(&_context);
}

void RS_RemoteControlVideoDecoder::decode(const RS_MemoryPtr &in, const RS_MemoryPtr &rgb) {
    RBigSize rgb_size = RBigSize(_width) * _height * RBigSize(sizeof(RColor3b));
    if (rgb.size() < rgb_size) {
        RS_THROW(RS_InvalidArgumentException("Rgb memory is smaller than one frame"));
    }

    // A step that carried no packet reads black, so a dropped frame is plain rather than stale.
    if (in.empty()) {
        RS_MemoryPtr(rgb).set(0, rgb_size);
        return;
    }

    Dav1dData data = {};
    RByte *body = dav1d_data_create(&data, in.size());
    if (body == nullptr) {
        RS_THROW(RS_ExecutionException("Cannot take a packet of {} bytes", in.size()));
    }
    std::memcpy(body, in.as<RByte>(), in.size());

    int status = dav1d_send_data(_context, &data);
    if (status < 0 && status != DAV1D_ERR(EAGAIN)) {
        dav1d_data_unref(&data);
        RS_THROW(RS_ExecutionException("Cannot send a packet to the decoder"));
    }

    Dav1dPicture picture = {};
    status = dav1d_get_picture(_context, &picture);
    if (status < 0) {
        dav1d_data_unref(&data);
        // The decoder holds the first frames back, so a packet may yield no picture at all.
        if (status == DAV1D_ERR(EAGAIN)) {
            RS_MemoryPtr(rgb).set(0, rgb_size);
            return;
        }
        RS_THROW(RS_ExecutionException("Cannot read a frame from the decoder"));
    }

    if (picture.p.layout != DAV1D_PIXEL_LAYOUT_I420 || picture.p.bpc != 8 ||
        RSize(picture.p.w) != _width || RSize(picture.p.h) != _height) {
        dav1d_picture_unref(&picture);
        dav1d_data_unref(&data);
        RS_THROW(RS_SerializationException(
            "Decoded frame is {}x{} at {} bits, expected {}x{} at 8 bits",
            picture.p.w,
            picture.p.h,
            picture.p.bpc,
            _width,
            _height
        ));
    }

    _convertYUVToRGB(
        static_cast<const RByte *>(picture.data[0]),
        static_cast<const RByte *>(picture.data[1]),
        static_cast<const RByte *>(picture.data[2]),
        RBigSize(picture.stride[0]),
        RBigSize(picture.stride[1]),
        rgb
    );

    dav1d_picture_unref(&picture);
    dav1d_data_unref(&data);
}

void RS_RemoteControlVideoDecoder::_convertYUVToRGB(
    const RByte *y,
    const RByte *cb,
    const RByte *cr,
    RBigSize y_stride,
    RBigSize chroma_stride,
    const RS_MemoryPtr &rgb
) {
    RColor3b *pixel = rgb.as<RColor3b>();
    RSize width = _width;

    // Every row reads the chroma row above it, so rows convert with no regard for each other.
    _pool
        ->submitBlocks(
            0,
            RIndex(_height),
            [&](RIndex row_start, RIndex row_end) {
                for (RIndex row = row_start; row < row_end; row++) {
                    const RByte *y_row = y + RBigSize(row) * y_stride;
                    const RByte *cb_row = cb + RBigSize(row / 2) * chroma_stride;
                    const RByte *cr_row = cr + RBigSize(row / 2) * chroma_stride;
                    RColor3b *out_row = pixel + RBigSize(row) * width;

                    // Studio range spans 16 to 235 for luma and 16 to 240 for chroma, so both
                    // are lifted back to the zero to one a color carries.
                    for (RSize column = 0; column < width; column++) {
                        float luma = (float(y_row[column]) - 16.0f) / 219.0f;
                        float blue = (float(cb_row[column / 2]) - 128.0f) / 224.0f;
                        float red = (float(cr_row[column / 2]) - 128.0f) / 224.0f;

                        out_row[column] = RColor3f(
                                              luma + 1.5748f * red,
                                              luma - 0.1873f * blue - 0.4681f * red,
                                              luma + 1.8556f * blue
                        )
                                              .clip();
                    }
                }
            }
        )
        .wait();
}

}  // namespace rise
