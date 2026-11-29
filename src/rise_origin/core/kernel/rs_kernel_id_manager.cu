// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rise_origin/core/kernel/rs_kernel_manager.h"
#include "rise_origin/utils/rs_conf.h"
#include "rs_kernel_id_manager.h"

using namespace std;
using namespace rise::device;

namespace rise {

void RS_KernelIdManager::init(RS_KernelManager *kernel_manager) {
    _kernel_manager = kernel_manager;
    _next_wids.fill(0);
    _next_wids[RSE_KERNEL_ID_ENTITY] = RS_WORLD_RSC_ENTITY_RESERVED_WID_NUM;
    for (auto &free_wids : _free_wids) free_wids.clear();
    _entity_names.clear();
    _entity_gid_of_wid.assign(RS_WORLD_RSC_ENTITY_RESERVED_WID_NUM, RS_NULL_GID);
    _essence_gid_of_wid.clear();
    _is_gid_table_modified = true;
}

void RS_KernelIdManager::free() {
    _kernel_manager = nullptr;
    for (auto &free_wids : _free_wids) free_wids.clear();
    _entity_names.clear();
    _entity_gid_of_wid.clear();
    _essence_gid_of_wid.clear();
    _is_gid_table_modified = false;
}

RIndex RS_KernelIdManager::acquire(RSE_KernelIdType type, const std::string &name, RGid gid) {
    auto &free_wids = _free_wids[RIndex(type)];
    RIndex wid;
    if (free_wids.empty()) {
        wid = _next_wids[RIndex(type)]++;
    } else {
        wid = free_wids.back();
        free_wids.pop_back();
    }
    if (type == RSE_KERNEL_ID_ENTITY) {
        _entity_names[wid] = name;
        _writeGidTable(_entity_gid_of_wid, wid, gid);
    } else if (type == RSE_KERNEL_ID_ESSENCE) {
        _writeGidTable(_essence_gid_of_wid, wid, gid);
    }
    return wid;
}

void RS_KernelIdManager::release(RSE_KernelIdType type, RIndex wid) {
    if (wid == RS_NULL_INDEX) return;
    _free_wids[RIndex(type)].push_back(wid);
    if (type == RSE_KERNEL_ID_ENTITY) {
        _entity_names.erase(wid);
        _writeGidTable(_entity_gid_of_wid, wid, RS_NULL_GID);
    } else if (type == RSE_KERNEL_ID_ESSENCE) {
        _writeGidTable(_essence_gid_of_wid, wid, RS_NULL_GID);
    }
}

std::string RS_KernelIdManager::findEntityName(RIndex wid) const {
    auto it = _entity_names.find(wid);
    return it == _entity_names.end() ? std::string() : it->second;
}

RGid RS_KernelIdManager::findEntityGid(RIndex wid) const {
    return wid < _entity_gid_of_wid.size() ? _entity_gid_of_wid[wid] : RS_NULL_GID;
}

void RS_KernelIdManager::markGidTableModified() { _is_gid_table_modified = true; }

bool RS_KernelIdManager::isGidTableModified() const { return _is_gid_table_modified; }

void RS_KernelIdManager::syncGidTableIfNeeded(RGid floor_gid, RGid cosmic_background_gid) {
    if (!_is_gid_table_modified) return;
    _entity_gid_of_wid[RS_WORLD_RSC_FLOOR_WID] = floor_gid;
    _entity_gid_of_wid[RS_WORLD_RSC_COSMIC_BACKGROUND_WID] = cosmic_background_gid;

    _kernel_manager->enterKernelDataCriticalZone();
    castKernelPtrAndCall(&_kernel_manager->kernel, [&](auto k_ptr) {
        auto &ctx = k_ptr->ctx;
        auto write_table = [](RS_Vector<RGid> &table, const std::vector<RGid> &host) {
            table.resize(host.size(), false);
            table.occupy(host.size());
            if (host.empty()) return;
            table.data.copyFrom(
                RS_ConstMemoryPtr(host.data(), sizeof(RGid) * host.size()),
                sizeof(RGid) * host.size()
            );
        };
        write_table(ctx.entity_gid_of_wid, _entity_gid_of_wid);
        write_table(ctx.essence_gid_of_wid, _essence_gid_of_wid);
        _kernel_manager->markKernelModified();
    });
    _kernel_manager->exitKernelDataCriticalZone();
    _is_gid_table_modified = false;
}

void RS_KernelIdManager::_writeGidTable(std::vector<RGid> &table, RIndex wid, RGid gid) {
    if (wid >= table.size()) table.resize(wid + 1, RS_NULL_GID);
    table[wid] = gid;
    _is_gid_table_modified = true;
}

}  // namespace rise
