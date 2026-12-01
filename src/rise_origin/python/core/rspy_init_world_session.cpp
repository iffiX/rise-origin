// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "core/rspy_init_world_session.h"

void initRSPYWorldSession(nb::module_ &m) {
    nb::enum_<RSE_WorldSessionScope>(
        m,
        "RSE_WorldSessionScope",
        nb::is_arithmetic(),
        "Access scope a session grants to a component."
    )
        .value("RSE_WORLD_SESSION_SCOPE_OWNED", RSE_WORLD_SESSION_SCOPE_OWNED)
        .value("RSE_WORLD_SESSION_SCOPE_FULL", RSE_WORLD_SESSION_SCOPE_FULL)
        .export_values();

    nb::class_<RS_WorldSession>(
        m, "RS_WorldSession", "A session over a running world's handle and callback."
    )
        .def(
            nb::new_([](RSPY_WorldHandle &handle, RSPY_WorldCallback &callback) {
                // The session is destroyed with the GIL released. Its destructor waits for a
                // running step, and a step calls Python callbacks.
                return std::shared_ptr<RS_WorldSession>(
                    new RS_WorldSession(handle.handle, callback.callback),
                    [](RS_WorldSession *session) {
                        nb::gil_scoped_release release;
                        delete session;
                    }
                );
            }),
            nb::arg("handle"),
            nb::arg("callback"),
            R"doc(
            Build a session over a running world's handle and callback.
        )doc"
        )
        .def(
            "has_component",
            &RS_WorldSession::hasComponent,
            nb::arg("name"),
            nb::call_guard<nb::gil_scoped_release>(),
            R"doc(
            Whether a component is registered under the given name.
        )doc"
        )
        .def(
            "add_component",
            &RS_WorldSession::addComponent,
            nb::arg("component"),
            nb::arg("scope") = RSE_WORLD_SESSION_SCOPE_OWNED,
            nb::call_guard<nb::gil_scoped_release>(),
            R"doc(
            Attach a component under its own name, giving it its own scoped access. The scope
            decides the component's power over the world: OWNED is the default sandbox, FULL grants
            read and write over the whole world. Never call it from a step callback.

            Args:
                component: The component to attach.
                scope: The component's power over the world.

            Raises:
                RS_InvalidArgumentException: When the name is empty, begins with a digit, or
                    carries anything outside a-z, A-Z, 0-9 and _.
                RS_DuplicateException: When the name is the session's own or is already attached.
        )doc"
        )
        .def(
            "remove_component",
            &RS_WorldSession::removeComponent,
            nb::arg("name"),
            nb::call_guard<nb::gil_scoped_release>(),
            R"doc(
            Detach and remove the named component. The component gets no step after this returns.
            Never call it from a step callback.

            Args:
                name: The name the component was attached under.

            Raises:
                RS_NotFoundException: When no component is attached under the name.
        )doc"
        )
        .def(
            "get_core_component",
            &RS_WorldSession::getCoreComponent,
            R"doc(
            The Core component, which owns the initial world and carries the user callback.
        )doc"
        )
        .def(
            "run",
            &RS_WorldSession::run,
            nb::arg("is_blocking") = true,
            nb::call_guard<nb::gil_scoped_release>(),
            R"doc(
            When blocking, wait until the world ends and then detach all components; otherwise
            return at once and leave teardown to the destructor.
        )doc"
        );
}
