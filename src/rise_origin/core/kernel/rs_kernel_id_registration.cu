// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rise_origin/core/kernel/rs_kernel_manager.h"
#include "rs_kernel_id_registration.h"

namespace rise {

RS_KernelIdRegistration::RS_KernelIdRegistration(
    RS_KernelManager *kernel_manager,
    RSE_KernelIdType type,
    const std::string &name,
    RGid gid
)
    : _kernel_manager(kernel_manager), _type(type), _gid(gid) {
    _wid = _kernel_manager->getKernelIdManager().acquire(type, name, gid);
}

RS_KernelIdRegistration::~RS_KernelIdRegistration() { _release(); }

RS_KernelIdRegistration::RS_KernelIdRegistration(RS_KernelIdRegistration &&other) noexcept
    : _kernel_manager(other._kernel_manager),
      _type(other._type),
      _wid(other._wid),
      _gid(other._gid) {
    other._kernel_manager = nullptr;
    other._wid = RS_NULL_INDEX;
    other._gid = RS_NULL_GID;
}

RS_KernelIdRegistration &RS_KernelIdRegistration::operator=(
    RS_KernelIdRegistration &&other
) noexcept {
    if (this != &other) {
        _release();
        _kernel_manager = other._kernel_manager;
        _type = other._type;
        _wid = other._wid;
        _gid = other._gid;
        other._kernel_manager = nullptr;
        other._wid = RS_NULL_INDEX;
        other._gid = RS_NULL_GID;
    }
    return *this;
}

void RS_KernelIdRegistration::_release() {
    if (_kernel_manager == nullptr || _wid == RS_NULL_INDEX) return;
    _kernel_manager->getKernelIdManager().release(_type, _wid);
    _kernel_manager = nullptr;
    _wid = RS_NULL_INDEX;
    _gid = RS_NULL_GID;
}

}  // namespace rise
