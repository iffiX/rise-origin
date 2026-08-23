// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RSC_CONTROLLER_H
#define RSC_CONTROLLER_H

#include "rise_origin/rsc/rsc_base.h"
#include "rsc_controller_base.h"

namespace rise {

namespace rsc {

/**
 * @brief A local controller: its records and signals go to the in-process callback, which is the
 * only reader that can take them on the device.
 */
class RSC_ControllerLocal : public RSC_ControllerBase {
   public:
    /// Whether records and signals are read on the host or the device.
    bool is_host = true;

    bool operator==(const RSC_ControllerLocal& other) const;

   protected:
    void _validate(RS_RSCValidator& validator) const override;
    void _read(const RS_RSCFileTreeReader& tree) override;
    void _write(RS_RSCFileTreeWriter& tree) const override;
    void _deserialize(RS_RSCArchive& archive) override;
    void _serialize(RS_RSCArchive& archive) const override;
    RSCRef<RSC_Base> _shallowCopy() const override { return RSCRef<RSC_Base>::fromThis(this); }
};

/**
 * @brief A remote controller: its records and signals flow to the one remote sink rather than
 * the in-process callback.
 */
class RSC_ControllerRemote : public RSC_ControllerBase {
   public:
    bool operator==(const RSC_ControllerRemote& other) const;

   protected:
    void _validate(RS_RSCValidator& validator) const override;
    void _read(const RS_RSCFileTreeReader& tree) override;
    void _write(RS_RSCFileTreeWriter& tree) const override;
    void _deserialize(RS_RSCArchive& archive) override;
    void _serialize(RS_RSCArchive& archive) const override;
    RSCRef<RSC_Base> _shallowCopy() const override { return RSCRef<RSC_Base>::fromThis(this); }
};

}  // namespace rsc

}  // namespace rise

#endif  // RSC_CONTROLLER_H
