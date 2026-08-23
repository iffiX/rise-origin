// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rise_origin/core/rs_world_session_access.h"

#include <utility>

#include "rise_origin/core/rs_world_session.h"
#include "rise_origin/utils/rs_exception.h"

namespace rise {

RS_WorldSessionAccess::RS_WorldSessionAccess(
    RS_WorldSession *session,
    std::shared_ptr<RS_WorldHandle> handle,
    std::string component_name,
    RSE_WorldSessionScope scope,
    std::vector<RS_WorldController> &controllers,
    RS_WorldSessionMessageBroker &broker
)
    : _session(session),
      _handle(std::move(handle)),
      _component_name(std::move(component_name)),
      _scope(scope),
      _controllers(controllers),
      _broker(broker) {}

std::vector<std::reference_wrapper<RS_WorldController>> RS_WorldSessionAccess::controllers() {
    std::vector<std::reference_wrapper<RS_WorldController>> mine;
    for (auto &controller : _controllers.get()) {
        if (_hasController(controller.name)) mine.emplace_back(controller);
    }
    return mine;
}

RS_WorldController &RS_WorldSessionAccess::controller(const std::string &name) {
    if (!_hasController(name)) {
        RS_THROW(
            RS_InvalidAccessException("controller '{}' is outside this component's scope", name)
        );
    }
    for (auto &controller : _controllers.get()) {
        if (controller.name == name) return controller;
    }
    RS_THROW(RS_InvalidAccessException(
        "controller '{}' is in this component's scope but absent from the current step", name
    ));
}

bool RS_WorldSessionAccess::_hasController(const std::string &name) const {
    if (_scope == RSE_WORLD_SESSION_SCOPE_FULL) return true;
    return _session->_findOwner(RSE_WORLD_SESSION_RSC_CONTROLLER, name) == _component_name;
}

}  // namespace rise
