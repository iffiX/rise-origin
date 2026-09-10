// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_OBJECT_GROUP_COPY_H
#define RS_WORLD_OBJECT_GROUP_COPY_H

#include <type_traits>

#include "rise_origin/utils/memory/rs_memory.h"
#include "rise_origin/utils/rs_def.h"
#include "rs_world_record_metadata.h"
#include "rs_world_signal_metadata.h"

namespace rise {

/**
 * @brief Returns the bytes one record or signal takes, rounded up to its alignment.
 */
template <typename Variant>
RBigSize getObjectGroupSize(const Variant &group, RBigSize align_size) {
    RBigSize group_size = 0;
    group.visit([&group_size](const auto &held) {
        typename RS_WorldMetaDataOf<std::decay_t<decltype(held)>>::Type metadata;
        metadata.fromData(held);
        group_size = metadata.required_memory_size;
    });
    return (group_size + align_size - 1) / align_size * align_size;
}

/**
 * @brief Lays one record or signal over the given memory and copies every byte into it.
 * @details A record is not always one block, since its objects can come from different buffers,
 * so the root head and each object are copied one at a time.
 */
template <typename Variant>
void copyObjectGroup(const Variant &source, Variant &target, const RS_MemoryPtr &memory) {
    source.visit([&target, &memory](const auto &held) {
        using Data = std::decay_t<decltype(held)>;
        typename RS_WorldMetaDataOf<Data>::Type metadata;
        metadata.fromData(held);

        Data copy;
        metadata.toData(memory, copy);

        auto source_root = getRoot(metadata, held);
        auto copy_root = getRoot(metadata, copy);
        if (!source_root.memory.empty() && !copy_root.memory.empty()) {
            copy_root.memory.copyFrom(source_root.memory, source_root.memory.size());
        }

        auto source_objects = getObjects(metadata, held);
        auto copy_objects = getObjects(metadata, copy);
        for (RIndex i = 0; i < RIndex(source_objects.size()); i++) {
            RBigSize object_size = source_objects[i].info->required_memory_size;
            if (object_size == 0 || source_objects[i].memory.empty() ||
                copy_objects[i].memory.empty()) {
                continue;
            }
            copy_objects[i].memory.copyFrom(source_objects[i].memory, object_size);
        }
        target = copy;
    });
}

}  // namespace rise

#endif  // RS_WORLD_OBJECT_GROUP_COPY_H
