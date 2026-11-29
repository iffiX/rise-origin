// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_SENTINEL_H
#define RS_WORLD_SENTINEL_H

#include <mutex>
#include <unordered_map>

#include "rise_origin/core/common/rs_world_fault.h"
#include "rise_origin/core/common/rs_world_module.h"
#include "rise_origin/utils/rs_def.h"
#include "rise_origin/utils/rs_logging.h"

namespace rise {

class RS_WorldWorker;
class RS_WorldSupervisor;

/**
 * @brief Takes the fault reports of the workers, protects the scene, picks a response and
 *        drives the supervisor through it, then sends the worker its verdict.
 * @details One report is handled at a time. The scene is protected first: every transaction
 * touching the reporting worker is taken back and new ones are held. Then the response is
 * picked, a purge of the structures at fault or the end of the world, and the workers are
 * resumed. The sentinel holds no world, no log and no manager, only its references to the
 * supervisor and to the workers that registered.
 */
class RS_WorldSentinel : public RS_WorldModule<RS_WorldSentinel> {
   public:
    RS_WorldSentinel() = default;

    RS_WorldSentinel(const RS_WorldSentinel &) = delete;
    RS_WorldSentinel &operator=(const RS_WorldSentinel &) = delete;

    /*****************************************************************
     * Life methods
     *****************************************************************/
    /**
     * @brief Take the logger.
     */
    void init();

    /**
     * @brief Take the supervisor.
     */
    void start(RS_WorldModuleWeakReference<RS_WorldSupervisor> supervisor);

    /**
     * @brief Give the supervisor up.
     */
    void stop();

    /**
     * @brief Forget every worker.
     */
    void free();

    /*****************************************************************
     * Worker actions
     *****************************************************************/
    /**
     * @brief Record a worker that started, so a verdict can reach it.
     */
    void registerWorker(RIndex worker_id, RS_WorldModuleWeakReference<RS_WorldWorker> worker);

    /**
     * @brief Handle one fault report start to end and deliver the verdict to the worker that
     *        raised it. Returns once the verdict is delivered.
     */
    void raiseFaults(const RS_WorldFaultReport &report);

   private:
    std::shared_ptr<logging::logger> _logger;
    RS_WorldModuleWeakReference<RS_WorldSupervisor> _supervisor;

    /// Every worker that registered, keyed by id.
    std::unordered_map<RIndex, RS_WorldModuleWeakReference<RS_WorldWorker>> _workers;

    /// Guards the workers.
    std::mutex _worker_mutex;

    /// Locked for a whole report. Reports are handled one at a time.
    std::mutex _report_mutex;
};

}  // namespace rise

#endif  // RS_WORLD_SENTINEL_H
