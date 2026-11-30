// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_KERNEL_TRANSFORM_MANAGER_H
#define RS_KERNEL_TRANSFORM_MANAGER_H

#include "rise_origin/core/rs_world_signal.h"
#include "rise_origin/rsc/signal/rsc_mechanical.h"
#include "rise_origin/utils/data/rs_variant.h"
#include "rise_origin/utils/memory/rs_memory.h"
#include "rise_origin/utils/rs_def.h"
#include "rs_kernel_data_manager.h"
#include "rs_kernel_id_registration.h"
#include "rs_kernel_structure_voxel_manager.h"

namespace rise {

class RS_KernelManager;

/**
 * @brief Manager for a single transform signal.
 */
class RS_KernelTransformManager : public RS_KernelDataManager {
   public:
    using SupportedRSC = RS_Variant<rsc::RSC_Transform>;

    /**
     * @brief Bind the signal and reference its emitting structure. Transform applies to the
     *        whole structure.
     * @throws RS_InvalidCharacterizationException if the characterization does not hold up.
     */
    RS_KernelTransformManager(
        RS_KernelManager *kernel_manager,
        const SupportedRSC &transform_rsc,
        RGid gid
    );

    /**
     * @brief Build the host and device signal buffers.
     */
    void build() override;

    /**
     * @brief Commit the built signal to the kernel context.
     */
    void commit() override;

    /**
     * @brief Decommit the signal from the kernel context.
     */
    void decommit() override;

    /**
     * @brief True iff a controllable signal value is present (true once
     *        initialized; kept for the uniform controller sync loop).
     */
    bool hasControllerSignal();

    /**
     * @brief Sync the transform signal between host and device, during the device side application
     * time, the signal is reset to identity so the transform applies once.
     */
    void syncControllerSignal(RS_DeviceLocation target);

    /**
     * @brief Read the staged controller signal on the target device.
     */
    RS_WorldTransformSignal getControllerSignal(RS_DeviceLocation target);

    /**
     * @brief Whether a synced transform that moves static voxels is not yet applied.
     */
    bool isStaticRebuildPending() const;

    /**
     * @brief Clear the static rebuild pending flag.
     */
    void clearStaticRebuildPending();

    /**
     * @brief Name of the bound signal.
     */
    std::string getSignalName() const;

    /**
     * @brief Name of the controller that drives this signal.
     */
    std::string getSignalControllerName() const;

    /**
     * @brief Name of the structure this transform targets.
     */
    std::string getStructureName() const;

    /**
     * @brief Global id of the bound signal entry.
     */
    RIndex getWid() const;

    /**
     * @brief Gid of this characterization.
     */
    RGid getGid() const;

    /**
     * @brief Global id of the structure this transform targets.
     */
    RIndex getStructureWid() const;

    /**
     * @brief Gid of the structure this is built on.
     */
    RGid getStructureGid() const;

   private:
    RS_KernelManager *_kernel_manager = nullptr;
    std::unique_ptr<RS_MemoryScopedProvider> _scoped_device_provider;

    /// Gid of the structure the signal is bound to.
    RIndex _structure_wid = RS_NULL_INDEX;
    RGid _structure_gid = RS_NULL_GID;
    RS_KernelIdRegistration _signal_registration;

    bool _is_kernel_data_inited = false;
    bool _is_static_rebuild_pending = false;

    SupportedRSC _rsc;

    // Transform signal data
    RHandle _transform_signal = RS_NULL_HANDLE;
    RS_MemoryPtr _host_signal_buffer;
    RS_MemoryPtr _device_signal_buffer;
    RS_WorldTransformSignal _host_signal;
    RS_WorldTransformSignal _device_signal;

    void _initKernelData();

    void _freeKernelData();

    static bool _isIdentitySignal(const RS_WorldTransformSignal &signal);

    static void _writeIdentitySignal(RS_WorldTransformSignal &signal);
};

}  // namespace rise

#endif  // RS_KERNEL_TRANSFORM_MANAGER_H
