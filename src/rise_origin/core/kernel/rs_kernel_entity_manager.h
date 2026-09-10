// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_KERNEL_ENTITY_MANAGER_H
#define RS_KERNEL_ENTITY_MANAGER_H

#include "rs_kernel_data_manager.h"

namespace rise {

/**
 * @brief A data manager whose entity can stop participating in simulation, control and record
 *        while it still exists in the kernel context.
 */
class RS_KernelEntityManager : public RS_KernelDataManager {
   public:
    /**
     * @brief Make the entity not participate in simulation, control and record.
     */
    virtual void freeze() = 0;

    /**
     * @brief Make the entity participate in simulation, control and record again.
     */
    virtual void unfreeze() = 0;

    /**
     * @brief Whether the entity does not participate in simulation, control and record.
     */
    [[nodiscard]] virtual bool isFrozen() const = 0;
};

}  // namespace rise

#endif  // RS_KERNEL_ENTITY_MANAGER_H
