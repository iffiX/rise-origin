// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rs_world_supervisor.h"

#include <algorithm>
#include <set>
#include <utility>

#include "rise_origin/core/io/rs_io_manager.h"
#include "rise_origin/core/kernel/rs_kernel_manager.h"
#include "rise_origin/utils/rs_conf.h"
#include "rise_origin/utils/rs_exception.h"
#include "rise_origin/utils/string/rs_format.h"

using namespace rise::rsc;

namespace rise {

RS_WorldSupervisor::RS_WorldSupervisor(
    std::shared_ptr<RS_World> world,
    const RSC_SimulationUserAuthenticationConstant &authentication
)
    : _world(std::move(world)), _database(authentication) {
    _participants = {_world->kernel_manager.get(), _world->io_manager.get()};
}

RS_WorldSupervisor::~RS_WorldSupervisor() { stop(); }

/*****************************************************************
 * Life
 *****************************************************************/
void RS_WorldSupervisor::start() {
    {
        std::lock_guard lock(_transaction_mutex);
        if (_is_started) return;
        _is_started = true;
        for (RSize i = 0; i < _participants.size(); ++i) {
            _monitor_threads.push_back(
                std::make_unique<std::thread>(&RS_WorldSupervisor::_monitorThreadFunc, this, i)
            );
        }
    }
    _transaction_cv.notify_all();
}

void RS_WorldSupervisor::stop() {
    if (_monitor_threads.empty()) return;
    // The kernel manager closes itself when the world ends, and its monitor rolls back everything
    // in flight before leaving, so the other participants are closed only after it.
    _monitor_threads[0]->join();
    for (RSize i = 1; i < _monitor_threads.size(); ++i) {
        _participants[i]->closeTransactions();
        _monitor_threads[i]->join();
    }
    _monitor_threads.clear();
}

/*****************************************************************
 * Users
 *****************************************************************/
bool RS_WorldSupervisor::isUserAdmitted(const std::string &user_name) {
    std::lock_guard lock(_admitted_user_mutex);
    auto it = _admitted_users.find(user_name);
    return it != _admitted_users.end() && !it->second.expired();
}

std::shared_ptr<RS_WorldSupervisorUser> RS_WorldSupervisor::admitLocalUser() {
    return _admitUser(RS_WORLD_LOCAL_USER, RSE_WORLD_USER_TYPE_ADMINISTRATOR);
}

std::shared_ptr<RS_WorldSupervisorUser>
RS_WorldSupervisor::admitUser(const std::string &user_name, const std::string &password) {
    return _admitUser(user_name, _database.authenticate(user_name, password));
}

/*****************************************************************
 * User operations
 *****************************************************************/
std::string RS_WorldSupervisor::getWorldName(const std::string &user_name) { return _world->name; }

std::string
RS_WorldSupervisor::getWorldInfo(const std::string &user_name, const std::string &info_name) {
    if (!_world->waitForLive()) return "";
    return _world->kernel_manager->getInfo(info_name);
}

RSE_WorldStatus RS_WorldSupervisor::getWorldStatus(const std::string &user_name) {
    return _world->getStatusAndStatusInfo().first;
}

RSE_WorldStatus RS_WorldSupervisor::waitForWorldStatusChange(
    const std::string &user_name,
    RSE_WorldStatus last_status
) {
    return _world->waitForStatusChange(last_status);
}

void RS_WorldSupervisor::controlWorld(
    const std::string &user_name,
    RSE_WorldSupervisorControlType control_type
) {
    _requireAdministrator(user_name, "control the world");
    if (!_world->waitForLive()) return;
    switch (control_type) {
        case RSE_WORLD_SUPERVISOR_CONTROL_PAUSE:
            _world->kernel_manager->pauseKernel();
            break;
        case RSE_WORLD_SUPERVISOR_CONTROL_RESUME:
            _world->kernel_manager->resumeKernel();
            break;
        case RSE_WORLD_SUPERVISOR_CONTROL_TERMINATE:
            _world->kernel_manager->terminateKernel();
            break;
    }
}

RS_WorldMessageLog &RS_WorldSupervisor::getMessageLog(const std::string &user_name) {
    return _world->message_log;
}

void RS_WorldSupervisor::submitTransaction(
    const std::string &user_name,
    RS_WorldSupervisorTransaction transaction
) {
    if (transaction.commands.empty()) return;
    SubmittedTransaction submitted = _prepareTransaction(user_name, std::move(transaction));

    std::vector<SubmittedTransaction> finished;
    {
        std::unique_lock lock(_transaction_mutex);
        _transaction_cv.wait(lock, [this]() {
            return _is_started || _is_kernel_commit_thread_closed;
        });
        submitted.id = _next_transaction_id++;
        if (_is_kernel_commit_thread_closed) {
            _refuseTransaction(submitted, RS_MAX_SIZE, "world has terminated");
            finished.push_back(std::move(submitted));
        } else if (_trySubmitTransaction(std::move(submitted), _suspended_transactions, finished)) {
            _retrySuspendedTransactions(finished);
        }
    }
    for (auto &one : finished) _answerTransactionPromises(one);
}

rsc::RSC_World RS_WorldSupervisor::getWorldRSC(const std::string &user_name) {
    _requireAdministrator(user_name, "read the whole world");
    if (!_world->waitForLive()) return {};
    rsc::RSC_World world = _world->kernel_manager->getWorld();
    world.name = _world->name;
    for (const auto &recorder : _world->io_manager->getRecorderRSCs()) {
        world.recorders.push_back(recorder);
    }
    for (const auto &controller : _world->io_manager->getControllerRSCs()) {
        world.controllers.push_back(controller);
    }
    return world;
}

RS_WorldCharacterizationNames RS_WorldSupervisor::getCharacterizationNames(
    const std::string &user_name,
    RSE_WorldSupervisorNameScope name_scope
) {
    const bool is_administrator =
        _database.findUserType(user_name) == RSE_WORLD_USER_TYPE_ADMINISTRATOR;
    const bool is_whole_world =
        name_scope == RSE_WORLD_SUPERVISOR_NAME_SCOPE_WORLD ||
        (name_scope == RSE_WORLD_SUPERVISOR_NAME_SCOPE_MODIFIABLE && is_administrator);
    if (!is_whole_world) return _database.findObjectsOwnedBy(user_name);

    if (!_world->waitForLive()) return {};
    RS_WorldCharacterizationNames names = _world->kernel_manager->getWorldCharacterizationNames();
    names.recorders = _world->io_manager->getRecorderNames();
    names.controllers = _world->io_manager->getControllerNames();
    return names;
}

std::vector<RS_WorldCharacterizationName> RS_WorldSupervisor::findDirectDependencies(
    const std::string &user_name,
    const RS_WorldCharacterizationName &characterization_name
) {
    _checkCharacterizationAccess(user_name, characterization_name);
    return _database.findDependencies(characterization_name);
}

std::vector<RS_WorldCharacterizationName> RS_WorldSupervisor::findDirectDependents(
    const std::string &user_name,
    const RS_WorldCharacterizationName &characterization_name
) {
    _checkCharacterizationAccess(user_name, characterization_name);
    return _database.findDependents(characterization_name);
}

std::vector<RS_WorldCharacterizationName> RS_WorldSupervisor::findRemovalOrder(
    const std::string &user_name,
    const RS_WorldCharacterizationName &characterization_name
) {
    _checkCharacterizationAccess(user_name, characterization_name);
    return _database.findDependentsRecursively({characterization_name});
}

RS_Any RS_WorldSupervisor::findCharacterization(
    const std::string &user_name,
    const RS_WorldCharacterizationName &characterization_name
) {
    if (!_world->waitForLive()) return {};
    const std::string &name = characterization_name.name;
    switch (characterization_name.type) {
        case RSE_WORLD_RSC_RESOURCE:
            return RS_Any(_world->kernel_manager->findResource(name));
        case RSE_WORLD_RSC_ESSENCE:
            return RS_Any(_world->kernel_manager->findEssence(name));
        case RSE_WORLD_RSC_ENTITY:
            return RS_Any(_world->kernel_manager->findEntity(name));
        case RSE_WORLD_RSC_RECORD:
            return RS_Any(_world->kernel_manager->findRecord(name));
        case RSE_WORLD_RSC_SIGNAL:
            return RS_Any(_world->kernel_manager->findSignal(name));
        case RSE_WORLD_RSC_RECORDER:
            return RS_Any(_world->io_manager->findRecorder(name));
        case RSE_WORLD_RSC_CONTROLLER:
            return RS_Any(_world->io_manager->findController(name));
    }
    return {};
}

RIndex RS_WorldSupervisor::findCharacterizationGID(
    const std::string &user_name,
    const RS_WorldCharacterizationName &characterization_name
) {
    if (!_world->waitForLive()) return RS_NULL_INDEX;
    const std::string &name = characterization_name.name;
    switch (characterization_name.type) {
        case RSE_WORLD_RSC_RESOURCE:
            return _world->kernel_manager->findResourceGID(name);
        case RSE_WORLD_RSC_ESSENCE:
            return _world->kernel_manager->findEssenceGID(name);
        case RSE_WORLD_RSC_ENTITY:
            return _world->kernel_manager->findEntityGID(name);
        case RSE_WORLD_RSC_RECORD:
            return _world->kernel_manager->findRecordGID(name);
        case RSE_WORLD_RSC_SIGNAL:
            return _world->kernel_manager->findSignalGID(name);
        case RSE_WORLD_RSC_RECORDER:
            return _world->io_manager->findRecorderGID(name);
        case RSE_WORLD_RSC_CONTROLLER:
            return _world->io_manager->findControllerGID(name);
    }
    return RS_NULL_INDEX;
}

std::string RS_WorldSupervisor::findCharacterizationName(
    const std::string &user_name,
    RSE_WorldRSCType rsc_type,
    RIndex gid
) {
    if (!_world->waitForLive()) return "";
    switch (rsc_type) {
        case RSE_WORLD_RSC_RESOURCE:
            return _world->kernel_manager->findResourceName(gid);
        case RSE_WORLD_RSC_ESSENCE:
            return _world->kernel_manager->findEssenceName(gid);
        case RSE_WORLD_RSC_ENTITY:
            return _world->kernel_manager->findEntityName(gid);
        case RSE_WORLD_RSC_RECORD:
            return _world->kernel_manager->findRecordName(gid);
        case RSE_WORLD_RSC_SIGNAL:
            return _world->kernel_manager->findSignalName(gid);
        case RSE_WORLD_RSC_RECORDER:
            return _world->io_manager->findRecorderName(gid);
        case RSE_WORLD_RSC_CONTROLLER:
            return _world->io_manager->findControllerName(gid);
    }
    return "";
}

bool RS_WorldSupervisor::isEntityFrozen(const std::string &user_name, const std::string &name) {
    if (!_world->waitForLive()) return false;
    return _world->kernel_manager->isEntityFrozen(name);
}

void RS_WorldSupervisor::_monitorThreadFunc(RSize participant_index) {
    RS_WorldTransactionReport report;
    while (_participants[participant_index]->takeTransactionReport(report)) {
        std::vector<SubmittedTransaction> finished;
        {
            std::lock_guard lock(_transaction_mutex);
            auto it = _in_flight_transactions.find(report.id);
            if (it == _in_flight_transactions.end()) continue;
            bool is_every_part_reported = true;
            for (auto &part : it->second.parts) {
                if (part.participant_index == participant_index) {
                    part.report = std::move(report);
                    part.has_reported = true;
                }
                is_every_part_reported = is_every_part_reported && part.has_reported;
            }
            if (!is_every_part_reported) continue;

            SubmittedTransaction transaction = std::move(it->second);
            _in_flight_transactions.erase(it);
            _decideTransaction(transaction);
            finished.push_back(std::move(transaction));
            _retrySuspendedTransactions(finished);
        }
        for (auto &one : finished) _answerTransactionPromises(one);
    }

    // Only the kernel manager closes on its own, and its closing is the world ending, so nothing
    // waiting is ever run or reported. Every other participant is closed by stop() after this.
    if (participant_index != 0) return;
    std::vector<SubmittedTransaction> finished;
    {
        std::lock_guard lock(_transaction_mutex);
        _is_kernel_commit_thread_closed = true;
        for (auto &[id, transaction] : _in_flight_transactions) {
            for (const auto &part : transaction.parts) {
                if (part.has_reported && part.report.is_prepared) {
                    _participants[part.participant_index]->rollbackTransaction(id);
                }
            }
            _refuseTransaction(transaction, RS_MAX_SIZE, "world has terminated");
            _lock_table.releaseRows(transaction.id);
            finished.push_back(std::move(transaction));
        }
        _in_flight_transactions.clear();
        for (auto &transaction : _suspended_transactions) {
            _refuseTransaction(transaction, RS_MAX_SIZE, "world has terminated");
            _lock_table.cancelWaitingRows(transaction.id);
            finished.push_back(std::move(transaction));
        }
        _suspended_transactions.clear();
    }
    _transaction_cv.notify_all();
    for (auto &one : finished) _answerTransactionPromises(one);
}

std::shared_ptr<RS_WorldSupervisorUser>
RS_WorldSupervisor::_admitUser(const std::string &user_name, RSE_WorldUserType user_type) {
    std::lock_guard lock(_admitted_user_mutex);
    auto it = _admitted_users.find(user_name);
    if (it != _admitted_users.end() && !it->second.expired()) {
        RS_THROW(RS_InvalidAccessException("User '{}' is already admitted", user_name));
    }
    auto user = std::make_shared<RS_WorldSupervisorUser>(shared_from_this(), user_name, user_type);
    _admitted_users[user_name] = user;
    return user;
}

void RS_WorldSupervisor::_requireAdministrator(const std::string &user_name, const char *what)
    const {
    if (_database.findUserType(user_name) == RSE_WORLD_USER_TYPE_ADMINISTRATOR) return;
    RS_THROW(RS_InvalidAccessException("User '{}' may not {}", user_name, what));
}

void RS_WorldSupervisor::_checkCharacterizationAccess(
    const std::string &user_name,
    const RS_WorldCharacterizationName &characterization_name
) const {
    const std::string owner = _database.findObjectOwner(characterization_name);
    if (owner.empty()) {
        RS_THROW(RS_NotFoundException("Name [{}] not found", characterization_name.name));
    }
    if (owner == user_name) return;
    if (_database.findUserType(user_name) == RSE_WORLD_USER_TYPE_ADMINISTRATOR) return;
    RS_THROW(RS_InvalidAccessException(
        "Name [{}] is held by user '{}'", characterization_name.name, owner
    ));
}

RS_WorldSupervisor::SubmittedTransaction RS_WorldSupervisor::_prepareTransaction(
    const std::string &user_name,
    RS_WorldSupervisorTransaction &&transaction
) {
    SubmittedTransaction submitted;
    submitted.user_name = user_name;
    submitted.commands.reserve(transaction.commands.size());
    std::set<RS_WorldCharacterizationName> rows;
    for (RSize i = 0; i < transaction.commands.size(); ++i) {
        SubmittedCommand command;
        command.command = std::move(transaction.commands[i]);
        command.name = _getCommandName(command.command);
        command.dependencies = _getCommandDependencies(command.command);
        command.promise = std::move(transaction.promises[i]);
        if (!command.name.name.empty()) rows.insert(command.name);
        for (const auto &dependency : command.dependencies) rows.insert(dependency);
        submitted.commands.push_back(std::move(command));
    }
    submitted.rows.assign(rows.begin(), rows.end());

    // One part per participant that runs any of the commands, in participant order.
    for (RSize participant_index = 0; participant_index < _participants.size();
         ++participant_index) {
        TransactionPart part;
        part.participant_index = participant_index;
        for (RSize i = 0; i < submitted.commands.size(); ++i) {
            if (_getCommandParticipantIndex(submitted.commands[i].command.type) ==
                participant_index) {
                part.command_indices.push_back(i);
            }
        }
        if (!part.command_indices.empty()) submitted.parts.push_back(std::move(part));
    }
    return submitted;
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

    RSize failed_index = RS_MAX_SIZE;
    std::string reason = _checkTransactionUnderLocks(transaction, failed_index);
    if (!reason.empty()) {
        _lock_table.releaseRows(transaction.id);
        _refuseTransaction(transaction, failed_index, reason);
        finished.push_back(std::move(transaction));
        return true;
    }

    // Every part is handed down before any vote is read, so the transaction is in flight first.
    std::vector<RS_WorldTransaction> part_transactions;
    for (const TransactionPart &part : transaction.parts) {
        RS_WorldTransaction part_transaction;
        part_transaction.id = transaction.id;
        for (RSize index : part.command_indices) {
            part_transaction.commands.push_back(transaction.commands[index].command);
        }
        part_transactions.push_back(std::move(part_transaction));
    }
    std::vector<RSize> participant_indices;
    for (const TransactionPart &part : transaction.parts) {
        participant_indices.push_back(part.participant_index);
    }
    _in_flight_transactions.emplace(transaction.id, std::move(transaction));
    for (RSize i = 0; i < part_transactions.size(); ++i) {
        _participants[participant_indices[i]]->submitTransaction(std::move(part_transactions[i]));
    }
    return false;
}

std::string RS_WorldSupervisor::_checkTransactionUnderLocks(
    const SubmittedTransaction &transaction,
    RSize &failed_index
) {
    const bool is_administrator =
        _database.findUserType(transaction.user_name) == RSE_WORLD_USER_TYPE_ADMINISTRATOR;

    // Names this transaction has added or removed so far, so a later command sees an earlier one.
    std::set<RS_WorldCharacterizationName> added_names;
    std::set<RS_WorldCharacterizationName> removed_names;

    for (RSize i = 0; i < transaction.commands.size(); ++i) {
        failed_index = i;
        const SubmittedCommand &command = transaction.commands[i];
        const RSE_WorldCommandType type = command.command.type;
        const RS_WorldCharacterizationName &name = command.name;

        if (type == RSE_WORLD_COMMAND_SET_SIMULATION) {
            if (!is_administrator) return "only an administrator may set the simulation";
            continue;
        }

        const bool is_in_database = _database.hasObject(name) && removed_names.count(name) == 0;
        const bool is_held_by_user =
            (is_in_database && _database.findObjectOwner(name) == transaction.user_name) ||
            added_names.count(name) > 0;

        if (_isAddCommand(type)) {
            try {
                _validateCommandRSC(_validator, command.command);
            } catch (const std::exception &failure) {
                return failure.what();
            }
            const bool is_update = type == RSE_WORLD_COMMAND_UPDATE_RESOURCE ||
                                   type == RSE_WORLD_COMMAND_UPDATE_ESSENCE;
            if (is_update) {
                if (is_in_database && !is_held_by_user && !is_administrator) {
                    return format(
                        "Name [{}] is held by user '{}'", name.name, _database.findObjectOwner(name)
                    );
                }
            } else if (is_in_database || added_names.count(name) > 0) {
                return format("Name [{}] is already in use", name.name);
            }
            for (const auto &dependency : command.dependencies) {
                if (added_names.count(dependency) > 0) continue;
                if (!_database.hasObject(dependency) || removed_names.count(dependency) > 0) {
                    continue;
                }
                if (!_database.isObjectEphemeral(dependency)) continue;
                if (_database.findObjectOwner(dependency) != transaction.user_name) {
                    return format(
                        "Name [{}] is built on [{}], an ephemeral object of user '{}'",
                        name.name,
                        dependency.name,
                        _database.findObjectOwner(dependency)
                    );
                }
                return format(
                    "Name [{}] is not ephemeral and cannot be built on the ephemeral [{}]",
                    name.name,
                    dependency.name
                );
            }
            added_names.insert(name);
            removed_names.erase(name);
            continue;
        }

        // Remove, freeze and unfreeze: the name must exist, it must be the user's, and a removal
        // must leave nothing built on it.
        if (!is_in_database && added_names.count(name) == 0) {
            return format("Name [{}] not found", name.name);
        }
        if (!is_held_by_user && !is_administrator) {
            return format(
                "Name [{}] is held by user '{}'", name.name, _database.findObjectOwner(name)
            );
        }
        const bool is_remove =
            type == RSE_WORLD_COMMAND_REMOVE_RESOURCE || type == RSE_WORLD_COMMAND_REMOVE_ESSENCE ||
            type == RSE_WORLD_COMMAND_REMOVE_ENTITY || type == RSE_WORLD_COMMAND_REMOVE_RECORD ||
            type == RSE_WORLD_COMMAND_REMOVE_SIGNAL || type == RSE_WORLD_COMMAND_REMOVE_RECORDER ||
            type == RSE_WORLD_COMMAND_REMOVE_CONTROLLER;
        if (!is_remove) continue;
        std::vector<std::string> dependent_names;
        for (const auto &dependent : _database.findDependents(name)) {
            if (removed_names.count(dependent) > 0) continue;
            dependent_names.push_back(dependent.name);
        }
        if (!dependent_names.empty()) {
            std::string joined;
            for (const auto &one : dependent_names) joined += (joined.empty() ? "" : ", ") + one;
            return format("Name [{}] cannot be removed, it is built on by: {}", name.name, joined);
        }
        removed_names.insert(name);
        added_names.erase(name);
    }
    failed_index = RS_MAX_SIZE;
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

    // The database is written before the rows are released, so whoever takes them next reads the
    // world with this transaction in it. A participant that voted no has already rolled back and
    // waits for nothing.
    if (transaction.is_committed) _writeTransactionToDatabase(transaction);
    for (const TransactionPart &part : transaction.parts) {
        if (!part.report.is_prepared) continue;
        if (transaction.is_committed) {
            _participants[part.participant_index]->commitTransaction(transaction.id);
        } else {
            _participants[part.participant_index]->rollbackTransaction(transaction.id);
        }
    }
    _fillTransactionResults(transaction);
    _lock_table.releaseRows(transaction.id);
}

void RS_WorldSupervisor::_fillTransactionResults(SubmittedTransaction &transaction) {
    for (auto &command : transaction.commands) {
        command.result =
            transaction.is_committed
                ? RS_WorldTaskData(RS_WorldTaskDataSuccess{})
                : RS_WorldTaskData(RS_WorldTaskDataFailed{"rolled back with the transaction"});
    }
    for (const TransactionPart &part : transaction.parts) {
        for (RSize i = 0; i < part.command_indices.size() && i < part.report.reports.size(); ++i) {
            SubmittedCommand &command = transaction.commands[part.command_indices[i]];
            const RS_WorldCommandReport &one = part.report.reports[i];
            if (!one.is_success) {
                command.result = RS_WorldTaskDataFailed{one.reason};
            } else if (transaction.is_committed && one.gid != RS_NULL_INDEX) {
                command.result = RS_WorldTaskDataCreated{one.gid, one.rsc_name.name};
            }
        }
    }
}

void RS_WorldSupervisor::_refuseTransaction(
    SubmittedTransaction &transaction,
    RSize failed_index,
    const std::string &reason
) {
    const std::string aborted = format("aborted because of a refused command: {}", reason);
    for (RSize i = 0; i < transaction.commands.size(); ++i) {
        const bool is_refused = failed_index == RS_MAX_SIZE || i == failed_index;
        transaction.commands[i].result = RS_WorldTaskDataFailed{is_refused ? reason : aborted};
    }
}

void RS_WorldSupervisor::_writeTransactionToDatabase(const SubmittedTransaction &transaction) {
    for (const SubmittedCommand &command : transaction.commands) {
        const RSE_WorldCommandType type = command.command.type;
        const RS_WorldCharacterizationName &name = command.name;
        switch (type) {
            case RSE_WORLD_COMMAND_UPDATE_RESOURCE:
            case RSE_WORLD_COMMAND_UPDATE_ESSENCE:
                // The owner and what is built on the name stay; what it is built on is re-read.
                for (const auto &old : _database.findDependencies(name)) {
                    _database.removeDependency(name, old);
                }
                if (!_database.hasObject(name)) {
                    _database.addObject(name, transaction.user_name, false);
                }
                for (const auto &dependency : command.dependencies) {
                    _database.addDependency(name, dependency);
                }
                break;
            case RSE_WORLD_COMMAND_ADD_RESOURCE:
            case RSE_WORLD_COMMAND_ADD_ESSENCE:
            case RSE_WORLD_COMMAND_ADD_ENTITY:
            case RSE_WORLD_COMMAND_ADD_RECORD:
            case RSE_WORLD_COMMAND_ADD_SIGNAL:
            case RSE_WORLD_COMMAND_ADD_RECORDER:
            case RSE_WORLD_COMMAND_ADD_CONTROLLER:
                _database.addObject(name, transaction.user_name, false);
                for (const auto &dependency : command.dependencies) {
                    _database.addDependency(name, dependency);
                }
                break;
            case RSE_WORLD_COMMAND_REMOVE_RESOURCE:
            case RSE_WORLD_COMMAND_REMOVE_ESSENCE:
            case RSE_WORLD_COMMAND_REMOVE_ENTITY:
            case RSE_WORLD_COMMAND_REMOVE_RECORD:
            case RSE_WORLD_COMMAND_REMOVE_SIGNAL:
            case RSE_WORLD_COMMAND_REMOVE_RECORDER:
            case RSE_WORLD_COMMAND_REMOVE_CONTROLLER:
                _database.removeObject(name);
                break;
            default:
                break;
        }
    }
}

void RS_WorldSupervisor::_answerTransactionPromises(SubmittedTransaction &transaction) {
    for (auto &command : transaction.commands) command.promise.set_value(command.result);
}

RSize RS_WorldSupervisor::_getCommandParticipantIndex(RSE_WorldCommandType type) {
    switch (type) {
        case RSE_WORLD_COMMAND_ADD_RECORDER:
        case RSE_WORLD_COMMAND_REMOVE_RECORDER:
        case RSE_WORLD_COMMAND_ADD_CONTROLLER:
        case RSE_WORLD_COMMAND_REMOVE_CONTROLLER:
            return 1;
        default:
            return 0;
    }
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
        return variant.visit([](const auto &held) -> std::string { return held.name; });
    };
    const RS_Any &argument = command.argument;
    switch (command.type) {
        case RSE_WORLD_COMMAND_ADD_RESOURCE:
            return {RSE_WORLD_RSC_RESOURCE, name_of(argument.as<RSC_ResourceVariant>())};
        case RSE_WORLD_COMMAND_UPDATE_RESOURCE:
            return {
                RSE_WORLD_RSC_RESOURCE,
                argument.as<std::pair<std::string, RSC_ResourceVariant>>().first};
        case RSE_WORLD_COMMAND_REMOVE_RESOURCE:
            return {RSE_WORLD_RSC_RESOURCE, argument.as<std::string>()};
        case RSE_WORLD_COMMAND_ADD_ESSENCE:
            return {RSE_WORLD_RSC_ESSENCE, name_of(argument.as<RSC_EssenceVariant>())};
        case RSE_WORLD_COMMAND_UPDATE_ESSENCE:
            return {
                RSE_WORLD_RSC_ESSENCE,
                argument.as<std::pair<std::string, RSC_EssenceVariant>>().first};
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
        RS_WorldCharacterizationName one{type, name};
        if (std::find(dependencies.begin(), dependencies.end(), one) == dependencies.end()) {
            dependencies.push_back(std::move(one));
        }
    };
    auto read_essence = [&](const RSC_EssenceVariant &essence) {
        essence.visit([&](const auto &held) {
            using Held = std::decay_t<decltype(held)>;
            if constexpr (std::is_base_of_v<RSC_MaterialUnaryProperty, Held>) {
                add(RSE_WORLD_RSC_ESSENCE, held.material_reference);
            }
            if constexpr (std::is_same_v<Held, RSC_MaterialOpticalPropertySimpleMicrofacet>) {
                add(RSE_WORLD_RSC_RESOURCE, held.albedo_texture_reference);
                add(RSE_WORLD_RSC_RESOURCE, held.roughness_metalness_texture_reference);
                add(RSE_WORLD_RSC_RESOURCE, held.emission_texture_reference);
            }
            if constexpr (std::is_base_of_v<RSC_MaterialPairPropertyBase, Held>) {
                add(RSE_WORLD_RSC_ESSENCE, held.first_material_reference);
                add(RSE_WORLD_RSC_ESSENCE, held.second_material_reference);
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
            argument.as<RSC_EntityVariant>().visit([&](const auto &held) {
                using Held = std::decay_t<decltype(held)>;
                if constexpr (std::is_same_v<Held, RSC_CosmicBackgroundUniform>) {
                    add(RSE_WORLD_RSC_RESOURCE, held.texture_reference);
                }
                if constexpr (std::is_base_of_v<RSC_FloorBase, Held>) {
                    add(RSE_WORLD_RSC_ESSENCE, held.material_reference);
                }
                if constexpr (std::is_base_of_v<RSC_StructureBase, Held>) {
                    for (const auto &material : held.material_references) {
                        add(RSE_WORLD_RSC_ESSENCE, material);
                    }
                }
                if constexpr (std::is_same_v<Held, RSC_CameraPerspectiveRigidBodyLinked> || std::is_same_v<Held, RSC_CameraStereoRigidBodyLinked> || std::is_same_v<Held, RSC_RaySensorRigidBodyLinked>) {
                    add(RSE_WORLD_RSC_ENTITY, held.structure_name);
                }
                // A structure, a camera and a ray sensor carry their own record and signal, which
                // name the controller and the recorder they are sent to and read from.
                if constexpr (!std::is_base_of_v<RSC_CosmicBackgroundBase, Held> && !std::is_base_of_v<RSC_FloorBase, Held>) {
                    add(RSE_WORLD_RSC_CONTROLLER, held.record->target_controller_reference);
                    add(RSE_WORLD_RSC_RECORDER, held.record->target_recorder_reference);
                    add(RSE_WORLD_RSC_CONTROLLER, held.signal->source_controller_reference);
                }
            });
            break;
        case RSE_WORLD_COMMAND_ADD_RECORD:
            argument.as<RSC_RecordVariant>().visit([&](const auto &held) {
                using Held = std::decay_t<decltype(held)>;
                add(RSE_WORLD_RSC_CONTROLLER, held.target_controller_reference);
                add(RSE_WORLD_RSC_RECORDER, held.target_recorder_reference);
                if constexpr (std::is_same_v<Held, RSC_IntersectRegionCuboidRigidBodyLinked> || std::is_same_v<Held, RSC_IntersectRegionSphereRigidBodyLinked>) {
                    add(RSE_WORLD_RSC_ENTITY, held.structure_name);
                }
            });
            break;
        case RSE_WORLD_COMMAND_ADD_SIGNAL:
            argument.as<RSC_SignalVariant>().visit([&](const auto &held) {
                add(RSE_WORLD_RSC_CONTROLLER, held.source_controller_reference);
                add(RSE_WORLD_RSC_ENTITY, held.structure_name);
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
        variant.visit([&](const auto &held) { validator.validate(held); });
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
