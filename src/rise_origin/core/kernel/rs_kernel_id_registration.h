// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_KERNEL_ID_REGISTRATION_H
#define RS_KERNEL_ID_REGISTRATION_H

#include <string>

#include "rise_origin/utils/rs_def.h"
#include "rs_kernel_id_manager.h"

namespace rise {

class RS_KernelManager;

/**
 * @brief A data manager's hold on one wid: taken from the id manager on construction, given back
 *        on destruction, carrying the gid the supervisor gave the characterization.
 * @details The hold moves with the manager through a retire and a rollback, so the device segments
 * keyed by the wid stay reachable until the manager is destroyed.
 */
class RS_KernelIdRegistration {
   public:
    RS_KernelIdRegistration() = default;
    RS_KernelIdRegistration(
        RS_KernelManager *kernel_manager,
        RSE_KernelIdType type,
        const std::string &name,
        RGid gid
    );
    ~RS_KernelIdRegistration();

    RS_KernelIdRegistration(RS_KernelIdRegistration &&other) noexcept;
    RS_KernelIdRegistration &operator=(RS_KernelIdRegistration &&other) noexcept;
    RS_KernelIdRegistration(const RS_KernelIdRegistration &) = delete;
    RS_KernelIdRegistration &operator=(const RS_KernelIdRegistration &) = delete;

    [[nodiscard]] RIndex wid() const { return _wid; }
    [[nodiscard]] RGid gid() const { return _gid; }

   private:
    RS_KernelManager *_kernel_manager = nullptr;
    RSE_KernelIdType _type = RSE_KERNEL_ID_ENTITY;
    RIndex _wid = RS_NULL_INDEX;
    RGid _gid = RS_NULL_GID;

    /**
     * @brief Give the wid back and forget the kernel manager.
     */
    void _release();
};

}  // namespace rise

#endif  // RS_KERNEL_ID_REGISTRATION_H
