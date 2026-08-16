// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RSPY_INIT_EXCEPTION_H
#define RSPY_INIT_EXCEPTION_H

#include "common/rspy_common.h"
#include "rise_origin/utils/rs_exception.h"

/// Bind the exception groups every module raises under.
void initRSPYException(nb::module_ &m);

/**
 * @brief Bind one exception under the group it belongs to.
 * @details A translator is tried before the ones bound before it and catches by reference, so a
 * group must be bound before what derives from it. A module binds what it raises, and the second
 * module to raise the same one finds it bound and leaves it alone.
 */
template <typename Exception>
void rspyBindException(nb::module_ &m, const char *name, const char *group_name) {
    if (nb::hasattr(m, name)) return;
    nb::exception<Exception>(m, name, m.attr(group_name).ptr());
}

#endif  // RSPY_INIT_EXCEPTION_H
