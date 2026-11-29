// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rise_origin/rise_origin.h"

#include <atomic>
#include <future>
#include <iostream>
#include <memory>
#include <utility>
#include <vector>

#include "core/common/rs_world_module.h"
#include "core/guest/rs_world_guest.h"
#include "core/handle/rs_world_local_handle.h"
#include "core/local/rs_world_local_server.h"
#include "core/remote/rs_world_remote_server.h"
#include "core/sentinel/rs_world_sentinel.h"
#include "core/service/rs_world_service_characterization_store.h"
#include "core/service/rs_world_service_id_generator.h"
#include "core/supervisor/rs_world_supervisor.h"
#include "core/worker/rs_world_worker.h"
#include "device/platform/rs_platform.h"
#include "rise_origin/rsc/rs_rsc_validator.h"
#include "rise_origin/rsc/rsc_world.h"
#include "rise_origin/utils/rs_conf.h"
#include "rise_origin/utils/rs_exception.h"
#include "rise_origin/utils/rs_logging.h"
#include "rise_origin/utils/string/rs_format.h"

using namespace std;
using namespace rise;
using namespace rise::rsc;
using namespace rise::device;

/// Atomic flag for limiting one world per process.
static std::atomic<bool> rs_is_world_live{false};

class RiseOriginImpl {
   public:
    RS_DeviceLocation local_device{};

    // One session at a time, local or remote, open from hello or connect until its cleanup ends.
    std::mutex session_mutex{};
    bool is_session_live = false;

    // Whether this engine holds the process's one world.
    bool is_world_held = false;

    // The engine spawns the modules of a local world and is the only one to hold them strongly;
    // they hold each other weakly. The services come first and go last.
    RS_WorldModuleReference<RS_WorldServiceIdGenerator> service_id_generator{};
    RS_WorldModuleReference<RS_WorldServiceCharacterizationStore> service_characterization_store{};
    RS_WorldModuleReference<RS_WorldSupervisor> supervisor{};
    RS_WorldModuleReference<RS_WorldSentinel> sentinel{};
    RS_WorldModuleReference<RS_WorldLocalServer> local_server{};
    RS_WorldModuleReference<RS_WorldRemoteServer> remote_server{};
    RS_WorldModuleReference<RS_WorldWorker> worker{};
    std::shared_ptr<RS_MemoryProvider> host_provider{};
    std::shared_ptr<RS_WorldGuest> guest{};
    std::thread free_thread{};

    std::shared_ptr<RS_WorldHandle> world_handle{};

    RiseOriginImpl() = default;

    explicit RiseOriginImpl(const RS_DeviceLocation &device) : local_device(device) {}

    ~RiseOriginImpl() {
        // Stopping ends a local world, so a caller who let the engine go while its world still ran
        // is told what became of it. A connected world is left running, since it outlives this
        // process by design and only the connection to it closes.
        if (worker && world_handle && !world_handle->isEnd()) {
            if (auto logger = logging::get("root")) {
                logger->warn(
                    "RiseOrigin destroyed while world '{}' was still running, so it was ended "
                    "early. Keep the RiseOrigin instance alive until its world ends; avoid using "
                    "it as a temporary like RiseOrigin(\"cpu\").hello(world).",
                    world_handle->name()
                );
                logger->flush();
            }
        }
        stop();
    }

    [[nodiscard]] std::pair<std::shared_ptr<RS_WorldHandle>, std::shared_ptr<RS_WorldCallback>>
    hello(RSC_World &&world) {
        auto log_level = parseLogLevel(world.simulation->runtime.log_level);

        {
            std::lock_guard lock(session_mutex);
            if (is_session_live) {
                RS_THROW(RS_ExecutionException(
                    "A world is already running on this engine instance, stop it before saying "
                    "hello again"
                ));
            }
            is_session_live = true;
        }

        if (rs_is_world_live.exchange(true)) {
            _endSession();
            RS_THROW(RS_ExecutionException(
                "A world is already running in this process, stop it before saying hello again"
            ));
        }
        {
            std::lock_guard lock(session_mutex);
            is_world_held = true;
        }

        if (!logging::get("root")) {
            auto logger = std::make_shared<logging::logger>("root");
            register_logger(logger);
            logger->sinks().emplace_back(make_shared<logging::sinks::stdout_color_sink_mt>());
        }
        logging::get("root")->set_level(log_level);
        _logLocalGreeting(logging::get("root"), world, local_device);

        // A world that never started holds the session no longer, so the next hello or connect on
        // this engine is served rather than refused for one that failed.
        try {
            auto [handle, callback] = _buildWorld(std::move(world));
            world_handle = handle;
            _startFreeThread();
            return {handle, callback};
        } catch (...) {
            _freeWorld();
            _endSession();
            throw;
        }
    }

