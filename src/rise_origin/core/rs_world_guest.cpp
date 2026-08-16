// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rs_world_guest.h"

#include <utility>
#include <vector>

#include "rise_origin/core/rs_world_controller.h"
#include "rise_origin/device/platform/rs_platform.h"
#include "rise_origin/utils/rs_def.h"
#include "rise_origin/utils/rs_exception.h"
#include "rise_origin/utils/rs_logging.h"

using namespace rise::device;

namespace rise {

void RS_WorldGuest::init() {
    host_provider = getMemoryProvider({RSE_DEVICE_TYPE_CPU, 0});
    client = std::make_shared<RS_WorldRemoteClient>(host_provider.get());
    client->init();
}

std::pair<std::shared_ptr<RS_WorldRemoteHandle>, std::shared_ptr<RS_WorldCallback>>
RS_WorldGuest::connect(
    const std::string &url,
    const std::string &username,
    const std::string &password,
    RFloat server_timeout_seconds
) {
    try {
        client->connect(url, username, password, server_timeout_seconds);
    } catch (const RS_BaseException &failure) {
        RS_LOG(logging::get("root"), error, "{}.", failure.what());
        disconnect();
        throw;
    }

    handle = std::make_shared<RS_WorldRemoteHandle>(client);
    callback = std::make_shared<RS_WorldCallback>(handle->name());

    // The step is one exchange: the signals the last callback wrote go out, this step's records
    // come back, and the callback runs on them.
    client_thread = std::make_unique<std::thread>([this]() {
        std::vector<RS_WorldController> controllers;
        RBigFloat time = 0;
        while (client->isConnected()) {
            // A step that does not arrive is the end of the connection.
            if (!client->exchange(time, controllers)) break;
            (*callback)(time, controllers);
        }
        client->disconnect();
    });

    return {handle, callback};
}

void RS_WorldGuest::disconnect() {
    if (client) client->disconnect();
}

void RS_WorldGuest::free() {
    if (client_thread && client_thread->joinable()) client_thread->join();
    client_thread.reset();

    callback.reset();
    handle.reset();

    if (client) client->free();
    client.reset();
    host_provider.reset();
}

bool RS_WorldGuest::isConnected() const { return client && client->isConnected(); }

}  // namespace rise
