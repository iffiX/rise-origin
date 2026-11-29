// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_ROUTE_H
#define RS_WORLD_ROUTE_H

#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "rise_origin/core/common/rs_world_module.h"
#include "rise_origin/utils/rs_def.h"

namespace rise {

class RS_WorldLocalServer;
class RS_WorldRemoteServer;

/**
 * @brief Where each controller's records go: the local server for the controllers the root user
 *        holds, a remote server for the controllers of a user on it. A controller in neither goes
 *        nowhere.
 * @details The supervisor builds it from the database and the admitted users and hands the whole
 * table to every worker whenever a controller or a user comes or goes. Every remote server is
 * listed, so a server whose users hold no controller is still stepped.
 */
struct RS_WorldRouteOfController {
    /// The local server, and the controllers that go to it.
    RS_WorldModuleWeakReference<RS_WorldLocalServer> local_server;
    std::unordered_set<std::string> local_controller_names;

    /// Every remote server, and for each remote controller the place of its server in that list.
    std::vector<RS_WorldModuleWeakReference<RS_WorldRemoteServer>> remote_servers;
    std::unordered_map<std::string, RIndex> remote_server_of_controller;
};

}  // namespace rise

#endif  // RS_WORLD_ROUTE_H
