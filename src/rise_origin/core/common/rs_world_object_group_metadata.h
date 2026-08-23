// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_OBJECT_GROUP_METADATA_H
#define RS_WORLD_OBJECT_GROUP_METADATA_H

#include <string>

#include "rise_origin/utils/memory/rs_memory.h"
#include "rise_origin/utils/rs_def.h"

namespace rise {

/**
 * @brief Base of the metadata describing a record or a signal, which are both object groups.
 * @details An object group is a root holding a memory section plus objects reading columns out of
 * it, so its metadata is one root and a group of objects. The metadata carries only numbers and
 * field names, enough for a reader to size a section, lay the group over it, and find the memory of
 * the root and of each object, and never the column data itself. Objects that were stored together
 * in one field carry the same field name. It is a type container with no members of its own, so
 * every metadata class inherits it and names the root and the objects unqualified.
 */
struct RS_WorldObjectGroupMetaDataBase {
    /// Structure of one object.
    struct ObjectInfo {
        /// Number of entries the object holds.
        RBigSize object_num = 0;

        /// Bytes the object needs.
        RBigSize required_memory_size = 0;

        /// Field this object's memory was stored in, empty when it has none.
        std::string field_name;

        template <typename Serializer>
        void serialize(Serializer& s) {
            s("object_num", object_num);
            s("required_memory_size", required_memory_size);
            s("field_name", field_name);
        }
    };

    /// One object's metadata and the memory it reads its columns out of.
    struct ObjectMemory {
        ObjectInfo* info = nullptr;
        RS_MemoryPtr memory;
    };

    /// Structure of one root.
    struct RootInfo {
        /// Whether the group holds a reading or a value for this step.
        bool is_valid = false;

        /// Bytes the whole group needs, the root head and every object together.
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

    /// The root's metadata and the memory its head sits in, empty for a signal.
    struct RootMemory {
        RootInfo* info = nullptr;
        RS_MemoryPtr memory;
    };
};

/**
 * @brief Metadata class of one record or signal.
 * @details Every record and signal names its metadata here, so a pass over an object group takes
 * the metadata from the data type instead of from a chain of type tests.
 */
template <typename Data>
struct RS_WorldMetaDataOf;

}  // namespace rise

#endif  // RS_WORLD_OBJECT_GROUP_METADATA_H