    [[nodiscard]] std::pair<std::shared_ptr<RS_WorldHandle>, std::shared_ptr<RS_WorldCallback>>
    connect(const std::string &url, const std::string &username, const std::string &password) {
        if (!logging::get("root")) {
            auto logger = std::make_shared<logging::logger>("root");
            register_logger(logger);
            logger->sinks().emplace_back(make_shared<logging::sinks::stdout_color_sink_mt>());
        }

        {
            std::lock_guard lock(session_mutex);
            if (is_session_live) {
                RS_THROW(RS_ExecutionException(
                    "A world is already running on this engine instance, stop it before connecting "
                    "again"
                ));
            }
            is_session_live = true;
        }

        // A connection that was never made holds the session no longer, so the next hello or
        // connect on this engine is served rather than refused for one that failed.
        try {
            guest = make_shared<RS_WorldGuest>();
            guest->init();

            auto [handle, callback] = guest->connect(url, username, password);

            world_handle = handle;
            _logRemoteGreeting(
                logging::get("root"), handle->name(), username, guest->client->getSessionId(), url
            );

            _startFreeThread();

            return {handle, callback};
        } catch (...) {
            if (guest) guest->free();
            guest.reset();
            _endSession();
            throw;
        }
    }

    void stop() {
        if (supervisor) {
            supervisor->terminateWorld(RSE_WORLD_END_TERMINATED, "stopped by the engine");
        }
        if (guest) guest->disconnect();

        // The cleanup thread waits for the session to end, so joining it here is what makes
        // stopping synchronous: on return the world has ended and everything it held is freed.
        if (free_thread.joinable()) free_thread.join();

        guest.reset();
        world_handle.reset();
    }

    /**
     * @brief Spawn the modules of a local world in order: the supervisor with the world to load,
     *        the sentinel, the servers, then the worker. The worker registers and is loaded.
     * @return The local user's handle and the callback the engine drives each control step.
     * @throws RS_InvalidCharacterizationException when the characterization does not hold up.
     */
    std::pair<std::shared_ptr<RS_WorldHandle>, std::shared_ptr<RS_WorldCallback>> _buildWorld(
        RSC_World &&world_rsc
    ) {
        RS_RSCValidator validator;
        validator.validate(world_rsc);

        const RSC_Simulation &sim_rsc = *world_rsc.simulation;
        RS_WorldWorkerConfig config;
        config.name = world_rsc.name;
        config.simulation = sim_rsc;

        service_id_generator = RS_WorldModuleReference(make_shared<RS_WorldServiceIdGenerator>());
        service_id_generator->init();
        service_id_generator->start();

        service_characterization_store =
            RS_WorldModuleReference(make_shared<RS_WorldServiceCharacterizationStore>());
        service_characterization_store->init();
        service_characterization_store->start();

        supervisor = RS_WorldModuleReference(make_shared<RS_WorldSupervisor>());
        sim_rsc.user.authentication.visit([this](const auto &auth) { supervisor->init(auth); });
        supervisor->start(
            RS_WorldModuleWeakReference(service_id_generator),
            RS_WorldModuleWeakReference(service_characterization_store)
        );
        supervisor->loadWorld(world_rsc);

        sentinel = RS_WorldModuleReference(make_shared<RS_WorldSentinel>());
        sentinel->init();
        sentinel->start(RS_WorldModuleWeakReference(supervisor));

        local_server = RS_WorldModuleReference(make_shared<RS_WorldLocalServer>());
        local_server->init(world_rsc.name);
        local_server->start(RS_WorldModuleWeakReference(supervisor));

        if (sim_rsc.remote.is_enabled) {
            host_provider = getMemoryProvider({RSE_DEVICE_TYPE_CPU, 0});
            remote_server = RS_WorldModuleReference(make_shared<RS_WorldRemoteServer>());
            remote_server->init(sim_rsc.remote, host_provider.get());
            remote_server->start(RS_WorldModuleWeakReference(supervisor));
        }

        worker = RS_WorldModuleReference(make_shared<RS_WorldWorker>());
        worker->init(RS_WORLD_LOCAL_WORKER, local_device, config);
        worker->start(
            RS_WorldModuleWeakReference(supervisor), RS_WorldModuleWeakReference(sentinel)
        );
        return {local_server->getHandle(), local_server->getCallback()};
    }

    /**
     * @brief End the modules of a local world in the reverse of the order they started, and let
     *        them go.
     */
    void _freeWorld() {
        if (worker) {
            worker->stop();
            worker->free();
        }
        if (remote_server) {
            remote_server->stop();
            remote_server->free();
        }
        if (local_server) {
            local_server->stop();
            local_server->free();
        }
        if (sentinel) {
            sentinel->stop();
            sentinel->free();
        }
        if (supervisor) {
            supervisor->stop();
            supervisor->free();
        }
        if (service_characterization_store) {
            service_characterization_store->stop();
            service_characterization_store->free();
        }
        if (service_id_generator) {
            service_id_generator->stop();
            service_id_generator->free();
        }
        worker.reset();
        remote_server.reset();
        local_server.reset();
        sentinel.reset();
        supervisor.reset();
        service_characterization_store.reset();
        service_id_generator.reset();
        host_provider.reset();
    }

