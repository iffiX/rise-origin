// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_KERNEL_ID_MANAGER_H
#define RS_KERNEL_ID_MANAGER_H

#include <array>
#include <string>
#include <unordered_map>
#include <vector>

#include "rise_origin/utils/rs_def.h"

namespace rise {

class RS_KernelManager;

/**
 * @brief The kind of id a registration takes.
 */
RS_ENUM(
    RSE_KernelIdType,
    RIndex,
    (RSE_KERNEL_ID_ENTITY, 0),
    (RSE_KERNEL_ID_ESSENCE, 1),
    (RSE_KERNEL_ID_RESOURCE, 2),
    (RSE_KERNEL_ID_RECORD, 3),
    (RSE_KERNEL_ID_SIGNAL, 4)
)

/**
 * @brief Owner of the worker-local ids: hands out a wid of each kind, keeps the gid behind every
 *        entity and essence wid and the name behind every entity wid, and mirrors the gid tables
 *        onto the device.
 * @details A wid is a resource of the data manager holding it: taken when the manager is built,
 * given back when it is destroyed, handed out again to the next manager of the kind. The device
 * computes with wids; a record leaving the device gathers its gid through the tables.
 */
class RS_KernelIdManager {
   public:
    RS_KernelIdManager() = default;

    /*****************************************************************
     * Life methods
     *****************************************************************/
    /**
     * @brief Bind to the kernel manager and set every counter to its start.
     */
    void init(RS_KernelManager *kernel_manager);

    /**
     * @brief Drop every wid, name and gid.
     */
    void free();

    /*****************************************************************
     * Id methods
     *****************************************************************/
    /**
     * @brief Take a free wid of the kind for a name and remember its gid.
     */
    RIndex acquire(RSE_KernelIdType type, const std::string &name, RGid gid);

    /**
     * @brief Give a wid back, so the next acquire of the kind may hand it out again.
     */
    void release(RSE_KernelIdType type, RIndex wid);

    /**
     * @brief Returns the name of the entity holding the wid, empty when none does.
     */
    [[nodiscard]] std::string findEntityName(RIndex wid) const;

    /**
     * @brief Returns the gid of the entity holding the wid, RS_NULL_GID when none does.
     */
    [[nodiscard]] RGid findEntityGid(RIndex wid) const;

    /*****************************************************************
     * Gid table methods
     *****************************************************************/
    /**
     * @brief Mark the gid tables as modified so the next sync pushes them to the device.
     */
    void markGidTableModified();

    /**
     * @brief Whether the gid tables have been modified since the last sync.
     */
    [[nodiscard]] bool isGidTableModified() const;

    /**
     * @brief If modified, write the entity and essence gid tables to the device, the floor and the
     *        cosmic background at their reserved wids, clearing the modified flag.
     */
    void syncGidTableIfNeeded(RGid floor_gid, RGid cosmic_background_gid);

   private:
    static constexpr RSize _id_type_num = RSE_KERNEL_ID_SIGNAL + 1;

    RS_KernelManager *_kernel_manager = nullptr;

    /// Next never-issued wid of each kind.
    std::array<RIndex, _id_type_num> _next_wids{};

    /// Released wids of each kind, handed out again before the counter moves.
    std::array<std::vector<RIndex>, _id_type_num> _free_wids;

    /// Name of the entity behind each live entity wid.
    std::unordered_map<RIndex, std::string> _entity_names;

    /// Gid behind each entity wid and each essence wid, RS_NULL_GID where none is live.
    std::vector<RGid> _entity_gid_of_wid;
    std::vector<RGid> _essence_gid_of_wid;
    bool _is_gid_table_modified = false;

    /**
     * @brief Write a gid into a table at a wid, growing the table to reach it.
     */
    void _writeGidTable(std::vector<RGid> &table, RIndex wid, RGid gid);
};

}  // namespace rise

#endif  // RS_KERNEL_ID_MANAGER_H
