// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "utils/rspy_init_def.h"

void initRSPYDef(nb::module_ &m) {
    m.attr("RS_ENGINE_VERSION") = RS_ENGINE_VERSION;
    m.attr("RS_NULL_INDEX") = RS_NULL_INDEX;
    m.attr("RS_NULL_BIG_INDEX") = RS_NULL_BIG_INDEX;
    m.attr("RS_NULL_GID") = RS_NULL_GID;
    m.attr("RS_WORLD_TRANSACTION_MAX_SIZE") = RS_WORLD_TRANSACTION_MAX_SIZE;
    m.attr("RS_WORLD_MAX_DYNAMIC_RANGE") = RS_WORLD_MAX_DYNAMIC_RANGE;
    m.attr("RS_WORLD_MAX_STATIC_RANGE") = RS_WORLD_MAX_STATIC_RANGE;

    nb::enum_<RSE_FloatType>(m, "RSE_FloatType", nb::is_arithmetic())
        .value("RSE_FLOAT_32", RSE_FLOAT_32)
        .value("RSE_FLOAT_64", RSE_FLOAT_64)
        .export_values();

    nb::bind_vector<std::vector<int16_t>>(m, "VecInt16");
    nb::bind_vector<std::vector<uint16_t>>(m, "VecUInt16");
    nb::bind_vector<std::vector<int32_t>>(m, "VecInt32");
    nb::bind_vector<std::vector<uint32_t>>(m, "VecUInt32");
    nb::bind_vector<std::vector<int64_t>>(m, "VecInt64");
    nb::bind_vector<std::vector<uint64_t>>(m, "VecUInt64");
    nb::bind_vector<std::vector<char>>(m, "VecChar");
    nb::bind_vector<std::vector<unsigned char>>(m, "VecUChar");

    nb::bind_vector<std::vector<bool>>(m, "VecBool");
    nb::bind_vector<std::vector<float>>(m, "VecFloat");
    nb::bind_vector<std::vector<double>>(m, "VecDouble");

    nb::bind_vector<std::vector<std::string>>(m, "VecString");
    nb::bind_vector<std::vector<RS_MathExprToken>>(m, "VecMathExprToken");
}
