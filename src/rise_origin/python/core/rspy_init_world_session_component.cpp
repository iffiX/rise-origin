// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "core/rspy_init_world_session_component.h"

#include "common/rspy_python_function_holder.h"

void initRSPYWorldSessionComponent(nb::module_ &m) {
    /*****************************************************************
     * World session components
     *****************************************************************/

    nb::class_<RS_WorldSessionComponent>(
        m,
        "RS_WorldSessionComponent",
        "A session participant that manifests presence, pushes work each step, and tears down."
    );

    nb::class_<RS_WorldSessionComponentGeneric, RS_WorldSessionComponent>(
        m, "RS_WorldSessionComponentGeneric"
    )
        .def(
            nb::init<std::string>(),
            nb::arg("name"),
            R"doc(
            A component that runs a user callback over the controllers in its scope each step.
        )doc"
        )
        .def(
            "get_handle",
            [](RS_WorldSessionComponentGeneric &component) {
                return RSPY_WorldHandle(component.getHandle());
            },
            R"doc(
            This component's scoped world handle.
        )doc"
        )
        .def(
            "set_callback",
            [](RS_WorldSessionComponentGeneric &component, nb::callable py_callback) {
                // The callback fires from a pool thread, so the holder is read before the GIL is
                // taken and the interpreter drops it on its way out.
                auto holder = RSPY_PythonFunctionHolder::make(std::move(py_callback));
                component.setCallback([holder](
                                          RBigFloat time,
                                          std::vector<std::reference_wrapper<RS_WorldController>>
                                              controllers
                                      ) {
                    if (!holder->isCallable()) return;
                    nb::gil_scoped_acquire gil;
                    auto scope = std::make_shared<RSPY_WorldCallbackScope>();
                    nb::list controllers_list;
                    for (auto &controller : controllers) {
                        controllers_list.append(RSPY_WorldController(controller.get(), scope));
                    }
                    try {
                        holder->call(time, controllers_list);
                    } catch (const nb::python_error &error) {
                        nb::print(
                            ("Exception in session callback: " + std::string(error.what())).c_str()
                        );
                    }
                    scope->invalidate();
                });
            },
            nb::arg("callback"),
            R"doc(
            Set the per-step callback, invoked as callback(time, controllers).
        )doc"
        );

    nb::class_<RS_WorldSessionComponentCamera, RS_WorldSessionComponent>(
        m, "RS_WorldSessionComponentCamera"
    )
        .def(
            nb::new_([](std::string name,
                        nb::object callback,
                        RVec3rf position,
                        RVec3rf focus,
                        RSize width,
                        RSize height,
                        RSize samples_per_pixel,
                        RSize max_depth,
                        RFloat field_of_view,
                        RFloat defocus_angle,
                        RFloat focus_distance,
                        RFloat min_distance,
                        RFloat max_distance,
                        RFloat zoom_factor,
                        bool is_remote) {
                RS_WorldSessionComponentCamera::Callback cpp_callback;
                if (!callback.is_none()) {
                    auto holder = RSPY_PythonFunctionHolder::make(std::move(callback));
                    cpp_callback = [holder](RBigFloat time) {
                        if (!holder->isCallable()) return;
                        nb::gil_scoped_acquire gil;
                        try {
                            holder->call(time);
                        } catch (const nb::python_error &error) {
                            nb::print(("Exception in camera callback: " + std::string(error.what()))
                                          .c_str());
                        }
                    };
                }
                return std::make_shared<RS_WorldSessionComponentCamera>(
                    std::move(name),
                    std::move(cpp_callback),
                    position,
                    focus,
                    width,
                    height,
                    samples_per_pixel,
                    max_depth,
                    field_of_view,
                    defocus_angle,
                    focus_distance,
                    min_distance,
                    max_distance,
                    zoom_factor,
                    is_remote
                );
            }),
            nb::arg("name"),
            nb::arg("callback") = nb::none(),
            nb::arg("position") = RVec3rf(0.0, 0.0, 0.4),
            nb::arg("focus") = RVec3rf(0.0, 0.0, 0.15),
            nb::arg("width") = 1280,
            nb::arg("height") = 720,
            nb::arg("samples_per_pixel") = 4,
            nb::arg("max_depth") = 3,
            nb::arg("field_of_view") = 60.0,
            nb::arg("defocus_angle") = 0.0,
            nb::arg("focus_distance") = 1.0,
            nb::arg("min_distance") = 0.05,
            nb::arg("max_distance") = RS_MAX_FLOAT,
            nb::arg("zoom_factor") = 0.95,
            nb::arg("is_remote") = false,
            R"doc(
            Orbit-camera component: injects one free perspective camera and drives its pose.
        )doc"
        )
        .def(
            "move",
            &RS_WorldSessionComponentCamera::move,
            nb::arg("orbit_pitch"),
            nb::arg("orbit_yaw"),
            nb::arg("pan_x"),
            nb::arg("pan_y"),
            nb::arg("zoom"),
            R"doc(
            Accumulate a mouse gesture; applied on the next control step.
        )doc"
        )
        .def(
            "frame",
            [](const RS_WorldSessionComponentCamera &camera) -> nb::object {
                RSize width = 0;
                RSize height = 0;
                std::shared_ptr<const RColor3b[]> rgb = camera.frame(width, height);
                if (!rgb || width == 0 || height == 0) return nb::none();
                size_t element_num = static_cast<size_t>(height) * width * 3;
                auto *buffer = new uint8_t[element_num];
                std::memcpy(buffer, rgb.get(), element_num);
                nb::capsule owner(buffer, [](void *pointer) noexcept {
                    delete[] static_cast<uint8_t *>(pointer);
                });
                return nb::cast(
                    nb::ndarray<nb::numpy, uint8_t, nb::ndim<3>>(
                        buffer,
                        {static_cast<size_t>(height), static_cast<size_t>(width), size_t(3)},
                        owner
                    )
                );
            },
            R"doc(
            The latest RGB frame as a copied (height, width, 3) uint8 array, or None if empty.
        )doc"
        );

