// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rs_world_service_id_generator.h"

namespace rise {

void RS_WorldServiceIdGenerator::init() {
    std::lock_guard lock(_gid_mutex);
    _next_gid = 0;
}

void RS_WorldServiceIdGenerator::start() {}

void RS_WorldServiceIdGenerator::stop() {}

void RS_WorldServiceIdGenerator::free() {}

RGid RS_WorldServiceIdGenerator::getNext() {
    std::lock_guard lock(_gid_mutex);
    return _next_gid++;
}

RGid RS_WorldServiceIdGenerator::getCurrent() {
    std::lock_guard lock(_gid_mutex);
    return _next_gid;
}

}  // namespace rise
