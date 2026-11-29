// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_KERNEL_DATA_MANAGER_H
#define RS_KERNEL_DATA_MANAGER_H

namespace rise {

/**
 * @brief A sub manager whose built form enters the kernel context at a commit and leaves at a
 *        decommit.
 */
class RS_KernelDataManager {
   public:
    virtual ~RS_KernelDataManager() = default;

    /**
     * @brief Put the built form into the kernel context.
     */
    virtual void commit() = 0;

    /**
     * @brief Take the built form out of the kernel context.
     */
    virtual void decommit() = 0;

    /**
     * @brief Give back every reference this holds while it waits in a transaction's staging,
     *        keeping the context and the wid untouched.
     */
    virtual void retire() {}

    /**
     * @brief Take back what retire gave up.
     */
    virtual void unretire() {}
};

}  // namespace rise

#endif  // RS_KERNEL_DATA_MANAGER_H
