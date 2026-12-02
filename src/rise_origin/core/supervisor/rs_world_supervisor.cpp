// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rs_world_supervisor.h"

#include <algorithm>
#include <chrono>
#include <map>
#include <set>
#include <tuple>
#include <utility>

#include "rise_origin/core/local/rs_world_local_server.h"
#include "rise_origin/core/remote/rs_world_remote_server.h"
#include "rise_origin/core/service/rs_world_service_characterization_store.h"
#include "rise_origin/core/service/rs_world_service_id_generator.h"
#include "rise_origin/core/worker/rs_world_worker.h"
#include "rise_origin/utils/rs_conf.h"
#include "rise_origin/utils/rs_exception.h"
#include "rise_origin/utils/string/rs_format.h"

using namespace rise::rsc;

namespace rise {

/*****************************************************************
 * Life methods
 *****************************************************************/
void RS_WorldSupervisor::init(const RSC_SimulationUserAuthenticationConstant &authentication) {
    if (logging::get("root")) _logger = logging::get("root")->clone("world supervisor");
    _validator = std::make_unique<RS_RSCValidator>();
    _database = std::make_unique<RS_WorldSupervisorDatabase>(authentication);
    _message_log = std::make_unique<RS_WorldMessageLog>();
}

void RS_WorldSupervisor::start(
    RS_WorldModuleWeakReference<RS_WorldServiceIdGenerator> id_generator,
    RS_WorldModuleWeakReference<RS_WorldServiceCharacterizationStore> characterization_store
) {
    {
        std::lock_guard lock(_transaction_mutex);
        _id_generator = std::move(id_generator);
        _characterization_store = std::move(characterization_store);
        _is_started = true;
    }
    _transaction_cv.notify_all();
}

void RS_WorldSupervisor::stop() {
    // Everything still waiting is dropped with no result. The servers are stopped before the
    // supervisor, and each has finished the tasks it owed by then.
    {
        std::lock_guard lock(_transaction_mutex);
        if (!_is_started) return;
        _is_started = false;
        _is_stopped = true;
        for (auto &[id, transaction] : _in_flight_transactions) {
            _lock_table.releaseRows(transaction.id);
        }
        _in_flight_transactions.clear();
        for (auto &transaction : _suspended_transactions) {
            _lock_table.cancelWaitingRows(transaction.id);
        }
        _suspended_transactions.clear();
    }
    _transaction_cv.notify_all();
    if (_message_log) _message_log->close();
}

void RS_WorldSupervisor::free() {
    {
        std::lock_guard lock(_worker_mutex);
        _workers.clear();
        _unassigned_world.reset();
    }
    {
        std::lock_guard lock(_server_mutex);
        _local_server.reset();
        _remote_servers.clear();
    }
    {
        std::lock_guard lock(_admitted_user_mutex);
        _admitted_users.clear();
    }
    {
        std::lock_guard lock(_transaction_mutex);
        _suspended_transactions.clear();
        _in_flight_transactions.clear();
        _lock_table = RS_WorldSupervisorLockTable();
        _id_generator.reset();
        _characterization_store.reset();
    }
    _message_log.reset();
    _database.reset();
    _validator.reset();
}

void RS_WorldSupervisor::loadWorld(const RSC_World &world) {
    _database->setWorldName(world.name);
    _database->setSimulation(*world.simulation);
    std::lock_guard lock(_worker_mutex);
    _unassigned_world = std::make_unique<RSC_World>(world);
}

/*****************************************************************
 * Registration actions
 *****************************************************************/
void RS_WorldSupervisor::registerWorker(
    RIndex worker_id,
    RS_WorldModuleWeakReference<RS_WorldWorker> worker,
    const RS_WorldWorkerConfig &config
) {
    std::unique_ptr<RSC_World> world;
    {
        std::lock_guard lock(_worker_mutex);
        Worker &entry = _workers[worker_id];
        entry.worker = worker;
        entry.name = config.name;
        entry.state = RSE_WORLD_WORKER_UNSYNCED;
        world = std::move(_unassigned_world);
    }

    // The loaded world goes through the same preparation as a transaction, so its names, gids and
    // dependencies reach the database the same way.
    RS_WorldTransaction loaded_transaction;
    if (world) {
        auto &commands = loaded_transaction.commands;
        for (RIndex i = 0; i < world->resources.size(); i++) {
            commands.push_back(
                {RSE_WORLD_COMMAND_ADD_RESOURCE, RS_Any(world->resources.getVariant(i))}
            );
        }
        for (RIndex i = 0; i < world->essences.size(); i++) {
            commands.push_back(
                {RSE_WORLD_COMMAND_ADD_ESSENCE, RS_Any(world->essences.getVariant(i))}
            );
        }
        for (RIndex i = 0; i < world->entities.size(); i++) {
            commands.push_back(
                {RSE_WORLD_COMMAND_ADD_ENTITY, RS_Any(world->entities.getVariant(i))}
            );
        }
        for (RIndex i = 0; i < world->records.size(); i++) {
            commands.push_back(
                {RSE_WORLD_COMMAND_ADD_RECORD, RS_Any(world->records.getVariant(i))}
            );
        }
        for (RIndex i = 0; i < world->signals.size(); i++) {
            commands.push_back(
                {RSE_WORLD_COMMAND_ADD_SIGNAL, RS_Any(world->signals.getVariant(i))}
            );
        }
        if (world->simulation->runtime.is_save_record) {
            for (RIndex i = 0; i < world->recorders.size(); i++) {
                commands.push_back(
                    {RSE_WORLD_COMMAND_ADD_RECORDER, RS_Any(world->recorders.getVariant(i))}
                );
            }
        }
        for (RIndex i = 0; i < world->controllers.size(); i++) {
            commands.push_back(
                {RSE_WORLD_COMMAND_ADD_CONTROLLER, RS_Any(world->controllers.getVariant(i))}
            );
        }
    }
    SubmittedTransaction loaded =
        _prepareTransaction(RS_WORLD_ROOT_USER, std::move(loaded_transaction));
    try {
        _assignTransactionCommandGids(loaded);
    } catch (const RS_CommunicationException &) {
        _endWorker(worker_id, RSE_WORLD_END_TERMINATED, "id generator is gone");
        return;
    }

    RS_WorldWorkerSync sync;
    sync.time = 0;
    sync.is_paused = config.simulation.runtime.is_paused_on_start;
    for (const SubmittedCommand &command : loaded.commands) {
        sync.commands.push_back(command.command);
    }

    RS_WorldWorkerSyncResult result;
    try {
        result = RS_MODULE_SYNC(worker, sync, sync);
    } catch (const RS_CommunicationException &) {
        _endWorker(worker_id, RSE_WORLD_END_TERMINATED, "worker is gone");
        return;
    }
    if (!result.is_success) {
        _postMessage(RSE_WORLD_MESSAGE_ERROR, result.reason);
        _endWorker(worker_id, RSE_WORLD_END_FAILED_WITH_INVALID_CONFIG, result.reason);
        return;
    }

    // The loaded commands are answered like a committed transaction's, so the database records
    // their gids the same way.
    for (RIndex i = 0; i < RIndex(loaded.commands.size()) && i < RIndex(result.reports.size());
         ++i) {
        SubmittedCommand &command = loaded.commands[i];
        const RGid gid = command.command.gid;
        command.result = gid == RS_NULL_GID ? RS_WorldTaskDataSuccess{}
                                            : RS_WorldTaskDataSuccess{RS_Any(gid)};
    }
    std::vector<SubmittedTransaction> finished;
    {
        std::lock_guard lock(_transaction_mutex);
        _writeTransactionToDatabase(loaded);
    }
    {
        std::lock_guard lock(_worker_mutex);
        _workers[worker_id].state = RSE_WORLD_WORKER_SYNCED;
    }
    _pushRouteOfController();
    {
        std::lock_guard lock(_transaction_mutex);
        _retrySuspendedTransactions(finished);
    }
    for (auto &transaction : finished) _deliverTransactionResult(transaction);
}

void RS_WorldSupervisor::registerLocalServer(
    RS_WorldModuleWeakReference<RS_WorldLocalServer> server
) {
    std::lock_guard lock(_server_mutex);
    _local_server = std::move(server);
}

RIndex RS_WorldSupervisor::registerRemoteServer(
    RS_WorldModuleWeakReference<RS_WorldRemoteServer> server
) {
    std::lock_guard lock(_server_mutex);
    _remote_servers.push_back(std::move(server));
    return RIndex(_remote_servers.size() - 1);
}

/*****************************************************************
 * Admission actions
 *****************************************************************/
RS_WorldUserAdmission RS_WorldSupervisor::admitUser(
    const std::string &user_name,
    const std::string &password,
    RSE_WorldServerType server_type,
    RIndex server_id
) {
    RS_WorldUserAdmission admission;
    if (user_name == RS_WORLD_ROOT_USER) {
        if (server_type != RSE_WORLD_SERVER_LOCAL) {
            admission.reason = "The root user is the world's own and cannot be connected as";
            return admission;
        }
        admission.user_type = RSE_WORLD_USER_TYPE_ADMINISTRATOR;
    } else {
        try {
            admission.user_type = _database->authenticate(user_name, password);
        } catch (const RS_InvalidAccessException &error) {
            admission.reason = error.what();
            return admission;
        }
    }
    {
        std::lock_guard lock(_admitted_user_mutex);
        if (_admitted_users.count(user_name) > 0) {
            admission.reason = format("User '{}' is already admitted", user_name);
            return admission;
        }
        _admitted_users[user_name] = AdmittedUser{admission.user_type, server_type, server_id};
    }
    admission.is_admitted = true;
    _pushRouteOfController();

    // What the world logged and reached before the user came goes back with the admission.
    if (_message_log) admission.messages = _message_log->getMessagesMatching();
    {
        std::lock_guard lock(_worker_mutex);
        auto it = _workers.find(RS_WORLD_LOCAL_WORKER);
        if (it != _workers.end()) {
            admission.world_status = it->second.status;
            admission.status_info = it->second.status_info;
            admission.info = it->second.info;
        }
    }
    return admission;
}

void RS_WorldSupervisor::releaseUser(const std::string &user_name) {
    {
        std::lock_guard lock(_admitted_user_mutex);
        if (_admitted_users.erase(user_name) == 0) return;
    }
    _pushRouteOfController();
    if (user_name == RS_WORLD_ROOT_USER) return;

    // What the user held goes with it, dependents first.
    RS_WorldCharacterizationNames owned = _database->findObjectsOwnedBy(user_name);
    std::vector<RS_WorldCharacterizationName> names;
    for (const std::string &name : owned.resources) {
        names.push_back({RSE_WORLD_RSC_RESOURCE, name});
    }
    for (const std::string &name : owned.essences) {
        names.push_back({RSE_WORLD_RSC_ESSENCE, name});
    }
    for (const std::string &name : owned.entities) {
        names.push_back({RSE_WORLD_RSC_ENTITY, name});
    }
    for (const std::string &name : owned.records) names.push_back({RSE_WORLD_RSC_RECORD, name});
    for (const std::string &name : owned.signals) names.push_back({RSE_WORLD_RSC_SIGNAL, name});
    for (const std::string &name : owned.recorders) {
        names.push_back({RSE_WORLD_RSC_RECORDER, name});
    }
    for (const std::string &name : owned.controllers) {
        names.push_back({RSE_WORLD_RSC_CONTROLLER, name});
    }
    if (names.empty()) return;

    RS_WorldTransaction transaction;
    std::vector<RS_WorldCharacterizationName> order = _database->findDependentsRecursively(names);
    for (const RS_WorldCharacterizationName &removed : order) {
        RS_WorldCommand command;
        command.type = getWorldRemoveCommandType(removed.type);
        command.argument = RS_Any(removed.name);
        transaction.commands.push_back(std::move(command));
    }
    try {
        submitTransaction(user_name, std::move(transaction));
    } catch (const RS_ClosedException &) {
        // An ended world has nothing left to remove.
    }
}

bool RS_WorldSupervisor::isUserAdmitted(const std::string &user_name) {
    std::lock_guard lock(_admitted_user_mutex);
    return _admitted_users.count(user_name) > 0;
}

/*****************************************************************
 * User actions
 *****************************************************************/
std::string RS_WorldSupervisor::getWorldName(const std::string &user_name) {
    return _database->getWorldName();
}

void RS_WorldSupervisor::controlWorld(
    const std::string &user_name,
    RSE_WorldSupervisorControlType control_type
) {
    _requireAdministrator(user_name, "control the world");
    if (!_isWorldLive()) return;
    std::vector<RIndex> worker_ids;
    {
        std::lock_guard lock(_worker_mutex);
        for (auto &[id, entry] : _workers) {
            if (entry.state != RSE_WORLD_WORKER_ENDED) worker_ids.push_back(id);
        }
    }
    for (RIndex worker_id : worker_ids) {
        try {
            switch (control_type) {
                case RSE_WORLD_SUPERVISOR_CONTROL_PAUSE:
                    RS_MODULE_SYNC(_findWorker(worker_id), pause);
                    break;
                case RSE_WORLD_SUPERVISOR_CONTROL_RESUME:
                    RS_MODULE_SYNC(_findWorker(worker_id), resume);
                    break;
                case RSE_WORLD_SUPERVISOR_CONTROL_TERMINATE:
                    _endWorker(
                        worker_id, RSE_WORLD_END_TERMINATED, "terminated by user " + user_name
                    );
                    break;
            }
        } catch (const RS_CommunicationException &) {
        }
    }
}

void RS_WorldSupervisor::submitTransaction(
    const std::string &user_name,
    RS_WorldTransaction transaction
) {
    SubmittedTransaction submitted = _prepareTransaction(user_name, std::move(transaction));

    std::vector<SubmittedTransaction> finished;
    {
        std::unique_lock lock(_transaction_mutex);
        _transaction_cv.wait(lock, [this]() { return _is_started || _is_stopped; });
        submitted.id = _next_transaction_id++;
        const RSE_WorldWorkerState state = _getTransactionWorkerState(submitted);
        if (submitted.commands.empty()) {
            finished.push_back(std::move(submitted));
        } else if (_is_stopped || state == RSE_WORLD_WORKER_ENDED) {
            RS_THROW(RS_ClosedException("The world has ended"));
        } else if (state != RSE_WORLD_WORKER_SYNCED) {
            // Held until the worker is synced or resumed, then checked against the world it
            // holds by then.
            _suspended_transactions.push_back(std::move(submitted));
        } else if (_trySubmitTransaction(std::move(submitted), _suspended_transactions, finished)) {
            _retrySuspendedTransactions(finished);
        }
    }
    for (auto &transaction : finished) _deliverTransactionResult(transaction);
}

rsc::RSC_World RS_WorldSupervisor::getWorldRSC(const std::string &user_name) {
    _requireAdministrator(user_name, "read the whole world");
    rsc::RSC_World world;
    world.name = _database->getWorldName();
    world.simulation = _database->getSimulation();
    const RS_WorldCharacterizationNames names = _database->getObjectNames();
    for (const auto &name : names.resources) {
        RS_Any found = _getCharacterization({RSE_WORLD_RSC_RESOURCE, name});
        if (found) world.resources.push_back(found.as<RSC_ResourceVariant>());
    }
    for (const auto &name : names.essences) {
        RS_Any found = _getCharacterization({RSE_WORLD_RSC_ESSENCE, name});
        if (found) world.essences.push_back(found.as<RSC_EssenceVariant>());
    }
    for (const auto &name : names.entities) {
        RS_Any found = _getCharacterization({RSE_WORLD_RSC_ENTITY, name});
        if (found) world.entities.push_back(found.as<RSC_EntityVariant>());
    }
    for (const auto &name : names.records) {
        RS_Any found = _getCharacterization({RSE_WORLD_RSC_RECORD, name});
        if (found) world.records.push_back(found.as<RSC_RecordVariant>());
    }
    for (const auto &name : names.signals) {
        RS_Any found = _getCharacterization({RSE_WORLD_RSC_SIGNAL, name});
        if (found) world.signals.push_back(found.as<RSC_SignalVariant>());
    }
    for (const auto &name : names.recorders) {
        RS_Any found = _getCharacterization({RSE_WORLD_RSC_RECORDER, name});
        if (found) world.recorders.push_back(found.as<RSC_RecorderVariant>());
    }
    for (const auto &name : names.controllers) {
        RS_Any found = _getCharacterization({RSE_WORLD_RSC_CONTROLLER, name});
        if (found) world.controllers.push_back(found.as<RSC_ControllerVariant>());
    }
    return world;
}

RS_WorldCharacterizationNames RS_WorldSupervisor::getWorldCharacterizationNames(
    const std::string &user_name
) {
    return _database->getObjectNames();
}

RS_WorldCharacterizationNames RS_WorldSupervisor::getModifiableCharacterizationNames(
    const std::string &user_name
) {
    if (_database->findUserType(user_name) == RSE_WORLD_USER_TYPE_ADMINISTRATOR) {
        return getWorldCharacterizationNames(user_name);
    }
    return _database->findObjectsOwnedBy(user_name);
}

RS_WorldCharacterizationNames RS_WorldSupervisor::getOwnedCharacterizationNames(
    const std::string &user_name
) {
    return _database->findObjectsOwnedBy(user_name);
}

std::vector<RS_WorldCharacterizationName> RS_WorldSupervisor::findDirectDependencies(
    const std::string &user_name,
    const RS_WorldCharacterizationName &characterization_name
) {
    _checkCharacterizationAccess(user_name, characterization_name);
    return _database->findDependencies(characterization_name);
}

std::vector<RS_WorldCharacterizationName> RS_WorldSupervisor::findDirectDependents(
    const std::string &user_name,
    const RS_WorldCharacterizationName &characterization_name
) {
    _checkCharacterizationAccess(user_name, characterization_name);
    return _database->findDependents(characterization_name);
}

std::vector<RS_WorldCharacterizationName> RS_WorldSupervisor::findRemovalOrder(
    const std::string &user_name,
    const RS_WorldCharacterizationName &characterization_name
) {
    _checkCharacterizationAccess(user_name, characterization_name);
    return _database->findDependentsRecursively({characterization_name});
}

RS_Any RS_WorldSupervisor::findCharacterization(
    const std::string &user_name,
    const RS_WorldCharacterizationName &characterization_name
) {
    RS_Any found = _getCharacterization(characterization_name);
    if (!found) RS_THROW(RS_NotFoundException("Name [{}] not found", characterization_name.name));
    return found;
}

RGid RS_WorldSupervisor::findCharacterizationGID(
    const std::string &user_name,
    const RS_WorldCharacterizationName &characterization_name
) {
    return _database->findObjectGID(characterization_name);
}

std::string RS_WorldSupervisor::findCharacterizationName(
    const std::string &user_name,
    RSE_WorldRSCType rsc_type,
    RGid gid
) {
    return _database->findObjectName(rsc_type, gid);
}

bool RS_WorldSupervisor::isEntityFrozen(const std::string &user_name, const std::string &name) {
    return _database->isObjectFrozen({RSE_WORLD_RSC_ENTITY, name});
}

/*****************************************************************
 * Sentinel actions
 *****************************************************************/
void RS_WorldSupervisor::interruptWorkers(
    const std::vector<RIndex> &worker_ids,
    const std::string &reason
) {
    std::vector<SubmittedTransaction> finished;

    // Every participant that was handed a part, and the ids it has to let go of.
    std::map<std::pair<RIndex, RSE_WorldTransactionParticipantType>, std::vector<RBigIndex>>
        cancels;
    // The state flips before the sweep, so a submit that comes after it is suspended, and one
    // that came before is in flight and swept.
    {
        std::lock_guard lock(_worker_mutex);
        for (RIndex worker_id : worker_ids) {
            auto it = _workers.find(worker_id);
            if (it != _workers.end() && it->second.state == RSE_WORLD_WORKER_SYNCED) {
                it->second.state = RSE_WORLD_WORKER_INTERRUPTED;
            }
        }
    }
    {
        std::lock_guard lock(_transaction_mutex);
        const RS_WorldTaskDataFailed refused{
            RSE_WORLD_TASK_FAIL_ROLLED_BACK, format("interrupted by a world fault: {}", reason)
        };
        for (auto it = _in_flight_transactions.begin(); it != _in_flight_transactions.end();) {
            if (_getTransactionWorkerState(it->second) != RSE_WORLD_WORKER_INTERRUPTED) {
                ++it;
                continue;
            }
            SubmittedTransaction transaction = std::move(it->second);
            it = _in_flight_transactions.erase(it);
            for (const TransactionPart &part : transaction.parts) {
                cancels[{part.worker_id, part.participant_type}].push_back(transaction.id);
            }
            _refuseTransaction(transaction, RS_NULL_INDEX, refused);
            _lock_table.releaseRows(transaction.id);
            finished.push_back(std::move(transaction));
        }
    }

    // A late vote on one of these finds nothing in flight and is dropped, so the order between
    // the refusal above and the cancel here does not matter.
    for (auto &[participant, ids] : cancels) {
        try {
            RS_MODULE_SYNC(
                _findWorker(participant.first), cancelTransactions, participant.second, ids
            );
        } catch (const RS_CommunicationException &) {
        }
    }
    for (auto &transaction : finished) _deliverTransactionResult(transaction);
}

std::vector<RS_WorldCharacterizationName> RS_WorldSupervisor::purge(
    RIndex worker_id,
    const std::vector<RS_WorldCharacterizationName> &names,
    const std::string &reason
) {
    RS_WorldModuleWeakReference<RS_WorldWorker> worker = _findWorker(worker_id);

    // The database knows everything built on the names, dependents first; each participant gets
    // the kinds it holds.
    std::vector<RS_WorldCharacterizationName> kernel_names;
    std::vector<RS_WorldCharacterizationName> io_names;
    {
        std::lock_guard lock(_transaction_mutex);
        for (const auto &name : _database->findDependentsRecursively(names)) {
            if (name.type == RSE_WORLD_RSC_RECORDER || name.type == RSE_WORLD_RSC_CONTROLLER) {
                io_names.push_back(name);
            } else {
                kernel_names.push_back(name);
            }
        }
    }

    std::vector<RS_WorldCharacterizationName> removed;
    try {
        removed = RS_MODULE_SYNC(
            worker, purge, RSE_WORLD_TRANSACTION_PARTICIPANT_KERNEL_MANAGER, kernel_names
        );
    } catch (const RS_CommunicationException &) {
        return removed;
    }
    std::vector<RS_WorldCharacterizationName> io_removed;
    if (!io_names.empty()) {
        try {
            io_removed = RS_MODULE_SYNC(
                worker, purge, RSE_WORLD_TRANSACTION_PARTICIPANT_IO_MANAGER, io_names
            );
        } catch (const RS_CommunicationException &) {
        }
    }

    {
        std::lock_guard lock(_transaction_mutex);
        for (const auto &name : removed) _database->removeObject(name);
        for (const auto &name : io_removed) _database->removeObject(name);
    }
    for (const auto &name : removed) _removeCharacterization(name);
    for (const auto &name : io_removed) _removeCharacterization(name);
    for (const auto &name : names) {
        if (std::find(removed.begin(), removed.end(), name) == removed.end()) continue;
        _postMessage(
            RSE_WORLD_MESSAGE_WARNING, format("structure {} purged: {}", name.name, reason)
        );
    }
    removed.insert(removed.end(), io_removed.begin(), io_removed.end());
    return removed;
}

void RS_WorldSupervisor::terminateWorld(RSE_WorldStatus end_status, const std::string &reason) {
    _postMessage(
        end_status == RSE_WORLD_END_TERMINATED ? RSE_WORLD_MESSAGE_INFO : RSE_WORLD_MESSAGE_ERROR,
        reason
    );
    std::vector<RIndex> worker_ids;
    {
        std::lock_guard lock(_worker_mutex);
        for (auto &[id, entry] : _workers) {
            if (entry.state != RSE_WORLD_WORKER_ENDED) worker_ids.push_back(id);
        }
    }
    for (RIndex worker_id : worker_ids) _endWorker(worker_id, end_status, reason);
}

void RS_WorldSupervisor::resumeWorkers(const std::vector<RIndex> &worker_ids) {
    std::vector<SubmittedTransaction> finished;
    {
        std::lock_guard lock(_worker_mutex);
        for (RIndex worker_id : worker_ids) {
            auto it = _workers.find(worker_id);
            if (it != _workers.end() && it->second.state == RSE_WORLD_WORKER_INTERRUPTED) {
                it->second.state = RSE_WORLD_WORKER_SYNCED;
            }
        }
    }
    {
        std::lock_guard lock(_transaction_mutex);
        _retrySuspendedTransactions(finished);
    }
    for (auto &transaction : finished) _deliverTransactionResult(transaction);
}

/*****************************************************************
 * Worker actions
 *****************************************************************/
void RS_WorldSupervisor::reportTransactionPart(
    RIndex worker_id,
    RSE_WorldTransactionParticipantType participant_type,
    RS_WorldTransactionReport report
) {
    std::vector<SubmittedTransaction> finished;
    {
        std::lock_guard lock(_transaction_mutex);
        auto it = _in_flight_transactions.find(report.id);
        if (it == _in_flight_transactions.end()) return;
        bool is_every_part_reported = true;
        for (auto &part : it->second.parts) {
            if (part.worker_id == worker_id && part.participant_type == participant_type) {
                part.report = std::move(report);
                part.has_reported = true;
            }
            is_every_part_reported = is_every_part_reported && part.has_reported;
        }
        if (!is_every_part_reported) return;

        SubmittedTransaction transaction = std::move(it->second);
        _in_flight_transactions.erase(it);
        _decideTransaction(transaction);
        finished.push_back(std::move(transaction));
        _retrySuspendedTransactions(finished);
    }
    for (auto &transaction : finished) _deliverTransactionResult(transaction);
}

void RS_WorldSupervisor::reportParticipantClosed(
    RIndex worker_id,
    RSE_WorldTransactionParticipantType participant_type
) {
    // Only the kernel manager's closing ends its worker. Nothing waiting on that worker is run
    // after it, and what was in flight is dropped with no result.
    if (participant_type != RSE_WORLD_TRANSACTION_PARTICIPANT_KERNEL_MANAGER) return;
    {
        std::lock_guard lock(_worker_mutex);
        auto it = _workers.find(worker_id);
        if (it != _workers.end()) it->second.state = RSE_WORLD_WORKER_ENDED;
    }

    std::vector<SubmittedTransaction> finished;
    std::vector<std::tuple<RIndex, RSE_WorldTransactionParticipantType, RBigIndex>> rollbacks;
    {
        std::lock_guard lock(_transaction_mutex);
        for (auto it = _in_flight_transactions.begin(); it != _in_flight_transactions.end();) {
            if (_getTransactionWorkerState(it->second) != RSE_WORLD_WORKER_ENDED) {
                ++it;
                continue;
            }
            SubmittedTransaction transaction = std::move(it->second);
            it = _in_flight_transactions.erase(it);
            for (const auto &part : transaction.parts) {
                if (part.has_reported && part.report.is_prepared) {
                    rollbacks.emplace_back(part.worker_id, part.participant_type, transaction.id);
                }
            }
            _lock_table.releaseRows(transaction.id);
        }
        _retrySuspendedTransactions(finished);
    }
    for (const auto &[rollback_worker_id, rollback_participant_type, id] : rollbacks) {
        try {
            RS_MODULE_SYNC(
                _findWorker(rollback_worker_id), rollbackTransaction, rollback_participant_type, id
            );
        } catch (const RS_CommunicationException &) {
        }
    }
    for (auto &transaction : finished) _deliverTransactionResult(transaction);
}

void RS_WorldSupervisor::requestExit(RIndex worker_id) {
    std::vector<RIndex> permitted_ids;
    {
        std::lock_guard lock(_worker_mutex);
        auto it = _workers.find(worker_id);
        if (it == _workers.end()) return;
        it->second.has_requested_exit = true;
        for (auto &[id, entry] : _workers) {
            if (entry.state != RSE_WORLD_WORKER_ENDED && !entry.has_requested_exit) return;
        }
        for (auto &[id, entry] : _workers) {
            if (entry.state != RSE_WORLD_WORKER_ENDED) permitted_ids.push_back(id);
        }
    }
    for (RIndex permitted_id : permitted_ids) {
        try {
            RS_MODULE_SYNC(_findWorker(permitted_id), permitExit);
        } catch (const RS_CommunicationException &) {
        }
    }
}

void RS_WorldSupervisor::reportMessages(
    RIndex worker_id,
    const std::vector<RS_WorldMessage> &messages
) {
    if (_message_log) {
        for (const RS_WorldMessage &message : messages) _message_log->postMessage(message);
    }
    _deliverMessages(messages);
}

void RS_WorldSupervisor::reportWorldStatus(
    RIndex worker_id,
    RSE_WorldStatus status,
    const std::string &status_info
) {
    {
        std::lock_guard lock(_worker_mutex);
        auto it = _workers.find(worker_id);
        if (it == _workers.end()) return;
        it->second.status = status;
        it->second.status_info = status_info;
        if (isWorldEnd(status)) it->second.state = RSE_WORLD_WORKER_ENDED;
    }
    Servers servers = _getServers();
    try {
        RS_MODULE_POST(servers.local, deliverWorldStatus, status, status_info);
    } catch (const RS_CommunicationException &) {
    }
    for (auto &server : servers.remotes) {
        try {
            RS_MODULE_POST(server, deliverWorldStatus, status, status_info);
        } catch (const RS_CommunicationException &) {
        }
    }

    // An ended world logs nothing further, so every waiter on the message log is let go.
    if (isWorldEnd(status) && _message_log) _message_log->close();
}

void RS_WorldSupervisor::reportWorldInfo(
    RIndex worker_id,
    const std::unordered_map<std::string, std::string> &info
) {
    {
        std::lock_guard lock(_worker_mutex);
        auto it = _workers.find(worker_id);
        if (it != _workers.end()) it->second.info = info;
    }
    Servers servers = _getServers();
    try {
        RS_MODULE_POST(servers.local, deliverWorldInfo, info);
    } catch (const RS_CommunicationException &) {
    }
    for (auto &server : servers.remotes) {
        try {
            RS_MODULE_POST(server, deliverWorldInfo, info);
        } catch (const RS_CommunicationException &) {
        }
    }
}

void RS_WorldSupervisor::_requireAdministrator(
    const std::string &user_name,
    const char *what
) const {
    if (_database->findUserType(user_name) == RSE_WORLD_USER_TYPE_ADMINISTRATOR) return;
    RS_THROW(RS_InvalidAccessException("User '{}' may not {}", user_name, what));
}

void RS_WorldSupervisor::_checkCharacterizationAccess(
    const std::string &user_name,
    const RS_WorldCharacterizationName &characterization_name
) const {
    const std::string owner = _database->findObjectOwner(characterization_name);
    if (owner.empty()) {
        RS_THROW(RS_NotFoundException("Name [{}] not found", characterization_name.name));
    }
    if (owner == user_name) return;
    if (_database->findUserType(user_name) == RSE_WORLD_USER_TYPE_ADMINISTRATOR) return;
    RS_THROW(RS_InvalidAccessException(
        "Name [{}] is held by user '{}'", characterization_name.name, owner
    ));
}

RS_WorldModuleWeakReference<RS_WorldWorker> RS_WorldSupervisor::_findWorker(RIndex worker_id) {
    std::lock_guard lock(_worker_mutex);
    auto it = _workers.find(worker_id);
    if (it == _workers.end()) return {};
    return it->second.worker;
}

bool RS_WorldSupervisor::_isWorldLive() {
    std::lock_guard lock(_worker_mutex);
    auto it = _workers.find(RS_WORLD_LOCAL_WORKER);
    if (it == _workers.end()) return false;
    return it->second.status == RSE_WORLD_RUNNING || it->second.status == RSE_WORLD_PAUSED;
}

void RS_WorldSupervisor::_endWorker(
    RIndex worker_id,
    RSE_WorldStatus end_status,
    const std::string &reason
) {
    {
        std::lock_guard lock(_worker_mutex);
        auto it = _workers.find(worker_id);
        if (it == _workers.end()) return;
        it->second.state = RSE_WORLD_WORKER_ENDED;
    }
    try {
        RS_MODULE_SYNC(_findWorker(worker_id), terminate, end_status, reason);
    } catch (const RS_CommunicationException &) {
    }
    std::vector<SubmittedTransaction> finished;
    {
        std::lock_guard lock(_transaction_mutex);
        _retrySuspendedTransactions(finished);
    }
    for (auto &transaction : finished) _deliverTransactionResult(transaction);
}

RS_WorldSupervisor::Servers RS_WorldSupervisor::_getServers() {
    std::lock_guard lock(_server_mutex);
    return Servers{_local_server, _remote_servers};
}

void RS_WorldSupervisor::_pushRouteOfController() {
    std::unordered_map<std::string, AdmittedUser> admitted_users;
    {
        std::lock_guard lock(_admitted_user_mutex);
        admitted_users = _admitted_users;
    }
    Servers servers = _getServers();

    RS_WorldRouteOfController route;
    route.local_server = servers.local;
    route.remote_servers = servers.remotes;
    for (const auto &[user_name, user] : admitted_users) {
        RS_WorldCharacterizationNames owned = _database->findObjectsOwnedBy(user_name);
        for (const std::string &name : owned.controllers) {
            if (user.server_type == RSE_WORLD_SERVER_LOCAL) {
                route.local_controller_names.insert(name);
            } else if (user.server_id < RIndex(route.remote_servers.size())) {
                route.remote_server_of_controller[name] = user.server_id;
            }
        }
    }

    std::vector<RS_WorldModuleWeakReference<RS_WorldWorker>> workers;
    {
        std::lock_guard lock(_worker_mutex);
        for (auto &[id, entry] : _workers) {
            if (entry.state != RSE_WORLD_WORKER_ENDED) workers.push_back(entry.worker);
        }
    }
    for (auto &worker : workers) {
        try {
            RS_MODULE_SYNC(worker, deliverRouteOfController, route);
        } catch (const RS_CommunicationException &) {
        }
    }
}

RS_WorldSupervisor::SubmittedTransaction RS_WorldSupervisor::_prepareTransaction(
    const std::string &user_name,
    RS_WorldTransaction &&transaction
) {
    SubmittedTransaction submitted;
    submitted.user_transaction_id = transaction.id;
    submitted.user_name = user_name;
    submitted.commands.reserve(transaction.commands.size());
    std::set<RS_WorldCharacterizationName> rows;
    for (RIndex i = 0; i < transaction.commands.size(); ++i) {
        SubmittedCommand command;
        command.command = std::move(transaction.commands[i]);
        command.name = _getCommandName(command.command);
        command.dependencies = _getCommandDependencies(command.command);
        if (!command.name.name.empty()) rows.insert(command.name);
        for (const auto &dependency : command.dependencies) rows.insert(dependency);
        submitted.commands.push_back(std::move(command));
    }
    submitted.rows.assign(rows.begin(), rows.end());

    // One part per participant that runs any of the commands, the kernel manager's first.
    for (RSE_WorldTransactionParticipantType participant_type :
         {RSE_WORLD_TRANSACTION_PARTICIPANT_KERNEL_MANAGER,
          RSE_WORLD_TRANSACTION_PARTICIPANT_IO_MANAGER}) {
        TransactionPart part;
        part.worker_id = RS_WORLD_LOCAL_WORKER;
        part.participant_type = participant_type;
        for (RIndex i = 0; i < submitted.commands.size(); ++i) {
            if (_getCommandParticipantType(submitted.commands[i].command.type) ==
                participant_type) {
                part.command_indices.push_back(i);
            }
        }
        if (!part.command_indices.empty()) submitted.parts.push_back(std::move(part));
    }
    return submitted;
}

void RS_WorldSupervisor::_assignTransactionCommandGids(SubmittedTransaction &transaction) {
    // Gid of every name an earlier command of this transaction adds. The database lists such a
    // name only once the transaction is decided.
    std::map<RS_WorldCharacterizationName, RGid> added_gids;
    for (SubmittedCommand &command : transaction.commands) {
        const RSE_WorldCommandType type = command.command.type;
        if (type == RSE_WORLD_COMMAND_UPDATE_RESOURCE || type == RSE_WORLD_COMMAND_UPDATE_ESSENCE) {
            auto added = added_gids.find(command.name);
            command.command.gid =
                added != added_gids.end() ? added->second : _database->findObjectGID(command.name);
        } else if (_isAddCommand(type)) {
            command.command.gid = RS_MODULE_SYNC(_id_generator, getNext);
            added_gids[command.name] = command.command.gid;
        }
    }
}

RSE_WorldWorkerState RS_WorldSupervisor::_getTransactionWorkerState(
    const SubmittedTransaction &transaction
) {
    RSE_WorldWorkerState state = RSE_WORLD_WORKER_SYNCED;
    std::lock_guard lock(_worker_mutex);
    for (const TransactionPart &part : transaction.parts) {
        auto it = _workers.find(part.worker_id);
        const RSE_WorldWorkerState part_state = it == _workers.end() ? RSE_WORLD_WORKER_ENDED
                                                                     : it->second.state;
        if (part_state == RSE_WORLD_WORKER_ENDED) return RSE_WORLD_WORKER_ENDED;
        if (part_state != RSE_WORLD_WORKER_SYNCED) state = part_state;
    }
    return state;
}

bool RS_WorldSupervisor::_trySubmitTransaction(
    SubmittedTransaction &&transaction,
    std::deque<SubmittedTransaction> &suspended,
    std::vector<SubmittedTransaction> &finished
) {
    if (!_lock_table.tryAcquireRows(transaction.id, transaction.rows)) {
        suspended.push_back(std::move(transaction));
        return false;
    }

    RIndex failed_index = RS_NULL_INDEX;
    const RS_WorldTaskDataFailed refusal = _checkTransactionUnderLocks(transaction, failed_index);
    if (!refusal.error.empty()) {
        _lock_table.releaseRows(transaction.id);
        _refuseTransaction(transaction, failed_index, refusal);
        finished.push_back(std::move(transaction));
        return true;
    }

    _assignTransactionCommandGids(transaction);

    // Every part is handed down before any vote is read, so the transaction is in flight first.
    const RBigIndex id = transaction.id;
    std::vector<RS_WorldTransaction> part_transactions;
    std::vector<TransactionPart> parts = transaction.parts;
    for (const TransactionPart &part : parts) {
        RS_WorldTransaction part_transaction;
        part_transaction.id = id;
        for (RIndex index : part.command_indices) {
            part_transaction.commands.push_back(transaction.commands[index].command);
        }
        part_transactions.push_back(std::move(part_transaction));
    }
    _in_flight_transactions.emplace(id, std::move(transaction));
    for (RIndex i = 0; i < parts.size(); ++i) {
        try {
            RS_MODULE_SYNC(
                _findWorker(parts[i].worker_id),
                submitTransaction,
                parts[i].participant_type,
                std::move(part_transactions[i])
            );
        } catch (const RS_CommunicationException &) {
            // The worker is gone, so the parts already handed down are taken back and the
            // transaction is dropped with no result.
            for (RIndex j = 0; j < i; ++j) {
                try {
                    RS_MODULE_SYNC(
                        _findWorker(parts[j].worker_id),
                        cancelTransactions,
                        parts[j].participant_type,
                        std::vector<RBigIndex>{id}
                    );
                } catch (const RS_CommunicationException &) {
                }
            }
            _in_flight_transactions.erase(id);
            _lock_table.releaseRows(id);
            return true;
        }
    }
    return false;
}

RS_WorldTaskDataFailed RS_WorldSupervisor::_checkTransactionUnderLocks(
    const SubmittedTransaction &transaction,
    RIndex &failed_index
) {
    const bool is_administrator =
        _database->findUserType(transaction.user_name) == RSE_WORLD_USER_TYPE_ADMINISTRATOR;

    // Names this transaction has added or removed so far, so a later command sees an earlier one.
    std::set<RS_WorldCharacterizationName> added_names;
    std::set<RS_WorldCharacterizationName> removed_names;

    for (RIndex i = 0; i < transaction.commands.size(); ++i) {
        failed_index = i;
        const SubmittedCommand &command = transaction.commands[i];
        const RSE_WorldCommandType type = command.command.type;
        const RS_WorldCharacterizationName &name = command.name;

        if (type == RSE_WORLD_COMMAND_SET_SIMULATION) {
            if (!is_administrator) {
                return {
                    RSE_WORLD_TASK_FAIL_NOT_PERMITTED,
                    "only an administrator may set the simulation"
                };
            }
            continue;
        }

        const bool is_in_database = _database->hasObject(name) && removed_names.count(name) == 0;
        const bool is_held_by_user =
            (is_in_database && _database->findObjectOwner(name) == transaction.user_name) ||
            added_names.count(name) > 0;

        if (_isAddCommand(type)) {
            try {
                _validateCommandRSC(*_validator, command.command);
            } catch (const std::exception &failure) {
                return {RSE_WORLD_TASK_FAIL_INVALID_CHARACTERIZATION, failure.what()};
            }
            const bool is_update = type == RSE_WORLD_COMMAND_UPDATE_RESOURCE ||
                                   type == RSE_WORLD_COMMAND_UPDATE_ESSENCE;
            if (is_update) {
                if (is_in_database && !is_held_by_user && !is_administrator) {
                    return {
                        RSE_WORLD_TASK_FAIL_NOT_HELD,
                        format(
                            "Name [{}] is held by user '{}'",
                            name.name,
                            _database->findObjectOwner(name)
                        )
                    };
                }
            } else if (is_in_database || added_names.count(name) > 0) {
                return {
                    RSE_WORLD_TASK_FAIL_NAME_TAKEN, format("Name [{}] is already in use", name.name)
                };
            }
            for (const auto &dependency : command.dependencies) {
                if (added_names.count(dependency) > 0) continue;
                if (!_database->hasObject(dependency) || removed_names.count(dependency) > 0) {
                    continue;
                }
                const std::string dependency_owner = _database->findObjectOwner(dependency);
                if (dependency_owner == transaction.user_name ||
                    dependency_owner == RS_WORLD_ROOT_USER) {
                    continue;
                }
                return {
                    RSE_WORLD_TASK_FAIL_NOT_HELD,
                    format(
                        "Name [{}] is built on [{}], held by user '{}'",
                        name.name,
                        dependency.name,
                        dependency_owner
                    )
                };
            }
            added_names.insert(name);
            removed_names.erase(name);
            continue;
        }

        // Remove, freeze and unfreeze: the name must exist, it must be the user's, and a removal
        // must leave nothing built on it.
        if (!is_in_database && added_names.count(name) == 0) {
            return {RSE_WORLD_TASK_FAIL_NOT_FOUND, format("Name [{}] not found", name.name)};
        }
        if (!is_held_by_user && !is_administrator) {
            return {
                RSE_WORLD_TASK_FAIL_NOT_HELD,
                format(
                    "Name [{}] is held by user '{}'", name.name, _database->findObjectOwner(name)
                )
            };
        }
        const bool is_remove =
            type == RSE_WORLD_COMMAND_REMOVE_RESOURCE || type == RSE_WORLD_COMMAND_REMOVE_ESSENCE ||
            type == RSE_WORLD_COMMAND_REMOVE_ENTITY || type == RSE_WORLD_COMMAND_REMOVE_RECORD ||
            type == RSE_WORLD_COMMAND_REMOVE_SIGNAL || type == RSE_WORLD_COMMAND_REMOVE_RECORDER ||
            type == RSE_WORLD_COMMAND_REMOVE_CONTROLLER;
        if (!is_remove) continue;
        std::vector<std::string> dependent_names;
        for (const auto &dependent : _database->findDependents(name)) {
            if (removed_names.count(dependent) > 0) continue;
            dependent_names.push_back(dependent.name);
        }
        if (!dependent_names.empty()) {
            std::string joined;
            for (const auto &dependent_name : dependent_names) {
                joined += (joined.empty() ? "" : ", ") + dependent_name;
            }
            return {
                RSE_WORLD_TASK_FAIL_HAS_DEPENDENTS,
                format("Name [{}] cannot be removed, it is built on by: {}", name.name, joined)
            };
        }
        removed_names.insert(name);
        added_names.erase(name);
    }
    failed_index = RS_NULL_INDEX;
    return {};
}

void RS_WorldSupervisor::_retrySuspendedTransactions(std::vector<SubmittedTransaction> &finished) {
    bool is_any_released = true;
    while (is_any_released && !_suspended_transactions.empty()) {
        is_any_released = false;
        std::deque<SubmittedTransaction> still_suspended;
        while (!_suspended_transactions.empty()) {
            SubmittedTransaction transaction = std::move(_suspended_transactions.front());
            _suspended_transactions.pop_front();
            const RSE_WorldWorkerState state = _getTransactionWorkerState(transaction);
            // One touching an ended worker is dropped with no result.
            if (state == RSE_WORLD_WORKER_ENDED) {
                _lock_table.cancelWaitingRows(transaction.id);
                continue;
            }
            // One touching a worker that is not synced waits for the sync or the resume.
            if (state != RSE_WORLD_WORKER_SYNCED) {
                still_suspended.push_back(std::move(transaction));
                continue;
            }
            if (_trySubmitTransaction(std::move(transaction), still_suspended, finished)) {
                is_any_released = true;
            }
        }
        _suspended_transactions = std::move(still_suspended);
    }
}

void RS_WorldSupervisor::_decideTransaction(SubmittedTransaction &transaction) {
    transaction.is_committed = true;
    for (const TransactionPart &part : transaction.parts) {
        transaction.is_committed = transaction.is_committed && part.report.is_prepared;
    }

    // A participant that voted no has already rolled back and waits for nothing. A participant
    // whose worker is gone waits for nothing either.
    for (const TransactionPart &part : transaction.parts) {
        if (!part.report.is_prepared) continue;
        try {
            if (transaction.is_committed) {
                RS_MODULE_SYNC(
                    _findWorker(part.worker_id),
                    commitTransaction,
                    part.participant_type,
                    transaction.id
                );
            } else {
                RS_MODULE_SYNC(
                    _findWorker(part.worker_id),
                    rollbackTransaction,
                    part.participant_type,
                    transaction.id
                );
            }
        } catch (const RS_CommunicationException &) {
        }
    }
    // The database is written before the rows are released, so whoever takes them next reads the
    // world with this transaction in it. The results carry the gids the participants reported.
    _fillTransactionResults(transaction);
    if (transaction.is_committed) _writeTransactionToDatabase(transaction);
    _lock_table.releaseRows(transaction.id);
}

void RS_WorldSupervisor::_fillTransactionResults(SubmittedTransaction &transaction) {
    for (auto &command : transaction.commands) {
        command.result =
            transaction.is_committed
                ? RS_WorldTaskData(RS_WorldTaskDataSuccess{})
                : RS_WorldTaskData(
                      RS_WorldTaskDataFailed{
                          RSE_WORLD_TASK_FAIL_ROLLED_BACK, "rolled back with the transaction"
                      }
                  );
    }
    for (const TransactionPart &part : transaction.parts) {
        for (RIndex i = 0; i < part.command_indices.size() && i < part.report.reports.size(); ++i) {
            SubmittedCommand &command = transaction.commands[part.command_indices[i]];
            const RS_WorldCommandReport &command_report = part.report.reports[i];
            if (!command_report.is_success) {
                command.result =
                    RS_WorldTaskDataFailed{RSE_WORLD_TASK_FAIL_EXECUTION, command_report.reason};
            } else if (transaction.is_committed && command.command.gid != RS_NULL_GID) {
                command.result = RS_WorldTaskDataSuccess{RS_Any(command.command.gid)};
            }
        }
    }
}

void RS_WorldSupervisor::_refuseTransaction(
    SubmittedTransaction &transaction,
    RIndex failed_index,
    const RS_WorldTaskDataFailed &refusal
) {
    const RS_WorldTaskDataFailed aborted{
        RSE_WORLD_TASK_FAIL_ROLLED_BACK,
        format("aborted because of a refused command: {}", refusal.error)
    };
    for (RIndex i = 0; i < transaction.commands.size(); ++i) {
        const bool is_refused = failed_index == RS_NULL_INDEX || i == failed_index;
        transaction.commands[i].result = is_refused ? refusal : aborted;
    }
}

void RS_WorldSupervisor::_writeTransactionToDatabase(const SubmittedTransaction &transaction) {
    for (const SubmittedCommand &command : transaction.commands) {
        const RSE_WorldCommandType type = command.command.type;
        const RS_WorldCharacterizationName &name = command.name;
        const RS_Any &argument = command.command.argument;
        RGid gid = RS_NULL_GID;
        if (command.result.is<RS_WorldTaskDataSuccess>()) {
            const RS_Any &value = command.result.as<RS_WorldTaskDataSuccess>().value;
            if (value.is<RGid>()) gid = value.as<RGid>();
        }
        switch (type) {
            case RSE_WORLD_COMMAND_UPDATE_RESOURCE:
            case RSE_WORLD_COMMAND_UPDATE_ESSENCE: {
                // The owner, the gid and what is built on the name stay; what it is built on is
                // re-read.
                RS_Any characterization =
                    type == RSE_WORLD_COMMAND_UPDATE_RESOURCE
                        ? RS_Any(argument.as<std::pair<std::string, RSC_ResourceVariant>>().second)
                        : RS_Any(argument.as<std::pair<std::string, RSC_EssenceVariant>>().second);
                for (const auto &old : _database->findDependencies(name)) {
                    _database->removeDependency(name, old);
                }
                if (!_database->hasObject(name)) {
                    _database->addObject(name, transaction.user_name, gid);
                }
                for (const auto &dependency : command.dependencies) {
                    _database->addDependency(name, dependency);
                }
                _putCharacterization(name, std::move(characterization));
                break;
            }
            case RSE_WORLD_COMMAND_ADD_RESOURCE:
            case RSE_WORLD_COMMAND_ADD_ESSENCE:
            case RSE_WORLD_COMMAND_ADD_ENTITY:
            case RSE_WORLD_COMMAND_ADD_RECORD:
            case RSE_WORLD_COMMAND_ADD_SIGNAL:
            case RSE_WORLD_COMMAND_ADD_RECORDER:
            case RSE_WORLD_COMMAND_ADD_CONTROLLER:
                _database->addObject(name, transaction.user_name, gid);
                for (const auto &dependency : command.dependencies) {
                    _database->addDependency(name, dependency);
                }
                _putCharacterization(name, argument);
                break;
            case RSE_WORLD_COMMAND_FREEZE_ENTITY:
                _database->setObjectFrozen(name, true);
                break;
            case RSE_WORLD_COMMAND_UNFREEZE_ENTITY:
                _database->setObjectFrozen(name, false);
                break;
            case RSE_WORLD_COMMAND_SET_SIMULATION:
                _database->setSimulation(argument.as<RSC_Simulation>());
                break;
            case RSE_WORLD_COMMAND_REMOVE_RESOURCE:
            case RSE_WORLD_COMMAND_REMOVE_ESSENCE:
            case RSE_WORLD_COMMAND_REMOVE_ENTITY:
            case RSE_WORLD_COMMAND_REMOVE_RECORD:
            case RSE_WORLD_COMMAND_REMOVE_SIGNAL:
            case RSE_WORLD_COMMAND_REMOVE_RECORDER:
            case RSE_WORLD_COMMAND_REMOVE_CONTROLLER:
                _database->removeObject(name);
                _removeCharacterization(name);
                break;
            default:
                break;
        }
    }
    for (const SubmittedCommand &command : transaction.commands) {
        const RSE_WorldCommandType type = command.command.type;
        if (type == RSE_WORLD_COMMAND_ADD_CONTROLLER ||
            type == RSE_WORLD_COMMAND_REMOVE_CONTROLLER) {
            _pushRouteOfController();
            break;
        }
    }
}

void RS_WorldSupervisor::_deliverTransactionResult(const SubmittedTransaction &transaction) {
    RS_WorldTransactionResult result;
    result.id = transaction.user_transaction_id;
    result.results.reserve(transaction.commands.size());
    for (const SubmittedCommand &command : transaction.commands) {
        result.results.push_back(command.result);
    }

    AdmittedUser user;
    {
        std::lock_guard lock(_admitted_user_mutex);
        auto it = _admitted_users.find(transaction.user_name);
        if (it == _admitted_users.end()) return;
        user = it->second;
    }
    Servers servers = _getServers();
    try {
        if (user.server_type == RSE_WORLD_SERVER_LOCAL) {
            RS_MODULE_POST(servers.local, deliverTransactionResult, transaction.user_name, result);
        } else if (user.server_id < RIndex(servers.remotes.size())) {
            RS_MODULE_POST(
                servers.remotes[user.server_id],
                deliverTransactionResult,
                transaction.user_name,
                result
            );
        }
    } catch (const RS_CommunicationException &) {
    }
}

RS_Any RS_WorldSupervisor::_getCharacterization(const RS_WorldCharacterizationName &name) {
    return RS_MODULE_SYNC(_characterization_store, get, name);
}

void RS_WorldSupervisor::_putCharacterization(
    const RS_WorldCharacterizationName &name,
    RS_Any characterization
) {
    try {
        RS_MODULE_SYNC(_characterization_store, put, name, std::move(characterization));
    } catch (const RS_CommunicationException &) {
    }
}

void RS_WorldSupervisor::_removeCharacterization(const RS_WorldCharacterizationName &name) {
    try {
        RS_MODULE_SYNC(_characterization_store, remove, name);
    } catch (const RS_CommunicationException &) {
    }
}

void RS_WorldSupervisor::_deliverMessages(const std::vector<RS_WorldMessage> &messages) {
    Servers servers = _getServers();
    try {
        RS_MODULE_POST(servers.local, deliverMessages, messages);
    } catch (const RS_CommunicationException &) {
    }
    for (auto &server : servers.remotes) {
        try {
            RS_MODULE_POST(server, deliverMessages, messages);
        } catch (const RS_CommunicationException &) {
        }
    }
}

void RS_WorldSupervisor::_postMessage(RSE_WorldMessageLevel level, const std::string &text) {
    if (_message_log) _message_log->postMessage(level, text);
    RS_WorldMessage message;
    message.time = std::chrono::system_clock::now();
    message.level = level;
    message.text = text;
    _deliverMessages({message});
}

RSE_WorldTransactionParticipantType RS_WorldSupervisor::_getCommandParticipantType(
    RSE_WorldCommandType type
) {
    return getWorldCommandParticipantType(type);
}

bool RS_WorldSupervisor::_isAddCommand(RSE_WorldCommandType type) {
    switch (type) {
        case RSE_WORLD_COMMAND_ADD_RESOURCE:
        case RSE_WORLD_COMMAND_UPDATE_RESOURCE:
        case RSE_WORLD_COMMAND_ADD_ESSENCE:
        case RSE_WORLD_COMMAND_UPDATE_ESSENCE:
        case RSE_WORLD_COMMAND_ADD_ENTITY:
        case RSE_WORLD_COMMAND_ADD_RECORD:
        case RSE_WORLD_COMMAND_ADD_SIGNAL:
        case RSE_WORLD_COMMAND_ADD_RECORDER:
        case RSE_WORLD_COMMAND_ADD_CONTROLLER:
            return true;
        default:
            return false;
    }
}

RS_WorldCharacterizationName RS_WorldSupervisor::_getCommandName(const RS_WorldCommand &command) {
    auto name_of = [](const auto &variant) -> std::string {
        return variant.visit([](const auto &characterization) -> std::string {
            return characterization.name;
        });
    };
    const RS_Any &argument = command.argument;
    switch (command.type) {
        case RSE_WORLD_COMMAND_ADD_RESOURCE:
            return {RSE_WORLD_RSC_RESOURCE, name_of(argument.as<RSC_ResourceVariant>())};
        case RSE_WORLD_COMMAND_UPDATE_RESOURCE:
            return {
                RSE_WORLD_RSC_RESOURCE,
                argument.as<std::pair<std::string, RSC_ResourceVariant>>().first
            };
        case RSE_WORLD_COMMAND_REMOVE_RESOURCE:
            return {RSE_WORLD_RSC_RESOURCE, argument.as<std::string>()};
        case RSE_WORLD_COMMAND_ADD_ESSENCE:
            return {RSE_WORLD_RSC_ESSENCE, name_of(argument.as<RSC_EssenceVariant>())};
        case RSE_WORLD_COMMAND_UPDATE_ESSENCE:
            return {
                RSE_WORLD_RSC_ESSENCE,
                argument.as<std::pair<std::string, RSC_EssenceVariant>>().first
            };
        case RSE_WORLD_COMMAND_REMOVE_ESSENCE:
            return {RSE_WORLD_RSC_ESSENCE, argument.as<std::string>()};
        case RSE_WORLD_COMMAND_ADD_ENTITY:
            return {RSE_WORLD_RSC_ENTITY, name_of(argument.as<RSC_EntityVariant>())};
        case RSE_WORLD_COMMAND_REMOVE_ENTITY:
        case RSE_WORLD_COMMAND_FREEZE_ENTITY:
        case RSE_WORLD_COMMAND_UNFREEZE_ENTITY:
            return {RSE_WORLD_RSC_ENTITY, argument.as<std::string>()};
        case RSE_WORLD_COMMAND_ADD_RECORD:
            return {RSE_WORLD_RSC_RECORD, name_of(argument.as<RSC_RecordVariant>())};
        case RSE_WORLD_COMMAND_REMOVE_RECORD:
            return {RSE_WORLD_RSC_RECORD, argument.as<std::string>()};
        case RSE_WORLD_COMMAND_ADD_SIGNAL:
            return {RSE_WORLD_RSC_SIGNAL, name_of(argument.as<RSC_SignalVariant>())};
        case RSE_WORLD_COMMAND_REMOVE_SIGNAL:
            return {RSE_WORLD_RSC_SIGNAL, argument.as<std::string>()};
        case RSE_WORLD_COMMAND_ADD_RECORDER:
            return {RSE_WORLD_RSC_RECORDER, name_of(argument.as<RSC_RecorderVariant>())};
        case RSE_WORLD_COMMAND_REMOVE_RECORDER:
            return {RSE_WORLD_RSC_RECORDER, argument.as<std::string>()};
        case RSE_WORLD_COMMAND_ADD_CONTROLLER:
            return {RSE_WORLD_RSC_CONTROLLER, name_of(argument.as<RSC_ControllerVariant>())};
        case RSE_WORLD_COMMAND_REMOVE_CONTROLLER:
            return {RSE_WORLD_RSC_CONTROLLER, argument.as<std::string>()};
        case RSE_WORLD_COMMAND_SET_SIMULATION:
            return {};
    }
    return {};
}

std::vector<RS_WorldCharacterizationName> RS_WorldSupervisor::_getCommandDependencies(
    const RS_WorldCommand &command
) {
    std::vector<RS_WorldCharacterizationName> dependencies;
    auto add = [&](RSE_WorldRSCType type, const std::string &name) {
        if (name.empty()) return;
        RS_WorldCharacterizationName dependency{type, name};
        if (std::find(dependencies.begin(), dependencies.end(), dependency) == dependencies.end()) {
            dependencies.push_back(std::move(dependency));
        }
    };
    auto read_essence = [&](const RSC_EssenceVariant &essence_variant) {
        essence_variant.visit([&](const auto &essence) {
            using Essence = std::decay_t<decltype(essence)>;
            if constexpr (std::is_base_of_v<RSC_MaterialUnaryProperty, Essence>) {
                add(RSE_WORLD_RSC_ESSENCE, essence.material_reference);
            }
            if constexpr (std::is_same_v<Essence, RSC_MaterialOpticalPropertySimpleMicrofacet>) {
                add(RSE_WORLD_RSC_RESOURCE, essence.albedo_texture_reference);
                add(RSE_WORLD_RSC_RESOURCE, essence.roughness_metalness_texture_reference);
                add(RSE_WORLD_RSC_RESOURCE, essence.emission_texture_reference);
            }
            if constexpr (std::is_base_of_v<RSC_MaterialPairPropertyBase, Essence>) {
                add(RSE_WORLD_RSC_ESSENCE, essence.first_material_reference);
                add(RSE_WORLD_RSC_ESSENCE, essence.second_material_reference);
            }
        });
    };

    const RS_Any &argument = command.argument;
    switch (command.type) {
        case RSE_WORLD_COMMAND_ADD_ESSENCE:
            read_essence(argument.as<RSC_EssenceVariant>());
            break;
        case RSE_WORLD_COMMAND_UPDATE_ESSENCE:
            read_essence(argument.as<std::pair<std::string, RSC_EssenceVariant>>().second);
            break;
        case RSE_WORLD_COMMAND_ADD_ENTITY:
            argument.as<RSC_EntityVariant>().visit([&](const auto &entity) {
                using Entity = std::decay_t<decltype(entity)>;
                if constexpr (std::is_same_v<Entity, RSC_CosmicBackgroundUniform>) {
                    add(RSE_WORLD_RSC_RESOURCE, entity.texture_reference);
                }
                if constexpr (std::is_base_of_v<RSC_FloorBase, Entity>) {
                    add(RSE_WORLD_RSC_ESSENCE, entity.material_reference);
                }
                if constexpr (std::is_base_of_v<RSC_StructureBase, Entity>) {
                    for (const auto &material : entity.material_references) {
                        add(RSE_WORLD_RSC_ESSENCE, material);
                    }
                }
                if constexpr (std::is_same_v<Entity, RSC_CameraPerspectiveRigidBodyLinked> ||
                              std::is_same_v<Entity, RSC_CameraStereoRigidBodyLinked> ||
                              std::is_same_v<Entity, RSC_RaySensorRigidBodyLinked>) {
                    add(RSE_WORLD_RSC_ENTITY, entity.structure_name);
                }
                // A structure, a camera and a ray sensor carry their own record and signal, which
                // name the controller and the recorder they are sent to and read from.
                if constexpr (!std::is_base_of_v<RSC_CosmicBackgroundBase, Entity> &&
                              !std::is_base_of_v<RSC_FloorBase, Entity>) {
                    add(RSE_WORLD_RSC_CONTROLLER, entity.record->target_controller_reference);
                    add(RSE_WORLD_RSC_RECORDER, entity.record->target_recorder_reference);
                    add(RSE_WORLD_RSC_CONTROLLER, entity.signal->source_controller_reference);
                }
            });
            break;
        case RSE_WORLD_COMMAND_ADD_RECORD:
            argument.as<RSC_RecordVariant>().visit([&](const auto &record) {
                using Record = std::decay_t<decltype(record)>;
                add(RSE_WORLD_RSC_CONTROLLER, record.target_controller_reference);
                add(RSE_WORLD_RSC_RECORDER, record.target_recorder_reference);
                if constexpr (std::is_same_v<Record, RSC_IntersectRegionCuboidRigidBodyLinked> ||
                              std::is_same_v<Record, RSC_IntersectRegionSphereRigidBodyLinked>) {
                    add(RSE_WORLD_RSC_ENTITY, record.structure_name);
                }
            });
            break;
        case RSE_WORLD_COMMAND_ADD_SIGNAL:
            argument.as<RSC_SignalVariant>().visit([&](const auto &signal) {
                add(RSE_WORLD_RSC_CONTROLLER, signal.source_controller_reference);
                add(RSE_WORLD_RSC_ENTITY, signal.structure_name);
            });
            break;
        default:
            break;
    }
    return dependencies;
}

void RS_WorldSupervisor::_validateCommandRSC(
    RS_RSCValidator &validator,
    const RS_WorldCommand &command
) {
    auto validate = [&](const auto &variant) {
        variant.visit([&](const auto &characterization) { validator.validate(characterization); });
    };
    const RS_Any &argument = command.argument;
    switch (command.type) {
        case RSE_WORLD_COMMAND_ADD_RESOURCE:
            validate(argument.as<RSC_ResourceVariant>());
            break;
        case RSE_WORLD_COMMAND_UPDATE_RESOURCE:
            validate(argument.as<std::pair<std::string, RSC_ResourceVariant>>().second);
            break;
        case RSE_WORLD_COMMAND_ADD_ESSENCE:
            validate(argument.as<RSC_EssenceVariant>());
            break;
        case RSE_WORLD_COMMAND_UPDATE_ESSENCE:
            validate(argument.as<std::pair<std::string, RSC_EssenceVariant>>().second);
            break;
        case RSE_WORLD_COMMAND_ADD_ENTITY:
            validate(argument.as<RSC_EntityVariant>());
            break;
        case RSE_WORLD_COMMAND_ADD_RECORD:
            validate(argument.as<RSC_RecordVariant>());
            break;
        case RSE_WORLD_COMMAND_ADD_SIGNAL:
            validate(argument.as<RSC_SignalVariant>());
            break;
        case RSE_WORLD_COMMAND_ADD_RECORDER:
            validate(argument.as<RSC_RecorderVariant>());
            break;
        case RSE_WORLD_COMMAND_ADD_CONTROLLER:
            validate(argument.as<RSC_ControllerVariant>());
            break;
        default:
            break;
    }
}

}  // namespace rise
