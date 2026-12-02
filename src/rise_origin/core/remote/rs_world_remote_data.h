// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_REMOTE_DATA_H
#define RS_WORLD_REMOTE_DATA_H

#include <memory>
#include <string>
#include <vector>

#include "rise_origin/core/rs_world_def.h"
#include "rise_origin/utils/data/rs_any.h"
#include "rise_origin/utils/data/rs_bytes.h"
#include "rise_origin/utils/rs_def.h"
#include "rise_origin/utils/rs_exception.h"

namespace rise {

/// Largest payload a handshake may carry, read before the peer has said who it is.
inline constexpr RBigSize RS_WORLD_REMOTE_MAX_HELLO_SIZE = RBigSize(64) << 10;

/// Largest payload a frame may carry once the peer is known.
inline constexpr RBigSize RS_WORLD_REMOTE_MAX_FRAME_SIZE = RBigSize(4) << 30;

/// Most frames one connection may have waiting to go out, past which the peer is
/// considered disconnected.
inline constexpr RSize RS_WORLD_REMOTE_MAX_WAITING_FRAME_NUM = 256;

/**
 * @brief Kind of message a remote frame carries.
 */
RS_ENUM(
    RSE_WorldRemoteMessageType,
    uint8_t,
    (RSE_WORLD_REMOTE_MESSAGE_TYPE_HANDSHAKE, 0),
    (RSE_WORLD_REMOTE_MESSAGE_TYPE_STATUS, 1),
    (RSE_WORLD_REMOTE_MESSAGE_TYPE_INFO, 2),
    (RSE_WORLD_REMOTE_MESSAGE_TYPE_MESSAGE, 3),
    (RSE_WORLD_REMOTE_MESSAGE_TYPE_HANDLE_REQUEST, 4),
    (RSE_WORLD_REMOTE_MESSAGE_TYPE_HANDLE_RESPONSE, 5),
    (RSE_WORLD_REMOTE_MESSAGE_TYPE_CONTROL_REQUEST, 6),
    (RSE_WORLD_REMOTE_MESSAGE_TYPE_CONTROL_RESPONSE, 7),
    (RSE_WORLD_REMOTE_MESSAGE_TYPE_HEARTBEAT, 8)
);

#pragma pack(push, 1)
/**
 * @brief Head of every remote frame, sent before its payload.
 */
struct RS_WorldRemoteMessageHeader {
    /// Kind of message the payload carries.
    RSE_WorldRemoteMessageType type;

    /// Reserved.
    uint8_t _reserved[3] = {0, 0, 0};

    /// Pairs a handle response with its request, zero on a record or a control frame.
    RBigIndex request_id = 0;

    /// Size of the payload in bytes.
    RBigSize size = 0;
};
#pragma pack(pop)

/**
 * @brief One message of the world's log, as it travels.
 */
struct RS_WorldRemoteHandleMessage {
    /// Place of the message in the log.
    RBigIndex index = 0;

    /// When the message was logged, in nanoseconds since the epoch.
    RBigIndex time = 0;

    /// How serious the message is.
    RIndex level = 0;

    /// What the message says.
    std::string text;

    template <typename Serializer>
    void serialize(Serializer& s) {
        s("index", index);
        s("time", time);
        s("level", level);
        s("text", text);
    }
};

/**
 * @brief First message of the handshake, sent by the client.
 */
struct RS_WorldRemoteClientHello {
    /// Engine version the client was built from.
    std::string engine_version;

    /// Account the client connects under.
    std::string username;

    /// Token the server checks before it serves the client.
    std::string password;

    template <typename Serializer>
    void serialize(Serializer& s) {
        s("engine_version", engine_version);
        s("username", username);
        s("password", password);
    }
};

/**
 * @brief Second message of the handshake, sent by the server once the client is accepted.
 */
struct RS_WorldRemoteServerHello {
    /// Whether the client was admitted, and whether every field below means anything.
    bool is_admitted = false;

    /// Why the client was refused, empty when it was admitted.
    std::string error;

    /// Session the server allocated for this client.
    RBigIndex session_id = 0;

    /// Engine version the server was built from.
    std::string engine_version;

    /// Whether the server compresses fields and video encodes camera rgb.
    bool is_encoding_enabled = false;

    /// Cameras whose width times height is at or below this carry rgb as a field, not video.
    RSize video_encode_min_pixel_num = 0;

    /// Threads the server uses for encoding, also sets the decode thread num on the client.
    RSize video_encode_thread_num = 0;

    /// How long a quiet connection waits before it sends a heartbeat.
    RFloat heartbeat_interval_seconds = 0;

    /// How long without a frame before the other end is declared gone.
    RFloat heartbeat_timeout_seconds = 0;

    /// Status the world stood at when the client was admitted.
    RIndex status = 0;

    /// Name of the world.
    std::string world_name;

    template <typename Serializer>
    void serialize(Serializer& s) {
        s("is_admitted", is_admitted);
        s("error", error);
        s("session_id", session_id);
        s("engine_version", engine_version);
        s("is_encoding_enabled", is_encoding_enabled);
        s("video_encode_min_pixel_num", video_encode_min_pixel_num);
        s("video_encode_thread_num", video_encode_thread_num);
        s("heartbeat_interval_seconds", heartbeat_interval_seconds);
        s("heartbeat_timeout_seconds", heartbeat_timeout_seconds);
        s("status", status);
        s("world_name", world_name);
    }
};

/**
 * @brief Status of the world, sent whenever it changes.
 */
struct RS_WorldRemoteStatus {
    /// Status the world reached.
    RIndex status = 0;

