// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rs_world_status_receiver.h"

#include <utility>

#include "rise_origin/utils/rs_exception.h"

namespace rise {

void RS_WorldStatusReceiver::deliverStatus(RSE_WorldStatus status) {
    {
        std::lock_guard lock(_mutex);
        if (isWorldEnd(_status)) return;
        _status = status;
    }
    _cv.notify_all();
}

void RS_WorldStatusReceiver::deliverInfo(std::unordered_map<std::string, std::string> info) {
    std::lock_guard lock(_mutex);
    _info = std::move(info);
}

void RS_WorldStatusReceiver::close() {
    {
        std::lock_guard lock(_mutex);
        if (_is_failed) return;
        _is_closed = true;
    }
    _cv.notify_all();
}

void RS_WorldStatusReceiver::fail(std::string reason) {
    {
        std::lock_guard lock(_mutex);
        if (_is_closed || _is_failed) return;
        _is_failed = true;
        _failure_reason = std::move(reason);
    }
    _cv.notify_all();
}

bool RS_WorldStatusReceiver::isValid() {
    std::lock_guard lock(_mutex);
    return _isValidLocked();
}

void RS_WorldStatusReceiver::requireValid() {
    std::lock_guard lock(_mutex);
    _requireValidLocked();
}

void RS_WorldStatusReceiver::beginCall() {
    std::lock_guard lock(_mutex);
    _requireValidLocked();
    _call_num++;
}

void RS_WorldStatusReceiver::endCall() {
    {
        std::lock_guard lock(_mutex);
        _call_num--;
    }
    _cv.notify_all();
}

void RS_WorldStatusReceiver::waitForCalls() {
    std::unique_lock lock(_mutex);
    _cv.wait(lock, [this] { return _call_num == 0; });
}

RSE_WorldStatus RS_WorldStatusReceiver::getStatus() {
    std::lock_guard lock(_mutex);
    return _status;
}

std::string RS_WorldStatusReceiver::getInfo(const std::string &info_name) {
    std::lock_guard lock(_mutex);
    auto it = _info.find(info_name);
    return it == _info.end() ? std::string() : it->second;
}

bool RS_WorldStatusReceiver::waitForRunning() {
    std::unique_lock lock(_mutex);
    _cv.wait(lock, [this] { return _status == RSE_WORLD_RUNNING || !_isValidLocked(); });
    return _status == RSE_WORLD_RUNNING && _isValidLocked();
}

bool RS_WorldStatusReceiver::waitForEnd() {
    std::unique_lock lock(_mutex);
    _cv.wait(lock, [this] { return !_isValidLocked(); });
    return isWorldEnd(_status);
}

RSE_WorldStatus RS_WorldStatusReceiver::waitForStatusChange(RSE_WorldStatus last_status) {
    std::unique_lock lock(_mutex);
    _cv.wait(lock, [this, last_status] { return _status != last_status || !_isValidLocked(); });
    return _status;
}

bool RS_WorldStatusReceiver::_isValidLocked() const {
    return !isWorldEnd(_status) && !_is_closed && !_is_failed;
}

void RS_WorldStatusReceiver::_requireValidLocked() const {
    if (isWorldEnd(_status)) RS_THROW(RS_ClosedException("The world has ended"));
    if (_is_closed) RS_THROW(RS_ClosedException("The handle is closed"));
    if (_is_failed) RS_THROW(RS_CommunicationException("{}", _failure_reason));
}

}  // namespace rise
