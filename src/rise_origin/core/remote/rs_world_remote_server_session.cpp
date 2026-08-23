// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rs_world_remote_server_session.h"

#include <chrono>
#include <cstring>

#include "rise_origin/utils/string/rs_format.h"
#include "rs_world_remote_server.h"

namespace rise {

RS_WorldRemoteServerSession::RS_WorldRemoteServerSession(
    RBigIndex id,
    const rsc::RSC_SimulationRemote &config,
    RS_MemoryProvider *host_provider,
    RS_WorldRemoteServer *server
)
    : _id(id),
      _host_provider(host_provider),
      _server(server),
      _codec(config.codec, host_provider) {}

void RS_WorldRemoteServerSession::init() {
    if (logging::get("root")) {
        _logger = logging::get("root")->clone(format("world remote session {}", _id));
    }
    for (Pack &pack : _send_packs) pack.memory = RS_NdMemory<RByte>(0, _host_provider);
    for (Pack &pack : _recv_packs) pack.memory = RS_NdMemory<RByte>(0, _host_provider);
}

void RS_WorldRemoteServerSession::start(const std::string &user_name, RSE_WorldUserType user_type) {
    _user_name = user_name;
    _user_type = user_type;
    _is_connected = true;
}

void RS_WorldRemoteServerSession::stop() {
    _is_connected = false;

    // The step sleeps under this lock, so it is taken before the wake to make sure the step is
    // either already waiting or has not read the flag yet.
    std::lock_guard lock(_buffer_mutex);
    _buffer_ready_cv.notify_all();
}

void RS_WorldRemoteServerSession::free() {
    // A task encodes into the buffers this gives up, so they stay until it is done.
    {
        std::unique_lock lock(_buffer_mutex);
        _buffer_ready_cv.wait(lock, [this] { return _running_buffer_operation_num == 0; });

        for (Pack &pack : _send_packs) {
            pack.memory = RS_NdMemory<RByte>();
            pack.state = PackState::FREE;
        }
        for (Pack &pack : _recv_packs) {
            pack.memory = RS_NdMemory<RByte>();
            pack.state = PackState::FREE;
        }
    }

    std::lock_guard lock(_transaction_mutex);
    _is_transaction_open = false;
    _transaction_requests.clear();
    _transaction_rsc_names.clear();
}

bool RS_WorldRemoteServerSession::isConnected() const { return _is_connected; }

RBigIndex RS_WorldRemoteServerSession::getId() const { return _id; }

const std::string &RS_WorldRemoteServerSession::getUserName() const { return _user_name; }

RSE_WorldUserType RS_WorldRemoteServerSession::getUserType() const { return _user_type; }

std::future<RSE_RemoteServerSessionSendControlState> RS_WorldRemoteServerSession::sendControl(
    RBigFloat time,
    const std::vector<RS_WorldController> &controllers,
    bool is_snapshot_needed
) {
    auto answer = std::make_shared<std::promise<RSE_RemoteServerSessionSendControlState>>();
    std::future<RSE_RemoteServerSessionSendControlState> send_state = answer->get_future();
    // In asynchronous mode the answer goes out before the encode, so an encode that failed is
    // reported on the step that follows instead of never.
    std::unique_lock lock(_buffer_mutex);
    if (!_is_connected || _has_encoding_failure) {
        answer->set_value(RSE_REMOTE_SERVER_SESSION_SEND_CONTROL_FAILED);
        return send_state;
    }

    // The task needs the buffers, so it holds an operation to prevent a free.
    auto operation = std::make_shared<BufferOperation>(this);
    lock.unlock();

    _server->submitControlTask([this, time, &controllers, is_snapshot_needed, answer, operation] {
        if (!is_snapshot_needed) {
            // The caller waits on the answer, so the codec reads the engine's memory right here.
            answer->set_value(_encodeControl(time, controllers));
        } else {
            // A session has one codec, so it encodes one step at a time. A step that finds the
            // last encode still running is dropped, which leaves the client the newest step this
            // encoder can keep up with.
            bool is_encoding = false;
            {
                std::lock_guard lock(_buffer_mutex);
                is_encoding = _is_encoding;
                if (!is_encoding) _is_encoding = true;
            }

            if (is_encoding) {
                RS_LOG(_logger, warn, "Encoding not finished, this step is dropped.");
                answer->set_value(RSE_REMOTE_SERVER_SESSION_SEND_CONTROL_DROPPED);
            } else {
                StagingControllers staging;
                bool is_taken = _copyControl(time, controllers, staging);

                // The answer covers taking the step out of the engine's memory and nothing more,
                // since the caller is let go before the encode. What the encode makes of the step
                // is written to the log rather than answered.
                answer->set_value(
                    is_taken ? RSE_REMOTE_SERVER_SESSION_SEND_CONTROL_SUCCESS
                             : RSE_REMOTE_SERVER_SESSION_SEND_CONTROL_FAILED
                );
                if (is_taken) _encodeControl(staging.time, staging.controllers);

                std::lock_guard lock(_buffer_mutex);
                _is_encoding = false;
            }
        }
        operation->finish();
    });
    return send_state;
}

bool RS_WorldRemoteServerSession::waitControl(RFloat timeout_seconds) {
    std::unique_lock lock(_buffer_mutex);
    _buffer_ready_cv.wait_for(lock, std::chrono::duration<RFloat>(timeout_seconds), [this] {
        return _findFirstPackIndexWithState(_recv_packs, PackState::READY) != RS_NULL_INDEX ||
               !_is_connected;
    });
    return _findFirstPackIndexWithState(_recv_packs, PackState::READY) != RS_NULL_INDEX;
}

std::future<bool> RS_WorldRemoteServerSession::recvControl(
    std::vector<RS_WorldController> &controllers
) {
    auto answer = std::make_shared<std::promise<bool>>();
    std::future<bool> is_read = answer->get_future();
    std::unique_lock lock(_buffer_mutex);
    if (!_is_connected) {
        answer->set_value(false);
        return is_read;
    }

    // The task needs the buffers, so it holds an operation to prevent a free.
    auto operation = std::make_shared<BufferOperation>(this);
    lock.unlock();

    _server->submitControlTask([this, &controllers, answer, operation] {
        answer->set_value(_decodeControl(controllers));

        operation->finish();
    });
    return is_read;
}

RIndex RS_WorldRemoteServerSession::takeSendPack(RS_NdMemory<RByte> &pack) {
    std::lock_guard lock(_buffer_mutex);
    RIndex index = _takeNewestReadyPackIndex(_send_packs);
    if (index == RS_NULL_INDEX) return RS_NULL_INDEX;

    // The memory is shared rather than copied, so the caller keeps the bytes alive for as long as
    // it holds them, and the state keeps the encoder off them.
    pack = _send_packs[index].memory;
    return index;
}

void RS_WorldRemoteServerSession::freeSendPack(RIndex index) {
    if (index == RS_NULL_INDEX) return;
    std::lock_guard lock(_buffer_mutex);
    _send_packs[index].state = PackState::FREE;
}

void RS_WorldRemoteServerSession::putRecvPack(const RByte *data, RBigSize size) {
    std::unique_lock lock(_buffer_mutex);
    RIndex index = _takeWritablePackIndex(_recv_packs);
    if (index == RS_NULL_INDEX) {
        RS_LOG(_logger, warn, "Both control packs are being read, this one is dropped.");
        return;
    }
    BufferOperation operation(this);
    lock.unlock();

    _recv_packs[index].memory.resize(size, false);
    if (size > 0) std::memcpy(_recv_packs[index].memory.toMemoryPtr().as<RByte>(), data, size);

    lock.lock();
    _recv_packs[index].state = PackState::READY;
    _recv_packs[index].ready_order = _next_ready_order++;
    operation.finishWithoutLock();
}

void RS_WorldRemoteServerSession::putHandleRequest(
    RBigIndex request_id,
    const RS_WorldRemoteHandleParsedRequest &request
) {
    if (request.method == "beginModificationTransaction") {
        {
            std::lock_guard lock(_transaction_mutex);
            _is_transaction_open = true;
            _transaction_requests.clear();
            _transaction_rsc_names.clear();
        }
        _server->answerHandleRequest(_id, request_id, "");
        return;
    }

    if (request.method == "endModificationTransaction") {
        std::deque<std::pair<RBigIndex, RS_WorldRemoteHandleParsedRequest>> transaction_requests;
        {
            std::lock_guard lock(_transaction_mutex);
            _is_transaction_open = false;
            transaction_requests.swap(_transaction_requests);
            _transaction_rsc_names.clear();
        }
        _server->submitHandleTransaction(_id, request_id, std::move(transaction_requests));
        return;
    }

    bool is_full = false;
    bool is_in_transaction = false;
    bool is_name_in_transaction = false;
    {
        std::lock_guard lock(_transaction_mutex);
        if (_is_transaction_open) {
            std::string name = RS_WorldRemoteServer::getHandleRequestRSCName(request);
            if (RS_WorldRemoteServer::isHandleRequestWorldChangingCommand(request.method)) {
                is_full = _transaction_requests.size() >= RS_WORLD_TRANSACTION_MAX_SIZE;
                is_in_transaction = !is_full;
                if (is_in_transaction) {
                    _transaction_requests.emplace_back(request_id, request);
                    if (!name.empty()) _transaction_rsc_names.insert(std::move(name));
                }
            } else {
                // A read goes through, since holding it would leave the client waiting for an
                // answer it must send the end to get. What the transaction is changing reads as
                // not there, the way a staged name reads on the world itself.
                is_name_in_transaction = !name.empty() && _transaction_rsc_names.count(name) > 0;
            }
        }
    }

    if (is_name_in_transaction) {
        _server->answerHandleRequestAbsent(_id, request_id, request);
        return;
    }
    if (is_full) {
        _server->answerHandleRequest(
            _id,
            request_id,
            format("A transaction holds at most {} calls", RS_WORLD_TRANSACTION_MAX_SIZE)
        );
        return;
    }
    if (is_in_transaction) return;

    _server->submitHandleRequest(_id, request_id, request);
}

RS_WorldRemoteServerSession::BufferOperation::BufferOperation(RS_WorldRemoteServerSession *session)
    : session(session) {
    session->_running_buffer_operation_num++;
}

RS_WorldRemoteServerSession::BufferOperation::~BufferOperation() { finish(); }

void RS_WorldRemoteServerSession::BufferOperation::finish() {
    if (is_finished) return;
    std::lock_guard lock(session->_buffer_mutex);
    finishWithoutLock();
}

void RS_WorldRemoteServerSession::BufferOperation::finishWithoutLock() {
    if (is_finished) return;
    is_finished = true;
    session->_running_buffer_operation_num--;
    session->_buffer_ready_cv.notify_all();
}

bool RS_WorldRemoteServerSession::_copyControl(
    RBigFloat time,
    const std::vector<RS_WorldController> &controllers,
    StagingControllers &staging
) {
    staging.time = time;

    RBigSize staging_size = 0;
    for (const RS_WorldController &controller : controllers) {
        for (const RS_WorldRecordVariant &record : controller.records) {
            staging_size += _getGroupSize(record, RS_WORLD_RECORD_ALIGN_SIZE);
        }
        for (const RS_WorldSignalVariant &signal : controller.signals) {
            staging_size += _getGroupSize(signal, RS_WORLD_SIGNAL_ALIGN_SIZE);
        }
    }

    try {
        staging.memory = RS_NdMemory<RByte>(staging_size, _host_provider);

        RBigSize offset = 0;
        staging.controllers.reserve(controllers.size());
        for (const RS_WorldController &controller : controllers) {
            RS_WorldController copy;
            copy.name = controller.name;
            copy.records.reserve(controller.records.size());
            copy.signals.reserve(controller.signals.size());

            for (const RS_WorldRecordVariant &record : controller.records) {
                RS_WorldRecordVariant target;
                _copyGroup(record, target, staging.memory.toMemoryPtr() + offset);
                offset += _getGroupSize(record, RS_WORLD_RECORD_ALIGN_SIZE);
                copy.records.push_back(std::move(target));
            }
            for (const RS_WorldSignalVariant &signal : controller.signals) {
                RS_WorldSignalVariant target;
                _copyGroup(signal, target, staging.memory.toMemoryPtr() + offset);
                offset += _getGroupSize(signal, RS_WORLD_SIGNAL_ALIGN_SIZE);
                copy.signals.push_back(std::move(target));
            }
            staging.controllers.push_back(std::move(copy));
        }
    } catch (const std::exception &error) {
        RS_LOG(_logger, warn, "Cannot take the step out: {}.", error.what());
        return false;
    }
    return true;
}

RSE_RemoteServerSessionSendControlState RS_WorldRemoteServerSession::_encodeControl(
    RBigFloat time,
    const std::vector<RS_WorldController> &controllers
) {
    RIndex index = RS_NULL_INDEX;
    {
        std::lock_guard lock(_buffer_mutex);
        index = _takeWritablePackIndex(_send_packs);
        if (index == RS_NULL_INDEX) {
            RS_LOG(_logger, warn, "Both outgoing packs are being sent, this step is dropped.");
            return RSE_REMOTE_SERVER_SESSION_SEND_CONTROL_DROPPED;
        }
    }

    try {
        _codec.encodeServer(time, controllers, _send_packs[index].memory);
    } catch (const std::exception &error) {
        std::lock_guard lock(_buffer_mutex);
        _send_packs[index].state = PackState::FREE;
        _has_encoding_failure = true;
        RS_LOG(_logger, warn, "Cannot encode the control {}.", error.what());
        return RSE_REMOTE_SERVER_SESSION_SEND_CONTROL_FAILED;
    }

    {
        std::lock_guard lock(_buffer_mutex);
        _send_packs[index].state = PackState::READY;
        _send_packs[index].ready_order = _next_ready_order++;
    }
    _server->notifySendPackReady(_id);
    return RSE_REMOTE_SERVER_SESSION_SEND_CONTROL_SUCCESS;
}

bool RS_WorldRemoteServerSession::_decodeControl(std::vector<RS_WorldController> &controllers) {
    RIndex index = RS_NULL_INDEX;
    {
        std::lock_guard lock(_buffer_mutex);
        index = _takeNewestReadyPackIndex(_recv_packs);
        if (index == RS_NULL_INDEX) return false;
    }

    bool is_read = true;
    if (!controllers.empty()) {
        try {
            _codec.decodeServer(_recv_packs[index].memory, controllers);
        } catch (const std::exception &error) {
            RS_LOG(_logger, warn, "Cannot decode the control: {}.", error.what());
            is_read = false;
        }
    }

    std::lock_guard lock(_buffer_mutex);
    _recv_packs[index].state = PackState::FREE;
    return is_read;
}

RIndex
RS_WorldRemoteServerSession::_findFirstPackIndexWithState(Pack (&packs)[2], PackState state) {
    for (RIndex i = 0; i < 2; i++) {
        if (packs[i].state == state) return i;
    }
    return RS_NULL_INDEX;
}

RIndex RS_WorldRemoteServerSession::_findNewestReadyPackIndex(Pack (&packs)[2]) {
    RIndex index = RS_NULL_INDEX;
    for (RIndex i = 0; i < 2; i++) {
        if (packs[i].state != PackState::READY) continue;
        if (index == RS_NULL_INDEX || packs[i].ready_order > packs[index].ready_order) index = i;
    }
    return index;
}

RIndex RS_WorldRemoteServerSession::_takeNewestReadyPackIndex(Pack (&packs)[2]) {
    RIndex index = _findNewestReadyPackIndex(packs);
    if (index == RS_NULL_INDEX) return RS_NULL_INDEX;

    // Taking the newest is what makes every older one stale, so they are given up here rather than
    // read after it and put the reader back in time.
    for (RIndex i = 0; i < 2; i++) {
        if (i != index && packs[i].state == PackState::READY) packs[i].state = PackState::FREE;
    }
    packs[index].state = PackState::TAKEN;
    return index;
}

RIndex RS_WorldRemoteServerSession::_takeWritablePackIndex(Pack (&packs)[2]) {
    RIndex index = _findFirstPackIndexWithState(packs, PackState::FREE);
    if (index == RS_NULL_INDEX) {
        for (RIndex i = 0; i < 2; i++) {
            if (packs[i].state != PackState::READY) continue;
            if (index == RS_NULL_INDEX || packs[i].ready_order < packs[index].ready_order) {
                index = i;
            }
        }
    }
    if (index != RS_NULL_INDEX) packs[index].state = PackState::FILLING;
    return index;
}

template <typename Variant>
RBigSize RS_WorldRemoteServerSession::_getGroupSize(const Variant &group, RBigSize align_size) {
    RBigSize group_size = 0;
    group.visit([&group_size](const auto &held) {
        typename RS_WorldMetaDataOf<std::decay_t<decltype(held)>>::Type metadata;
        metadata.fromData(held);
        group_size = metadata.required_memory_size;
    });
    return (group_size + align_size - 1) / align_size * align_size;
}

template <typename Variant>
void RS_WorldRemoteServerSession::_copyGroup(
    const Variant &source,
    Variant &target,
    const RS_MemoryPtr &memory
) {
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
