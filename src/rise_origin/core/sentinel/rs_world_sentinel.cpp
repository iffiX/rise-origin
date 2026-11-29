// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rs_world_sentinel.h"

#include <string>
#include <utility>
#include <vector>

#include "rise_origin/core/supervisor/rs_world_supervisor.h"
#include "rise_origin/core/worker/rs_world_worker.h"
#include "rise_origin/utils/rs_conf.h"
#include "rise_origin/utils/rs_exception.h"

namespace rise {

void RS_WorldSentinel::init() {
    if (logging::get("root")) _logger = logging::get("root")->clone("world sentinel");
}

void RS_WorldSentinel::start(RS_WorldModuleWeakReference<RS_WorldSupervisor> supervisor) {
    _supervisor = std::move(supervisor);
}

void RS_WorldSentinel::stop() { _supervisor.reset(); }

void RS_WorldSentinel::free() {
    std::lock_guard lock(_worker_mutex);
    _workers.clear();
}

void RS_WorldSentinel::registerWorker(
    RIndex worker_id,
    RS_WorldModuleWeakReference<RS_WorldWorker> worker
) {
    std::lock_guard lock(_worker_mutex);
    _workers[worker_id] = std::move(worker);
}

void RS_WorldSentinel::raiseFaults(const RS_WorldFaultReport &report) {
    std::lock_guard report_lock(_report_mutex);

    std::string reason;
    std::vector<RS_WorldCharacterizationName> names;
    bool is_worker_broken = false;
    for (const RS_WorldFault &fault : report.faults) {
        if (!reason.empty()) reason += "; ";
        reason += fault.name.name.empty() ? fault.reason
                                          : fault.reason + " in '" + fault.name.name + "'";
        if (fault.type == RSE_WORLD_FAULT_STRUCTURE_INVALID) names.push_back(fault.name);
        if (fault.type == RSE_WORLD_FAULT_WORKER_BROKEN) is_worker_broken = true;
        RS_LOG(
            _logger,
            warn,
            "Worker {} found fault {}: {}.",
            report.worker_id,
            fault.name.name,
            fault.reason
        );
    }

    RS_WorldFaultVerdict verdict;
    verdict.fault_id = report.fault_id;
    verdict.verdict = RSE_WORLD_SENTINEL_VERDICT_CONTINUE;
    std::vector<RIndex> worker_ids{report.worker_id};
    try {
        // The scene first: nothing runs on the worker until the response has landed.
        RS_MODULE_SYNC(_supervisor, interruptWorkers, worker_ids, reason);

        if (is_worker_broken) {
            verdict.verdict = RSE_WORLD_SENTINEL_VERDICT_TERMINATE;
            verdict.reason = "world aborted: " + reason;
        } else if (names.size() > RS_WORLD_SENTINEL_PURGE_CEILING) {
            verdict.verdict = RSE_WORLD_SENTINEL_VERDICT_TERMINATE;
            verdict.reason = "world aborted: sentinel purge ceiling exceeded";
        } else if (names.empty()) {
            verdict.verdict = RSE_WORLD_SENTINEL_VERDICT_TERMINATE;
            verdict.reason = "world aborted: unrecoverable degenerate time step";
        }

        if (verdict.verdict == RSE_WORLD_SENTINEL_VERDICT_CONTINUE) {
            RS_MODULE_SYNC(_supervisor, purge, report.worker_id, names, reason);
        } else {
            RS_MODULE_SYNC(
                _supervisor,
                terminateWorld,
                RSE_WORLD_END_FAILED_WITH_SIMULATION_EXCEPTION,
                verdict.reason
            );
        }
        RS_MODULE_SYNC(_supervisor, resumeWorkers, worker_ids);
    } catch (const RS_CommunicationException &) {
        verdict.verdict = RSE_WORLD_SENTINEL_VERDICT_TERMINATE;
        verdict.reason = "world aborted: supervisor is gone";
    }

    RS_WorldModuleWeakReference<RS_WorldWorker> worker;
    {
        std::lock_guard lock(_worker_mutex);
        auto it = _workers.find(report.worker_id);
        if (it != _workers.end()) worker = it->second;
    }
    try {
        RS_MODULE_SYNC(worker, deliverVerdict, verdict);
    } catch (const RS_CommunicationException &) {
    }
}

}  // namespace rise
