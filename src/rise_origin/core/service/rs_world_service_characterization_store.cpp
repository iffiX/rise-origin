// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rs_world_service_characterization_store.h"

namespace rise {

void RS_WorldServiceCharacterizationStore::init() {
    std::lock_guard lock(_characterization_mutex);
    _characterizations.clear();
}

void RS_WorldServiceCharacterizationStore::start() {}

void RS_WorldServiceCharacterizationStore::stop() {}

void RS_WorldServiceCharacterizationStore::free() {
    std::lock_guard lock(_characterization_mutex);
    _characterizations.clear();
}

void RS_WorldServiceCharacterizationStore::put(
    const RS_WorldCharacterizationName &name,
    RS_Any characterization
) {
    std::lock_guard lock(_characterization_mutex);
    _characterizations[name] = std::move(characterization);
}

void RS_WorldServiceCharacterizationStore::remove(const RS_WorldCharacterizationName &name) {
    std::lock_guard lock(_characterization_mutex);
    _characterizations.erase(name);
}

RS_Any RS_WorldServiceCharacterizationStore::get(const RS_WorldCharacterizationName &name) {
    std::lock_guard lock(_characterization_mutex);
    auto it = _characterizations.find(name);
    return it == _characterizations.end() ? RS_Any() : it->second;
}

}  // namespace rise
