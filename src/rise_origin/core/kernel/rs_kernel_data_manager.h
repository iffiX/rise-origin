// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_KERNEL_DATA_MANAGER_H
#define RS_KERNEL_DATA_MANAGER_H

namespace rise {

/**
 * @brief A sub manager whose built form enters the kernel context at a commit and leaves at a
 *        decommit.
 * @details The constructor registers the name and the id, takes references and reads the managers
 * this one depends on. build reads and writes this manager only, so the kernel manager may run it
 * on another thread.
 */
class RS_KernelDataManager {
   public:
    virtual ~RS_KernelDataManager() = default;

    /**
     * @brief Generate the built form and allocate its buffers.
     * @throws RS_InvalidCharacterizationException if the characterization does not hold up.
     */
    virtual void build() = 0;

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