    /**
     * @brief Free the session as soon as its world or connection stops.
     * @details It buys an early release, since stop and the destructor both join this thread.
     */
    void _startFreeThread() {
        // A session that ended on its own left its thread finished but unjoined.
        if (free_thread.joinable()) free_thread.join();
        free_thread = std::thread([this]() {
            if (worker) {
                // The world's own thread ends the world; waiting on it is what makes this a free
                // and not a stop.
                world_handle->waitForEnd();
                _freeWorld();
            }
            if (guest) guest->free();
            logging::get("root")->debug("World session freed");
            _endSession();
        });
    }

    /**
     * @brief Give up the session, so the next hello or connect is served.
     */
    void _endSession() {
        std::lock_guard lock(session_mutex);
        if (is_world_held) {
            is_world_held = false;
            rs_is_world_live = false;
        }
        is_session_live = false;
    }

    static void _logLocalGreeting(
        const std::shared_ptr<logging::logger> &logger,
        const RSC_World &world,
        const RS_DeviceLocation &device
    ) {
        if (!logger) return;

        const std::string blue = "\033[38;5;75m";
        const std::string bold = "\033[1;97m";
        const std::string dim = "\033[38;5;244m";
        const std::string sign = "\033[1;96m";
        const std::string reset = "\033[0m";

        const std::string device_name =
            std::string(device.type == RSE_DEVICE_TYPE_CUDA ? "cuda" : "cpu") + ":" +
            std::to_string(static_cast<long long>(device.id));
        const std::string world_name = world.name.empty() ? std::string("world") : world.name;

        const std::vector<std::string> banner = {
            "",
            blue + "      ____" + reset,
            blue + "     /   /|" + reset + "    " + dim + "welcome to " + reset + bold +
                "rise-origin" + reset + dim + "  v" RS_ENGINE_VERSION + reset,
            blue + "    /___/ |" + reset + "    " + dim + "device" + reset + " : " + device_name,
            blue + "    |   | /" + reset + "    " + dim + "world " + reset + " : " + world_name,
            blue + "    |___|/ " + reset + "    " + sign + ">>> hello(\"" + world_name + "\")" +
                reset,
            "",
        };

        const auto previous_level = logger->level();
        logger->set_pattern("%v");
        logger->set_level(logging::level::info);
        for (const auto &line : banner) logger->info(line);
        logger->set_level(previous_level);
        logger->set_pattern("%+");
    }

    static void _logRemoteGreeting(
        const std::shared_ptr<logging::logger> &logger,
        const std::string &world_name,
        const std::string &user_name,
        RBigIndex session_id,
        const std::string &url
    ) {
        if (!logger) return;

        const std::string blue = "\033[38;5;75m";
        const std::string bold = "\033[1;97m";
        const std::string dim = "\033[38;5;244m";
        const std::string sign = "\033[1;96m";
        const std::string reset = "\033[0m";

        const std::vector<std::string> banner = {
            "",
            blue + "      ____" + reset,
            blue + "     /   /|" + reset + "    " + dim + "welcome to " + reset + bold +
                "rise-origin" + reset + dim + "  v" RS_ENGINE_VERSION + reset,
            blue + "    /___/ |" + reset + "    " + dim + "world " + reset + " : " + world_name,
            blue + "    |   | /" + reset + "    " + dim + "guest " + reset + " : " + user_name +
                dim + " (session " + std::to_string(static_cast<long long>(session_id)) + ")" +
                reset,
            blue + "    |___|/ " + reset + "    " + sign + ">>> connect(\"" + url + "\")" + reset,
            "",
        };

        const auto previous_level = logger->level();
        logger->set_pattern("%v");
        logger->set_level(logging::level::info);
        for (const auto &line : banner) logger->info(line);
        logger->set_level(previous_level);
        logger->set_pattern("%+");
    }

    static logging::level::level_enum parseLogLevel(const string &log_level_str) {
        if (log_level_str == "err") return logging::level::err;
        if (log_level_str == "warn") return logging::level::warn;
        if (log_level_str == "info") return logging::level::info;
        if (log_level_str == "debug") return logging::level::debug;
        if (log_level_str == "trace") return logging::level::trace;
        RS_THROW(RS_InvalidArgumentException(
            "Unknown log level type: {}, "
            "Supported are: err, warn, info, debug, trace",
            log_level_str
        ));
    }
};

RiseOrigin::RiseOrigin(const RS_DeviceLocation &device)
    : _rise_impl(make_shared<RiseOriginImpl>(device)) {}

std::pair<std::shared_ptr<RS_WorldHandle>, std::shared_ptr<RS_WorldCallback>> RiseOrigin::hello(
    const RSC_World &world
) {
    RSC_World local = world;
    return _rise_impl->hello(std::move(local));
}

std::pair<std::shared_ptr<RS_WorldHandle>, std::shared_ptr<RS_WorldCallback>> RiseOrigin::connect(
    const std::string &url,
    const std::string &username,
    const std::string &password
) {
    return _rise_impl->connect(url, username, password);
}

void RiseOrigin::stop() { _rise_impl->stop(); }
