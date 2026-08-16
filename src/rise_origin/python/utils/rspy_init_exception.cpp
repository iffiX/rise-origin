// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "utils/rspy_init_exception.h"

void initRSPYException(nb::module_ &m) {
    nb::exception<RS_BaseException>(m, "RS_BaseException");
    rspyBindException<RS_LogicException>(m, "RS_LogicException", "RS_BaseException");
    rspyBindException<RS_InvalidArgumentException>(
        m, "RS_InvalidArgumentException", "RS_LogicException"
    );
    rspyBindException<RS_OutOfBoundsException>(
        m, "RS_OutOfBoundsException", "RS_InvalidArgumentException"
    );
    rspyBindException<RS_InvalidCastException>(
        m, "RS_InvalidCastException", "RS_InvalidArgumentException"
    );
    rspyBindException<RS_InvalidConversionException>(
        m, "RS_InvalidConversionException", "RS_InvalidArgumentException"
    );
    rspyBindException<RS_InvalidCharacterizationException>(
        m, "RS_InvalidCharacterizationException", "RS_LogicException"
    );
    rspyBindException<RS_NotFoundException>(m, "RS_NotFoundException", "RS_LogicException");
    rspyBindException<RS_DuplicateException>(m, "RS_DuplicateException", "RS_LogicException");
    rspyBindException<RS_InvalidOperationException>(
        m, "RS_InvalidOperationException", "RS_LogicException"
    );
    rspyBindException<RS_UninitializedException>(
        m, "RS_UninitializedException", "RS_InvalidOperationException"
    );
    rspyBindException<RS_ReinitializedException>(
        m, "RS_ReinitializedException", "RS_InvalidOperationException"
    );
    rspyBindException<RS_ClosedException>(m, "RS_ClosedException", "RS_InvalidOperationException");
    rspyBindException<RS_InvalidAccessException>(
        m, "RS_InvalidAccessException", "RS_InvalidOperationException"
    );
    rspyBindException<RS_NotSupportedException>(m, "RS_NotSupportedException", "RS_LogicException");
    rspyBindException<RS_NotImplementedException>(
        m, "RS_NotImplementedException", "RS_NotSupportedException"
    );
    rspyBindException<RS_DeprecatedFeatureException>(
        m, "RS_DeprecatedFeatureException", "RS_NotSupportedException"
    );
    rspyBindException<RS_RuntimeException>(m, "RS_RuntimeException", "RS_BaseException");
    rspyBindException<RS_IOException>(m, "RS_IOException", "RS_RuntimeException");
    rspyBindException<RS_MemoryException>(m, "RS_MemoryException", "RS_RuntimeException");
    rspyBindException<RS_ExecutionException>(m, "RS_ExecutionException", "RS_RuntimeException");
    rspyBindException<RS_CommunicationException>(
        m, "RS_CommunicationException", "RS_RuntimeException"
    );
    rspyBindException<RS_ConcurrencyException>(m, "RS_ConcurrencyException", "RS_RuntimeException");
    rspyBindException<RS_SerializationException>(
        m, "RS_SerializationException", "RS_RuntimeException"
    );
}
