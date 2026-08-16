// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <map>
#include <mutex>
#include <queue>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "common/rspy_common.h"
#include "common/rspy_python_function_holder.h"
#include "core/rspy_init_world_callback.h"
#include "core/rspy_init_world_controller.h"
#include "core/rspy_init_world_def.h"
#include "core/rspy_init_world_handle.h"
#include "core/rspy_init_world_record.h"
#include "core/rspy_init_world_session.h"
#include "core/rspy_init_world_session_component.h"
#include "core/rspy_init_world_signal.h"
#include "rsc/rspy_init_controller.h"
#include "rsc/rspy_init_entity.h"
#include "rsc/rspy_init_essence.h"
#include "rsc/rspy_init_record.h"
#include "rsc/rspy_init_recorder.h"
#include "rsc/rspy_init_resource.h"
#include "rsc/rspy_init_rsc_base.h"
#include "rsc/rspy_init_rsc_file.h"
#include "rsc/rspy_init_signal.h"
#include "rsc/rspy_init_simulation.h"
#include "rsc/rspy_init_world.h"
#include "utils/rspy_init_def.h"
#include "utils/rspy_init_device.h"
#include "utils/rspy_init_exception.h"
#include "utils/rspy_init_math.h"
#include "utils/rspy_init_version.h"

class RSPY_RiseOrigin {
   public:
    explicit RSPY_RiseOrigin(const RSPY_DeviceLocation &device = {RSE_DEVICE_TYPE_CPU, 0})
        : _rise_origin(device.loc) {
        _cleanup_thread = std::make_unique<std::thread>(&RSPY_RiseOrigin::_cleanupThreadFunc, this);
        _registerInstance();
    }

    explicit RSPY_RiseOrigin(const std::string &device_str = "") {
        if (device_str.empty()) {
            print("Warning: Default to execute with local CPU\n");
            _rise_origin = RiseOrigin(RS_DeviceLocation{RSE_DEVICE_TYPE_CPU, 0});
        } else {
            _rise_origin = RiseOrigin(RSPY_DeviceLocation(device_str).loc);
        }

        _cleanup_thread = std::make_unique<std::thread>(&RSPY_RiseOrigin::_cleanupThreadFunc, this);
        _registerInstance();
    }

    ~RSPY_RiseOrigin() {
        {
            std::lock_guard lock(_getInstancesMutex());
            _getInstances().erase(this);
        }
        // Being destroyed with a world still running usually means the instance was used as a
        // temporary, so warn before stopping it, which explicit stopping never has to.
        {
            std::lock_guard sim_lock(_simulation_mutex);
            for (auto &[_, handle] : _job_handles) {
                if (handle->isEnd()) continue;
                print(
                    "Warning: RiseOrigin destroyed while world '{}' is still running. Keep the "
                    "RiseOrigin instance alive until its world ends; avoid using it as a temporary "
                    "like rs.RiseOrigin(\"cpu\").hello(world).\n",
                    handle->name()
                );
                std::fflush(stdout);
            }
        }
        stop();

        {
            std::lock_guard lock(_cleanup_mutex);
            _is_stopping = true;
        }
        _cleanup_cv.notify_one();

        // The clean-up thread reaches into this instance, so it is joined before the instance goes,
        // and the gil is released so it can take it while this waits.
        nb::gil_scoped_release release;
        if (_cleanup_thread && _cleanup_thread->joinable()) {
            _cleanup_thread->join();
        }
    }

    std::pair<RSPY_WorldHandle, RSPY_WorldCallback> hello(const rsc::RSC_World &world) {
        std::lock_guard lock(_simulation_mutex);

        size_t current_job_idx = _job_counter++;

        auto [handle, callback] = _rise_origin.hello(world);

        _job_handles[current_job_idx] = handle;

        _cleanup_queue.push(current_job_idx);
        _cleanup_cv.notify_one();

        return {RSPY_WorldHandle(handle), RSPY_WorldCallback(callback)};
    }

    std::pair<RSPY_WorldHandle, RSPY_WorldCallback> connect(
        const std::string &url,
        const std::string &username,
        const std::string &password,
        RFloat server_timeout_seconds
    ) {
        // A connected world is not this process's to reap, so it joins no clean-up queue. Waiting
        // for it to end would outlive the connection rather than the world.
        auto [handle, callback] =
            _rise_origin.connect(url, username, password, server_timeout_seconds);
        return {RSPY_WorldHandle(handle), RSPY_WorldCallback(callback)};
    }

    void stop() {
        // release the gil to make sure the engine's own threads can work properly
        nb::gil_scoped_release release;
        _rise_origin.stop();
    }

    /**
     * @brief Stop every live engine, registered with atexit once when the module is made.
     * @details Python kills a thread that takes the GIL once it starts finishing, and the engine's
     * own threads take it to release the RSC objects Python owns. atexit runs while the interpreter
     * is still whole, so every engine is stopped here rather than in a destructor the interpreter
     * runs on its way out.
     */
    static void stopAll() {
        std::unordered_set<RSPY_RiseOrigin *> instances;
        {
            std::lock_guard lock(_getInstancesMutex());
            instances = _getInstances();
        }
        for (RSPY_RiseOrigin *instance : instances) instance->stop();
    }

   private:
    RiseOrigin _rise_origin;
    std::mutex _simulation_mutex;
    std::map<size_t, std::shared_ptr<RS_WorldHandle>> _job_handles;
    std::atomic<size_t> _job_counter{0};
    std::unique_ptr<std::thread> _cleanup_thread;
    std::mutex _cleanup_mutex;
    std::condition_variable _cleanup_cv;
    std::queue<size_t> _cleanup_queue;
    bool _is_stopping = false;

