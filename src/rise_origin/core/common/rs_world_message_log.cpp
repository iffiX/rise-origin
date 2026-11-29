// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rs_world_message_log.h"

#include <chrono>

#include "rise_origin/utils/rs_exception.h"

namespace rise {

bool RS_WorldMessageLog::isClosed() {
    std::lock_guard lock(_message_mutex);
    return _is_closed;
}

void RS_WorldMessageLog::close() {
    {
        std::lock_guard lock(_message_mutex);
        _is_closed = true;
    }
    _message_cv.notify_all();
}

void RS_WorldMessageLog::postMessage(RSE_WorldMessageLevel level, std::string text) {
    {
        std::lock_guard lock(_message_mutex);
        if (_next_message_index == RS_NULL_BIG_INDEX)
            RS_THROW(RS_OutOfBoundsException("World message log index space exhausted"));
        _messages.push_back(
            {_next_message_index++, std::chrono::system_clock::now(), level, std::move(text)}
        );
        while (_messages.size() > _message_capacity) _messages.pop_front();
    }
    _message_cv.notify_all();
}

void RS_WorldMessageLog::postMessage(RS_WorldMessage message) {
    {
        std::lock_guard lock(_message_mutex);
        if (_next_message_index == RS_NULL_BIG_INDEX)
            RS_THROW(RS_OutOfBoundsException("World message log index space exhausted"));
        message.index = _next_message_index++;
        _messages.push_back(std::move(message));
        while (_messages.size() > _message_capacity) _messages.pop_front();
    }
    _message_cv.notify_all();
}

void RS_WorldMessageLog::notifyWaiters() { _message_cv.notify_all(); }

RBigIndex RS_WorldMessageLog::getNewestMessageIndex() {
    std::lock_guard lock(_message_mutex);
    if (_messages.empty()) return RS_NULL_BIG_INDEX;
    return _messages.back().index;
}

RBigIndex RS_WorldMessageLog::getOldestMessageIndex() {
    std::lock_guard lock(_message_mutex);
    if (_messages.empty()) return RS_NULL_BIG_INDEX;
    return _messages.front().index;
}

std::vector<RS_WorldMessage> RS_WorldMessageLog::getMessagesMatching(
    RSize max_count,
    RBigIndex oldest_index,
    RBigIndex newest_index,
    RSE_WorldMessageLevel level
) {
    std::lock_guard lock(_message_mutex);
    std::vector<RS_WorldMessage> result;
    for (const auto &message : _messages) {
        if (message.index < oldest_index) continue;
        if (message.index >= newest_index) break;
        if (message.level < level) continue;
        result.push_back(message);
    }
    if (result.size() > max_count)
        result.erase(result.begin(), result.end() - static_cast<std::ptrdiff_t>(max_count));
    return result;
}

RS_WorldMessage RS_WorldMessageLog::waitForMessage(RSE_WorldMessageLevel level) {
    std::unique_lock lock(_message_mutex);
    RBigIndex since = _next_message_index;
    while (true) {
        for (const auto &message : _messages) {
            if (message.index < since) continue;
            if (message.level >= level) return message;
        }
        if (_is_closed) return {};
        _message_cv.wait(lock);
    }
}

std::vector<RS_WorldMessage> RS_WorldMessageLog::waitForMessagesFrom(RBigIndex next_index) {
    std::unique_lock lock(_message_mutex);
    if (!_is_closed && (_messages.empty() || _messages.back().index < next_index)) {
        _message_cv.wait(lock);
    }
    std::vector<RS_WorldMessage> result;
    for (const auto &message : _messages) {
        if (message.index >= next_index) result.push_back(message);
    }
    return result;
}

RSize RS_WorldMessageLog::getMessageBufferSize() {
    std::lock_guard lock(_message_mutex);
    return _message_capacity;
}

void RS_WorldMessageLog::setMessageBufferSize(RSize max_messages) {
    std::lock_guard lock(_message_mutex);
    _message_capacity = max_messages;
    while (_messages.size() > _message_capacity) _messages.pop_front();
}

}  // namespace rise