    template <typename Serializer>
    void serialize(Serializer& s) {
        s("status", status);
    }
};

/**
 * @brief Info of the world, sent whenever the world reports it.
 */
struct RS_WorldRemoteInfo {
    /// Info names.
    std::vector<std::string> names;

    /// Info values, one per name.
    std::vector<std::string> values;

    template <typename Serializer>
    void serialize(Serializer& s) {
        s("names", names);
        s("values", values);
    }
};

/**
 * @brief One call a client makes on its world handle.
 */
struct RS_WorldRemoteHandleRequest {
    /// Handle method the client is calling.
    std::string method;

    /// Arguments of the call, in the byte form the method expects.
    RS_Bytes argument;

    template <typename Serializer>
    void serialize(Serializer& s) {
        s("method", method);
        s("argument", argument);
    }
};

/**
 * @brief One handle call with its argument already read, made by the io thread that read the frame.
 * @note This never travels. It exists so a call is read once, whether it runs now or waits in a
 * transaction.
 */
struct RS_WorldRemoteHandleParsedRequest {
    /// Handle method the client is calling.
    std::string method;

    /// Argument the method expects, already read; empty when the method takes none.
    std::shared_ptr<RS_Any> argument;
};

/**
 * @brief Answer to one handle call.
 */
struct RS_WorldRemoteHandleResponse {
    /// Whether the call succeeded.
    bool is_ok = false;

    /// Result of the call, in the byte form the method returns, empty when it failed.
    RS_Bytes result;

    /// Global id of the object a command created, only set by a command that creates one.
    RGid created_gid = RS_NULL_GID;

    /// Why the call failed in words, empty when it succeeded.
    std::string error;

    /// Why the world refused the call, an RSE_WorldTaskFailReason, only read when it failed.
    RIndex fail_reason = 0;

    template <typename Serializer>
    void serialize(Serializer& s) {
        s("is_ok", is_ok);
        s("result", result);
        s("created_gid", created_gid);
        s("error", error);
        s("fail_reason", fail_reason);
    }
};

/**
 * @brief Argument of a handle call that takes a name.
 */
struct RS_WorldRemoteHandleNameArgument {
    /// Name the call acts on.
    std::string name;

    template <typename Serializer>
    void serialize(Serializer& s) {
        s("name", name);
    }
};

/**
 * @brief Argument of a handle call that takes a characterization name with its kind.
 */
struct RS_WorldRemoteHandleCharacterizationNameArgument {
    /// Name the call acts on.
    RS_WorldCharacterizationName name;

    template <typename Serializer>
    void serialize(Serializer& s) {
        s("name", name);
    }
};

/**
 * @brief Argument of a handle call that takes a global id.
 */
struct RS_WorldRemoteHandleGidArgument {
    /// Global id the call acts on.
    RGid gid = RS_NULL_GID;

    template <typename Serializer>
    void serialize(Serializer& s) {
        s("gid", gid);
    }
};

/**
 * @brief Argument of a handle call that takes a characterization.
 */
struct RS_WorldRemoteHandleRSCArgument {
    /// Byte form of the characterization the call adds or sets.
    RS_Bytes rsc;

    template <typename Serializer>
    void serialize(Serializer& s) {
        s("rsc", rsc);
    }
};

/**
 * @brief Argument of a handle call that takes a name and a characterization.
 */
struct RS_WorldRemoteHandleNameAndRSCArgument {
    /// Name the call acts on.
    std::string name;

    /// Byte form of the characterization the call sets.
    RS_Bytes rsc;

    template <typename Serializer>
    void serialize(Serializer& s) {
        s("name", name);
        s("rsc", rsc);
    }
};

/**
 * @brief Result of a handle call that returns text.
 */
struct RS_WorldRemoteHandleStringResult {
    /// The text.
    std::string value;

    template <typename Serializer>
    void serialize(Serializer& s) {
        s("value", value);
    }
};

/**
 * @brief Result of a handle call that returns a yes or no.
 */
struct RS_WorldRemoteHandleBoolResult {
    /// The answer.
    bool value = false;

    template <typename Serializer>
    void serialize(Serializer& s) {
        s("value", value);
    }
};

/**
 * @brief Result of a handle call that returns a number.
 */
struct RS_WorldRemoteHandleIndexResult {
    /// The number.
    RBigIndex value = 0;

    template <typename Serializer>
    void serialize(Serializer& s) {
        s("value", value);
    }
};

/**
 * @brief Result of a handle call that returns characterization names with their kinds.
 */
struct RS_WorldRemoteHandleCharacterizationNameListResult {
    /// The names.
    std::vector<RS_WorldCharacterizationName> names;

    template <typename Serializer>
    void serialize(Serializer& s) {
        s("names", names);
    }
};

/**
 * @brief Result of a handle call that returns a characterization.
 */
struct RS_WorldRemoteHandleRSCResult {
    /// Byte form of the characterization the call found.
    RS_Bytes rsc;

    template <typename Serializer>
    void serialize(Serializer& s) {
        s("rsc", rsc);
    }
};

/**
 * @brief Result of a handle call that returns messages.
 */
struct RS_WorldRemoteHandleMessageResult {
    /// The messages the call found.
    std::vector<RS_WorldRemoteHandleMessage> message;

    template <typename Serializer>
    void serialize(Serializer& s) {
        s("message", message);
    }
};

}  // namespace rise

#endif  // RS_WORLD_REMOTE_DATA_H
