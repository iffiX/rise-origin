// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "common/rspy_common.h"

void initRSPYCommon(nb::module_ &m) {
    rspyRegisterVectorView(m);
    rspyRegisterNdArray(m);
}
