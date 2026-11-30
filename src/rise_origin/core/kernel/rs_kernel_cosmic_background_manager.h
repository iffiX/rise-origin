// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_KERNEL_COSMIC_BACKGROUND_MANAGER_H
#define RS_KERNEL_COSMIC_BACKGROUND_MANAGER_H

#include <string>

#include "hosek-wilkie/hosek-wilkie.hpp"
#include "rise_origin/core/kernel/rs_kernel_entity_manager.h"
#include "rise_origin/core/kernel/rs_kernel_texture_manager.h"
#include "rise_origin/rsc/entity/rsc_cosmic_background.h"
#include "rise_origin/utils/data/rs_variant.h"

namespace rise {

class RS_KernelManager;

/**
 * @brief Owns the cosmic background. Writes ctx.cosmic_background_vision_mem on the kernel
 *        and owns the cooked Hosek-Wilkie sky state. The Uniform background resolves its
 *        texture_reference through the texture manager (constant color or procedural grid).
 */
class RS_KernelCosmicBackgroundManager : public RS_KernelEntityManager {
   public:
    using SupportedRSC = RS_Variant<
        rsc::RSC_CosmicBackgroundUniform,
        rsc::RSC_CosmicBackgroundGradient,
        rsc::RSC_CosmicBackgroundHosekWilkie>;

    /**
     * @brief Bind to the kernel manager, reference the Uniform texture, and cook the background
     *        state host side.
     */
    RS_KernelCosmicBackgroundManager(
        RS_KernelManager *kernel_manager,
        const SupportedRSC &cosmic_rsc,
        RGid gid
    );

    /**
     * @brief Build nothing. The background state is written at the commit.
     */
    void build() override;

    /**
     * @brief Commit the cosmic background to the kernel context.
     */
    void commit() override;

    /**
     * @brief Decommit the cosmic background from the kernel context.
     */
    void decommit() override;

    /**
     * @brief Retire the cosmic background's texture reference.
     */
    void retire() override;

    /**
     * @brief Unretire the cosmic background's texture reference.
     */
    void unretire() override;

    /**
     * @brief Mark the cosmic background frozen. Only records the state for dispatch uniformity.
     */
    void freeze() override;

    /**
     * @brief Mark the cosmic background unfrozen. Only records the state for dispatch uniformity.
     */
    void unfreeze() override;

    /**
     * @brief Whether the cosmic background is currently frozen.
     */
    [[nodiscard]] bool isFrozen() const override;

    /**
     * @brief Gid of the cosmic background entity.
     */
    [[nodiscard]] RGid getGid() const;

    /**
     * @brief Name of the cosmic background entity.
     */
    [[nodiscard]] std::string getEntityName() const;

   private:
    RS_KernelManager *_kernel_manager = nullptr;
    RGid _gid = RS_NULL_GID;

    RS_KernelTextureReference _texture_reference;

    SupportedRSC _rsc;

    bool _is_kernel_data_inited = false;

    /// Frozen state tracked for dispatch uniformity; a cosmic background has no kernel data to
    /// pause.
    bool _is_frozen = false;

    /**
     * @brief Dispatch the active variant to the matching update path.
     */
    void _updateKernelData();

    /**
     * @brief Uniform background: resolve texture_reference through the texture manager to a
     *        constant color (CONSTANT) or a procedural grid handle (GRID).
     */
    void _updateKernelUniformData(const rsc::RSC_CosmicBackgroundUniform &uniform);

    /**
     * @brief Two-tone gradient sky with sun disk.
     */
    void _updateKernelGradientData(const rsc::RSC_CosmicBackgroundGradient &gradient);

    /**
     * @brief Hosek-Wilkie analytic clear-sky; cooks the 27-coefficient state on the host.
     */
    void _updateKernelHosekWilkieData(const rsc::RSC_CosmicBackgroundHosekWilkie &hosek);

    /// Per-channel Hosek-Wilkie radiance at (cos_theta, cos_gamma), mirroring
    /// the kernel-side _evalCosmicBackgroundHosekWilkie formula in double precision.
    static double _evalHosekChannel(
        const ArHosekSkyModelState *state,
        int ch,
        double cos_theta,
        double cos_gamma
    );
};

}  // namespace rise

#endif  // RS_KERNEL_COSMIC_BACKGROUND_MANAGER_H
