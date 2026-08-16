// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_GUEST_H
#define RS_WORLD_GUEST_H

#include <memory>
#include <string>
#include <thread>
#include <utility>

#include "rise_origin/core/handle/rs_world_remote_handle.h"
#include "rise_origin/core/remote/rs_world_remote_client.h"
#include "rise_origin/core/rs_world_callback.h"
#include "rise_origin/utils/memory/rs_memory.h"

namespace rise {

class RS_WorldGuest {
   public:
    /*****************************************************************
     * Data
     *****************************************************************/
    std::shared_ptr<RS_MemoryProvider> host_provider;
    std::shared_ptr<RS_WorldRemoteClient> client;
    std::shared_ptr<RS_WorldRemoteHandle> handle;
    std::shared_ptr<RS_WorldCallback> callback;
    std::unique_ptr<std::thread> client_thread;

    /*****************************************************************
     * Methods
     *****************************************************************/
    RS_WorldGuest() = default;

    // Copy constructor is deleted
    RS_WorldGuest(const RS_WorldGuest &) = delete;

    void init();

    /**
     * @brief Attend a world served elsewhere.
     * @param url Address of the world, as rise_origin://address:port.
     * @param username Account the world admits this guest under.
     * @param password Password of that account.
     * @return The world handle and the rebindable world callback the client drives each step.
     * @throws RS_InvalidArgumentException when the url is not rise_origin://address:port.
     * @throws RS_CommunicationException when the world cannot be reached or will not admit this
     *         guest, which leaves the guest stopped.
     */
    std::pair<std::shared_ptr<RS_WorldRemoteHandle>, std::shared_ptr<RS_WorldCallback>> connect(
        const std::string &url,
        const std::string &username,
        const std::string &password,
        RFloat server_timeout_seconds
    );

    /**
     * @brief Leave the world, ending the exchange the client thread drives.
     */
    void disconnect();

    void free();

    /**
     * @brief Whether the world is still served to this guest.
     */
    [[nodiscard]] bool isConnected() const;
};

}  // namespace rise

#endif  // RS_WORLD_GUEST_H
