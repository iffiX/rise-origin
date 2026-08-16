// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RSPY_NANOBIND_H
#define RSPY_NANOBIND_H

#include <nanobind/nanobind.h>
#include <nanobind/ndarray.h>
#include <nanobind/operators.h>
#include <nanobind/stl/array.h>
#include <nanobind/stl/bind_vector.h>
#include <nanobind/stl/chrono.h>
#include <nanobind/stl/function.h>
#include <nanobind/stl/map.h>
#include <nanobind/stl/optional.h>
#include <nanobind/stl/pair.h>
#include <nanobind/stl/shared_ptr.h>
#include <nanobind/stl/string.h>
#include <nanobind/stl/tuple.h>
#include <nanobind/stl/unique_ptr.h>
#include <nanobind/stl/vector.h>

#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "rise_origin/core/rs_world_callback.h"
#include "rise_origin/core/rs_world_controller.h"
#include "rise_origin/core/rs_world_def.h"
#include "rise_origin/core/rs_world_handle.h"
#include "rise_origin/core/rs_world_record.h"
#include "rise_origin/core/rs_world_session.h"
#include "rise_origin/core/rs_world_session_component.h"
#include "rise_origin/core/rs_world_signal.h"
#include "rise_origin/rise_origin.h"
#include "rise_origin/rsc/rs_rsc_archive.h"
#include "rise_origin/rsc/rs_rsc_file.h"
#include "rise_origin/rsc/rs_rsc_validator.h"
#include "rise_origin/utils/memory/rs_device.h"
#include "rise_origin/utils/rs_def.h"
#include "rise_origin/utils/string/rs_string.h"

// These vectors are bound as opaque list-like objects (see rspy_init_def.cpp), so the stl/vector.h
// caster must be disabled for them or nanobind rejects binding a type it already intercepts.
NB_MAKE_OPAQUE(std::vector<int16_t>)
NB_MAKE_OPAQUE(std::vector<uint16_t>)
NB_MAKE_OPAQUE(std::vector<int32_t>)
NB_MAKE_OPAQUE(std::vector<uint32_t>)
NB_MAKE_OPAQUE(std::vector<int64_t>)
NB_MAKE_OPAQUE(std::vector<uint64_t>)
NB_MAKE_OPAQUE(std::vector<char>)
NB_MAKE_OPAQUE(std::vector<unsigned char>)
NB_MAKE_OPAQUE(std::vector<bool>)
NB_MAKE_OPAQUE(std::vector<float>)
NB_MAKE_OPAQUE(std::vector<double>)
NB_MAKE_OPAQUE(std::vector<std::string>)
NB_MAKE_OPAQUE(std::vector<RS_MathExprToken>)

namespace nb = nanobind;
using namespace rise;
using namespace rise::rsc;

/**
 * @brief Whether Python is up.
 */
inline bool rspyIsPythonInitialized() { return Py_IsInitialized() != 0; }

/**
 * @brief Whether Python has begun finishing, which it only names publicly from 3.13 on.
 * @details Python kills any thread that takes the GIL once it starts finishing, and it does so by
 * unwinding that thread through whatever C++ frame asked, which ends the process. An engine thread
 * reads this before it asks for the GIL, and leaves the work undone when it reads true.
 */
inline bool rspyIsPythonFinishing() {
#if PY_VERSION_HEX >= 0x030D0000
    return Py_IsFinalizing() != 0;
#else
    return _Py_IsFinalizing() != 0;
#endif
}

#endif  // RSPY_NANOBIND_H
