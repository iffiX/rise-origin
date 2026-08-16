// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_OBJECTED_CLASS_METADATA_H
#define RS_WORLD_OBJECTED_CLASS_METADATA_H

#include <string>

#include "rise_origin/utils/rs_def.h"

namespace rise {

/**
 * @brief Base of the metadata describing a record or a signal, which are both objected classes.
 * @details An objected class is a root holding a memory section plus sub-objects reading columns
 * out of it, so its metadata is a root layer and one sub-object layer. The metadata carries only
 * numbers and field names, enough for a reader to size a section, lay the class over it, and find
 * the memory of each layer, and never the column data itself. Layers that were stored together in
 * one field carry the same field name. It is a type container with no members of its own, so every
 * metadata class inherits it and names both layers unqualified.
 */
struct RS_WorldObjectedClassMetaDataBase {
    /// Structure of one sub-object.
    struct ObjectInfo {
        /// Number of entries the sub-object holds.
        RBigSize object_num = 0;

        /// Bytes the sub-object needs.
        RBigSize required_memory_size = 0;

        /// Field this sub-object's memory was stored in, empty when it has none.
        std::string field_name;

        template <typename Serializer>
        void serialize(Serializer& s) {
            s("object_num", object_num);
            s("required_memory_size", required_memory_size);
            s("field_name", field_name);
        }
    };

    /// Structure of one root.
    struct RootInfo {
        /// Whether the class holds a reading or a value for this step.
        bool is_valid = false;

        /// Bytes the whole class needs, the root head and every sub-object together.
        RBigSize required_memory_size = 0;

        /// Field this root's own memory was stored in, empty when it has none.
        std::string field_name;

        template <typename Serializer>
        void serialize(Serializer& s) {
            s("is_valid", is_valid);
            s("required_memory_size", required_memory_size);
            s("field_name", field_name);
        }
    };
};

}  // namespace rise

#endif  // RS_WORLD_OBJECTED_CLASS_METADATA_H
