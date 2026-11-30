// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RISE_ORIGIN_H
#define RISE_ORIGIN_H

#if defined(__GNUC__) && (__GNUC__ < 11)
#error "Minimum GCC version required is 11"
#endif

#include <memory>
#include <utility>

#include "rise_origin/core/rs_world_callback.h"
#include "rise_origin/core/rs_world_handle.h"
#include "rise_origin/rsc/rsc_world.h"
#include "rise_origin/utils/memory/rs_device.h"
#include "rise_origin/utils/rs_def.h"

using namespace rise;

class RiseOriginImpl;

/**
 * @brief The RiseOrigin.
 *
 * Usage:
 * @code
 *   rise::rsc::RSC_World world;
 *   RiseOrigin r;
 *   auto handle = r.hello(world);
 *   // World is yours
 * @endcode
 */
class RiseOrigin {
   public:
    /**
     * @brief Construct a local RiseOrigin instance on the specified device.
     *
     * @param device Device identifiers used by this process.
     * @throws RS_InvalidArgumentException when the device does not exist.
     */
    explicit RiseOrigin(const RS_DeviceLocation &device = {RSE_DEVICE_TYPE_CPU, 0});

    /**
     * @brief Say hello to the world.
     *
     * @param world World characterization describing all entities, essences, resources,
     *              etc that should exist before time starts.
     * @return The world handle and the rebindable world callback the engine drives each step.
     * @note The engine is left free to say hello or connect again on any of exceptions.
     * @note A world the host cannot build or serve ends with a failed status and its reason rather
     *       than throwing, so a returned handle may already report the end.
     * @throws RS_InvalidCharacterizationException when the characterization does not hold up.
     * @throws RS_InvalidArgumentException when the log level is not one this engine knows.
     * @throws RS_ExecutionException when this engine already holds a world, and when another
     *         engine in this process already runs a world. A process runs one world at a time, so
     *         the world running must be stopped before this call is served.
     */
    std::pair<std::shared_ptr<RS_WorldHandle>, std::shared_ptr<RS_WorldCallback>> hello(
        const rsc::RSC_World &world
    );

    /**
     * @brief Connect to a world running on an already-launched remote instance.
     *
     * @param url Address of the remote instance hosting the world, as
     *            "rise_origin://address:port", or "rise_origin_tls://address:port" when the
     *            instance secures its endpoint.
     * @param username Client username.
     * @param password Client password.
     * @return The world handle and the rebindable world callback the engine drives each step.
     * @note The engine is left free to say hello or connect again on any of exceptions.
     * @throws RS_InvalidArgumentException when the url is neither form.
     * @throws RS_ExecutionException when this engine already holds a world.
     * @throws RS_CommunicationException when the world cannot be reached, when it will not admit
     *         this account, and when it runs a version this engine cannot talk to.
     */
    std::pair<std::shared_ptr<RS_WorldHandle>, std::shared_ptr<RS_WorldCallback>>
    connect(const std::string &url, const std::string &username, const std::string &password);

    /**
     * @brief End this engine's session and wait for it to finish.
     * @details A local world is ended and everything it held is freed; a connection is closed,
     * leaving the world it served running. Returns once nothing of the session is left running.
     */
    void stop();

   private:
    std::shared_ptr<RiseOriginImpl> _rise_impl = nullptr;
};

#endif  // RISE_ORIGIN_H
