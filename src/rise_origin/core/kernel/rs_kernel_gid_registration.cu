// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rise_origin/core/kernel/rs_kernel_manager.h"
#include "rs_kernel_gid_registration.h"

using namespace std;

namespace rise {

RS_KernelGidRegistration::RS_KernelGidRegistration(
    RS_KernelManager* kernel_manager,
    RSE_KernelGidType type,
    std::string name
)
    : _kernel_manager(kernel_manager), _type(type), _name(std::move(name)) {
    switch (_type) {
        case RSE_KERNEL_GID_ENTITY:
            _gid = _kernel_manager->registerEntity(_name);
            break;
        case RSE_KERNEL_GID_ESSENCE:
            _gid = _kernel_manager->registerEssence(_name);
            break;
        case RSE_KERNEL_GID_RESOURCE:
            _gid = _kernel_manager->registerResource(_name);
            break;
        case RSE_KERNEL_GID_RECORD:
            _gid = _kernel_manager->registerRecord(_name);
            break;
        case RSE_KERNEL_GID_SIGNAL:
            _gid = _kernel_manager->registerSignal(_name);
            break;
    }
}

RS_KernelGidRegistration::~RS_KernelGidRegistration() { _release(); }

RS_KernelGidRegistration::RS_KernelGidRegistration(RS_KernelGidRegistration&& other) noexcept
    : _kernel_manager(other._kernel_manager),
      _type(other._type),
      _name(std::move(other._name)),
      _gid(other._gid),
      _is_retired(other._is_retired) {
    other._kernel_manager = nullptr;
    other._gid = RS_NULL_INDEX;
    other._is_retired = false;
}

RS_KernelGidRegistration& RS_KernelGidRegistration::operator=(
    RS_KernelGidRegistration&& other
) noexcept {
    if (this != &other) {
        _release();
        _kernel_manager = other._kernel_manager;
        _type = other._type;
        _name = std::move(other._name);
        _gid = other._gid;
        _is_retired = other._is_retired;
        other._kernel_manager = nullptr;
        other._gid = RS_NULL_INDEX;
        other._is_retired = false;
    }
    return *this;
}

void RS_KernelGidRegistration::retire() {
    if (_kernel_manager == nullptr || _gid == RS_NULL_INDEX || _is_retired) return;
    _deregister();
    _is_retired = true;
}

void RS_KernelGidRegistration::unretire() {
    if (_kernel_manager == nullptr || _gid == RS_NULL_INDEX || !_is_retired) return;
    switch (_type) {
        case RSE_KERNEL_GID_ENTITY:
            _kernel_manager->restoreEntity(_name, _gid);
            break;
        case RSE_KERNEL_GID_ESSENCE:
            _kernel_manager->restoreEssence(_name, _gid);
            break;
        case RSE_KERNEL_GID_RESOURCE:
            _kernel_manager->restoreResource(_name, _gid);
            break;
        case RSE_KERNEL_GID_RECORD:
            _kernel_manager->restoreRecord(_name, _gid);
            break;
        case RSE_KERNEL_GID_SIGNAL:
            _kernel_manager->restoreSignal(_name, _gid);
            break;
    }
    _is_retired = false;
}

void RS_KernelGidRegistration::_release() {
    if (_kernel_manager == nullptr || _gid == RS_NULL_INDEX) return;
    if (!_is_retired) _deregister();
    _kernel_manager = nullptr;
    _gid = RS_NULL_INDEX;
    _is_retired = false;
}

void RS_KernelGidRegistration::_deregister() {
    switch (_type) {
        case RSE_KERNEL_GID_ENTITY:
            _kernel_manager->deregisterEntity(_name);
            break;
        case RSE_KERNEL_GID_ESSENCE:
            _kernel_manager->deregisterEssence(_name);
            break;
        case RSE_KERNEL_GID_RESOURCE:
            _kernel_manager->deregisterResource(_name);
            break;
        case RSE_KERNEL_GID_RECORD:
            _kernel_manager->deregisterRecord(_name);
            break;
        case RSE_KERNEL_GID_SIGNAL:
            _kernel_manager->deregisterSignal(_name);
            break;
    }
}

}  // namespace rise