#ifdef RISE_ORIGIN_BUILD_CORE_WITH_VR
    nb::class_<RS_WorldSessionComponentVR, RS_WorldSessionComponent>(
        m, "RS_WorldSessionComponentVR"
    )
        .def(
            nb::new_([](std::string name,
                        RVec3rf position,
                        RVec3rf focus,
                        RSize samples_per_pixel,
                        RSize max_depth,
                        RFloat near_depth,
                        RFloat far_depth,
                        RFloat move_speed,
                        RFloat fly_speed,
                        RFloat turn_speed,
                        RFloat stick_dead_zone,
                        RFloat boost,
                        RFloat hud_follow_tau,
                        bool is_remote) {
                return std::make_shared<RS_WorldSessionComponentVR>(
                    std::move(name),
                    position,
                    focus,
                    samples_per_pixel,
                    max_depth,
                    near_depth,
                    far_depth,
                    move_speed,
                    fly_speed,
                    turn_speed,
                    stick_dead_zone,
                    boost,
                    hud_follow_tau,
                    is_remote
                );
            }),
            nb::arg("name"),
            nb::arg("position") = RVec3rf(0.0, 0.0, 0.0),
            nb::arg("focus") = RVec3rf(1.0, 0.0, 0.0),
            nb::arg("samples_per_pixel") = 1,
            nb::arg("max_depth") = 3,
            nb::arg("near_depth") = 0.05,
            nb::arg("far_depth") = 100.0,
            nb::arg("move_speed") = 2.0,
            nb::arg("fly_speed") = 1.5,
            nb::arg("turn_speed") = 90.0,
            nb::arg("stick_dead_zone") = 0.2,
            nb::arg("boost") = 3.0,
            nb::arg("hud_follow_tau") = 0.25,
            nb::arg("is_remote") = false,
            R"doc(
            Stereo VR component: injects one stereo camera and presents it to an OpenXR headset.
            The wearer starts standing at position with their room's forward turned toward focus.
        )doc"
        )
        .def(
            "setPushForce",
            &RS_WorldSessionComponentVR::setPushForce,
            nb::arg("push_force"),
            R"doc(
            Set the newtons applied along the aim ray at a full trigger pull.
        )doc"
        );
#endif  // RISE_ORIGIN_BUILD_CORE_WITH_VR

#ifdef RISE_ORIGIN_BUILD_CORE_WITH_MCP
    nb::class_<RS_WorldSessionComponentMCP, RS_WorldSessionComponent>(
        m, "RS_WorldSessionComponentMCP"
    )
        .def(
            nb::new_([](std::string name,
                        std::string host,
                        int port,
                        std::string token,
                        bool is_python_exec_enabled) {
                return std::make_shared<RS_WorldSessionComponentMCP>(
                    std::move(name), std::move(host), port, std::move(token), is_python_exec_enabled
                );
            }),
            nb::arg("name"),
            nb::arg("host") = "127.0.0.1",
            nb::arg("port") = 8765,
            nb::arg("token") = "",
            nb::arg("is_python_exec_enabled") = false,
            R"doc(
            MCP server component: hosts a Model Context Protocol server so an AI client can read,
            change, see, and be embodied in the world.
        )doc"
        )
        .def(
            "register_tool",
            [](RS_WorldSessionComponentMCP &component,
               std::string name,
               std::string description,
               std::string input_schema,
               nb::object handler) {
                auto holder = RSPY_PythonFunctionHolder::make(std::move(handler));
                RS_MCPToolHandler cpp_handler = [holder](
                                                    std::shared_ptr<RS_WorldSessionHandle> handle,
                                                    std::string arguments
                                                ) -> std::string {
                    if (!holder->isCallable()) return {};
                    nb::gil_scoped_acquire gil;
                    try {
                        nb::object result =
                            holder->call(RSPY_WorldHandle(std::move(handle)), std::move(arguments));
                        return nb::cast<std::string>(result);
                    } catch (const nb::python_error &error) {
                        throw std::runtime_error(error.what());
                    }
                };
                component.registerTool(
                    std::move(name),
                    std::move(description),
                    std::move(input_schema),
                    std::move(cpp_handler)
                );
            },
            nb::arg("name"),
            nb::arg("description"),
            nb::arg("input_schema"),
            nb::arg("handler"),
            R"doc(
            Register a Python authored tool served next to the built in ones. The handler takes the
            full world handle and the arguments json string, and returns the result json string.
        )doc"
        )
        .def(
            "unregister_tool",
            &RS_WorldSessionComponentMCP::unregisterTool,
            nb::arg("name"),
            R"doc(
            Remove a registered tool by name.
        )doc"
        )
        .def(
            "list_registered_tools",
            &RS_WorldSessionComponentMCP::getRegisteredToolNames,
            R"doc(
            Get the names of every registered tool.
        )doc"
        );
#endif  // RISE_ORIGIN_BUILD_CORE_WITH_MCP
}
