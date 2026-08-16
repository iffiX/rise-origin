// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_REMOTE_DATA_H
#define RS_WORLD_REMOTE_DATA_H

#include <string>
#include <vector>

#include "rise_origin/utils/data/rs_bytes.h"
#include "rise_origin/utils/rs_def.h"
#include "rise_origin/utils/rs_exception.h"

namespace rise {

/**
 * @brief Kind of message a remote frame carries.
 */
RS_ENUM(
    RSE_WorldRemoteMessageType,
    uint8_t,
    (RSE_WORLD_REMOTE_MESSAGE_TYPE_HANDSHAKE, 0),
    (RSE_WORLD_REMOTE_MESSAGE_TYPE_STATUS, 1),
    (RSE_WORLD_REMOTE_MESSAGE_TYPE_MESSAGE, 2),
    (RSE_WORLD_REMOTE_MESSAGE_TYPE_HANDLE_REQUEST, 3),
    (RSE_WORLD_REMOTE_MESSAGE_TYPE_HANDLE_RESPONSE, 4),
    (RSE_WORLD_REMOTE_MESSAGE_TYPE_CONTROL_REQUEST, 5),
    (RSE_WORLD_REMOTE_MESSAGE_TYPE_CONTROL_RESPONSE, 6)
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
 * @brief Second message of the handshake, sent by the server once the client is accepted.
 */
struct RS_WorldRemoteServerHello {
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

    /// Status the world stood at when the client was admitted.
    RIndex status = 0;

    /// Entries the world's message log retains.
    RSize message_buffer_size = 0;

    /// Log as it stood when the client was admitted, so it can read what it missed.
    std::vector<RS_WorldRemoteHandleMessage> message;

    template <typename Serializer>
    void serialize(Serializer& s) {
        s("session_id", session_id);
        s("engine_version", engine_version);
        s("is_encoding_enabled", is_encoding_enabled);
        s("video_encode_min_pixel_num", video_encode_min_pixel_num);
        s("video_encode_thread_num", video_encode_thread_num);
        s("status", status);
        s("message_buffer_size", message_buffer_size);
        s("message", message);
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
 * @brief Answer to one handle call.
 */
struct RS_WorldRemoteHandleResponse {
    /// Whether the call succeeded.
    bool is_ok = false;

    /// Result of the call, in the byte form the method returns, empty when it failed.
    RS_Bytes result;

    /// Global id of the object a command created, only set by a command that creates one.
    RIndex created_gid = RS_NULL_INDEX;

    /// Name of the object a command created, only set by a command that creates one.
    std::string created_name;

    /// Why the call failed, empty when it succeeded.
    std::string error;

    template <typename Serializer>
    void serialize(Serializer& s) {
        s("is_ok", is_ok);
        s("result", result);
        s("created_gid", created_gid);
        s("created_name", created_name);
        s("error", error);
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
 * @brief Argument of a handle call that takes a global id.
 */
struct RS_WorldRemoteHandleGidArgument {
    /// Global id the call acts on.
    RIndex gid = RS_NULL_INDEX;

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
 * @brief Argument of a handle call that takes a count.
 */
struct RS_WorldRemoteHandleSizeArgument {
    /// Count the call sets.
    RSize size = 0;

    template <typename Serializer>
    void serialize(Serializer& s) {
        s("size", size);
    }
};

/**
 * @brief Argument of a handle call that takes a severity.
 */
struct RS_WorldRemoteHandleLevelArgument {
    /// Lowest severity the call accepts.
    RIndex level = 0;

    template <typename Serializer>
    void serialize(Serializer& s) {
        s("level", level);
    }
};

/**
 * @brief Argument of a handle call that reads the message log.
 */
struct RS_WorldRemoteHandleMessageArgument {
    /// Most messages the call returns.
    RSize max_count = 0;

    /// First message index to read.
    RBigIndex oldest_index = 0;

    /// Index after the last message to read.
    RBigIndex newest_index = 0;

    /// Lowest severity the call accepts.
    RIndex level = 0;

    template <typename Serializer>
    void serialize(Serializer& s) {
        s("max_count", max_count);
        s("oldest_index", oldest_index);
        s("newest_index", newest_index);
        s("level", level);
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