    /// Every live engine, stopped from here on the interpreter's way out.
    static std::unordered_set<RSPY_RiseOrigin *> &_getInstances() {
        static std::unordered_set<RSPY_RiseOrigin *> instances;
        return instances;
    }

    /// Guards the live engines.
    static std::mutex &_getInstancesMutex() {
        static std::mutex mutex;
        return mutex;
    }

    /// Take a place among the live engines.
    void _registerInstance() {
        std::lock_guard lock(_getInstancesMutex());
        _getInstances().insert(this);
    }

    void _cleanupThreadFunc() {
        while (true) {
            size_t job_idx;
            {
                std::unique_lock lock(_cleanup_mutex);

                if (_is_stopping && _cleanup_queue.empty()) {
                    std::lock_guard sim_lock(_simulation_mutex);
                    if (_job_handles.empty()) {
                        break;
                    }
                }

                if (_cleanup_queue.empty()) {
                    _cleanup_cv.wait_for(lock, std::chrono::milliseconds(100), [this]() {
                        return _is_stopping || !_cleanup_queue.empty();
                    });
                    continue;
                }

                job_idx = _cleanup_queue.front();
                _cleanup_queue.pop();
            }

            std::shared_ptr<RS_WorldHandle> handle;
            {
                std::lock_guard sim_lock(_simulation_mutex);
                handle = _job_handles.at(job_idx);
            }

            handle->waitForEnd();

            // The gil is taken before the mutex, since every call coming from Python already holds
            // the gil when it asks for the mutex, and taking them the other way round will deadlock.
            {
                nb::gil_scoped_acquire gil;
                std::lock_guard sim_lock(_simulation_mutex);
                _job_handles.erase(job_idx);
            }
        }
    }
};

NB_MODULE(_core, m) {
    // A Python function held by the engine outlives the collector, so the interpreter is asked to
    // drop every one of them on its way out.
    nb::module_::import_("atexit").attr("register")(nb::cpp_function([]() {
        RSPY_RiseOrigin::stopAll();
        RSPY_PythonFunctionHolder::dropAll();
    }));

    initRSPYCommon(m);
    initRSPYException(m);
    initRSPYDef(m);
    initRSPYDevice(m);
    initRSPYMath(m);
    initRSPYVersion(m);

    initRSPYRSCBase(m);
    initRSPYRSCFile(m);
    initRSPYSimulation(m);
    initRSPYResource(m);
    initRSPYEssence(m);
    initRSPYEntity(m);
    initRSPYRecord(m);
    initRSPYSignal(m);
    initRSPYRecorder(m);
    initRSPYController(m);
    initRSPYWorld(m);

    initRSPYWorldDef(m);
    initRSPYWorldRecord(m);
    initRSPYWorldSignal(m);
    initRSPYWorldController(m);
    initRSPYWorldHandle(m);
    initRSPYWorldCallback(m);
    initRSPYWorldSessionComponent(m);
    initRSPYWorldSession(m);

    nb::class_<RSPY_RiseOrigin>(
        m,
        "RiseOrigin",
        R"doc(
        The RiseOrigin.

        Usage::

            world = RSC_World()
            r = RiseOrigin()
            handle, callback = r.hello(world)
            # World is yours
    )doc"
    )
        .def(
            nb::init<const RSPY_DeviceLocation &>(),
            nb::arg("device") = RSPY_DeviceLocation(),
            R"doc(
            Construct a local RiseOrigin instance on the specified device.

            Args:
                device: Device identifiers used by this process.
        )doc"
        )
        .def(
            nb::init<const std::string &>(),
            nb::arg("device_str") = "",
            R"doc(
            Construct a local RiseOrigin instance from a device string.

            Args:
                device_str: Device string, such as "cpu" or "cuda:0". Defaults to the
                            local CPU when empty.
        )doc"
        )
        .def(
            "hello",
            &RSPY_RiseOrigin::hello,
            nb::arg("world"),
            R"doc(
            Say hello to the world.

            Args:
                world: World characterization describing all entities, essences, resources,
                       etc that should exist before time starts.

            Returns:
                A tuple of the world handle and the rebindable world callback.

            Raises:
                RS_InvalidArgumentException: When the log level is not one this engine knows.

            Note:
                A world the host cannot build or serve ends with a failed status and its reason
                rather than throwing, so a returned handle may already report the end. The engine
                is left free to say hello or connect again on any of exceptions.
        )doc"
        )
        .def(
            "connect",
            &RSPY_RiseOrigin::connect,
            nb::arg("url"),
            nb::arg("username"),
            nb::arg("password"),
            nb::arg("server_timeout_seconds") = 10.0,
            nb::call_guard<nb::gil_scoped_release>(),
            R"doc(
            Connect to a world running on an already launched remote instance.

            Args:
                url: Address of the remote instance hosting the world, as
                     "rise_origin://address:port", or "rise_origin_tls://address:port" when the
                     instance secures its endpoint.
                username: Client username.
                password: Client password.
                server_timeout_seconds: Server timeout in seconds.

            Returns:
                A tuple of the world handle and the rebindable world callback.

            Raises:
                RS_InvalidArgumentException: When the url is neither form.
                RS_CommunicationException: When the world cannot be reached, when it will not admit
                    this account, and when it runs a version this engine cannot talk to.

            Note:
                The engine is left free to say hello or connect again on any of exceptions.
        )doc"
        )
        .def(
            "stop",
            &RSPY_RiseOrigin::stop,
            R"doc(
            End this engine's session and wait for it to finish. A local world is ended and
            everything it held is freed; a connection is closed, leaving the world it served
            running. Returns once nothing of the session is left running.
        )doc"
        );
}
