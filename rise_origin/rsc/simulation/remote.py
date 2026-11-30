# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Muhan Li (iffi/iffiX)
"""Remote endpoint simulation sub-configuration.

Every field defaults to ``None`` and is only written when supplied, so an
omitted argument keeps the engine's built-in default.
"""

from typing import Optional, Union

from rise_origin import (
    RSC_SimulationRemote,
    RSC_SimulationRemoteBasicEncoderZstd,
    RSC_SimulationRemoteCodec,
    RSC_SimulationRemoteSecurity,
    RSC_SimulationRemoteVideoEncoderSoftwareAv1,
)
from rise_origin.rsc._utils import _apply

__all__ = [
    "RemoteSecurity",
    "RemoteBasicEncoderZstd",
    "RemoteVideoEncoderSoftwareAv1",
    "RemoteCodec",
    "Remote",
]


class RemoteSecurity(RSC_SimulationRemoteSecurity):
    """Optional channel encryption.

    Args:
        is_tls_enabled: Whether the channel runs TLS 1.3 over TCP.
        is_self_signed: With TLS on, whether the server makes its own throwaway
            certificate.
        cert_path: PEM certificate chain, required with TLS on and not self signed.
        key_path: PEM private key, required with TLS on and not self signed.
    """

    def __init__(
        self,
        *,
        is_tls_enabled: Optional[bool] = None,
        is_self_signed: Optional[bool] = None,
        cert_path: Optional[str] = None,
        key_path: Optional[str] = None,
    ) -> None:
        super().__init__()
        _apply(
            self,
            is_tls_enabled=is_tls_enabled,
            is_self_signed=is_self_signed,
            cert_path=cert_path,
            key_path=key_path,
        )


class RemoteBasicEncoderZstd(RSC_SimulationRemoteBasicEncoderZstd):
    """Per-field zstd compression, used only when encoding is on.

    Args:
        thread_num: Threads the fields are compressed and decompressed on.
    """

    def __init__(self, *, thread_num: Optional[int] = None) -> None:
        super().__init__()
        _apply(self, thread_num=thread_num)


class RemoteVideoEncoderSoftwareAv1(RSC_SimulationRemoteVideoEncoderSoftwareAv1):
    """Software AV1 camera-color encoder, run on the CPU.

    Args:
        is_lossless: Whether the color stream is encoded without loss.
        bitrate: Target bit rate for the camera color stream in bps.
        preset: Speed level from 0 to 13, higher is faster and lower quality.
        thread_num: Threads the encoder runs on.
    """

    def __init__(
        self,
        *,
        is_lossless: Optional[bool] = None,
        bitrate: Optional[int] = None,
        preset: Optional[int] = None,
        thread_num: Optional[int] = None,
    ) -> None:
        super().__init__()
        _apply(
            self,
            is_lossless=is_lossless,
            bitrate=bitrate,
            preset=preset,
            thread_num=thread_num,
        )


#: A per-field compression codec.
BasicEncoderSpec = Union[RemoteBasicEncoderZstd]

#: A camera-color codec.
VideoEncoderSpec = Union[RemoteVideoEncoderSoftwareAv1]


class RemoteCodec(RSC_SimulationRemoteCodec):
    """How the records and signals of a step are turned into bytes.

    Args:
        is_encoding_enabled: Whether records are compressed and camera color is
            video encoded; False sends raw bytes.
        video_encode_min_pixel_num: Cameras whose width times height is at or
            below this pack color as a field, not video.
        basic_encoder: Per-field compression, used only when encoding is on.
        video_encoder: Camera color codec, used only when encoding is on.
    """

    def __init__(
        self,
        *,
        is_encoding_enabled: Optional[bool] = None,
        video_encode_min_pixel_num: Optional[int] = None,
        basic_encoder: Optional[BasicEncoderSpec] = None,
        video_encoder: Optional[VideoEncoderSpec] = None,
    ) -> None:
        super().__init__()
        _apply(
            self,
            is_encoding_enabled=is_encoding_enabled,
            video_encode_min_pixel_num=video_encode_min_pixel_num,
            basic_encoder=basic_encoder,
            video_encoder=video_encoder,
        )


class Remote(RSC_SimulationRemote):
    """The remote endpoint that serves the world's remote clients.

    Args:
        is_enabled: Whether the world serves remote clients.
        is_synchronous: Whether each step blocks for the client's control; False
            sends the latest and never waits.
        bind_address: Network address the server listens on.
        port: Network port the server listens on.
        control_timeout_seconds: Seconds a synchronous step waits for a client's
            control. A client that misses it is disconnected.
        heartbeat_interval_seconds: Seconds a quiet connection waits before sending
            a heartbeat.
        heartbeat_timeout_seconds: Seconds without a frame before the other end is
            taken as gone.
        security: Optional channel encryption.
        codec: How records and signals are turned into bytes.
    """

    def __init__(
        self,
        *,
        is_enabled: Optional[bool] = None,
        is_synchronous: Optional[bool] = None,
        bind_address: Optional[str] = None,
        port: Optional[int] = None,
        control_timeout_seconds: Optional[float] = None,
        heartbeat_interval_seconds: Optional[float] = None,
        heartbeat_timeout_seconds: Optional[float] = None,
        security: Optional[RemoteSecurity] = None,
        codec: Optional[RemoteCodec] = None,
    ) -> None:
        super().__init__()
        _apply(
            self,
            is_enabled=is_enabled,
            is_synchronous=is_synchronous,
            bind_address=bind_address,
            port=port,
            control_timeout_seconds=control_timeout_seconds,
            heartbeat_interval_seconds=heartbeat_interval_seconds,
            heartbeat_timeout_seconds=heartbeat_timeout_seconds,
            security=security,
            codec=codec,
        )
