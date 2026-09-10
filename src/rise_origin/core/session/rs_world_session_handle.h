// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_SESSION_HANDLE_H
#define RS_WORLD_SESSION_HANDLE_H

#include <memory>
#include <string>

#include "core/handle/rs_world_forward_handle.h"
#include "rise_origin/core/rs_world_session_access.h"

namespace rise {

class RS_WorldSession;

/**
 * @brief One component's handle on the world.
 * @details It passes every call down to the handle below it, refuses what falls outside the
 * component's scope, and reports every change to the session. It owns no table; the session
 * answers what the component owns.
 */
class RS_WorldSessionHandle : public RS_WorldForwardHandle {
   public:
    RS_WorldSessionHandle(
        RS_WorldSession *session,
        std::shared_ptr<RS_WorldHandle> raw,
        std::string component_name,
        RSE_WorldSessionScope scope
    );

    /**
     * @brief This handle's scope over the world.
     */
    [[nodiscard]] RSE_WorldSessionScope scope() const { return _scope; }

    // Root.
    RS_WorldCharacterizationNames getModifiableCharacterizationNames() override;
    RS_WorldCharacterizationNames getOwnedCharacterizationNames() override;
    RS_WorldTask removeWithDependents(const RS_WorldCharacterizationName &name) override;

    // Resource.
    RS_WorldTask addResource(const rsc::RSC_ResourceVariant &resource) override;
    RS_WorldTask removeResource(const std::string &name) override;

    // Essence.
    RS_WorldTask addEssence(const rsc::RSC_EssenceVariant &essence) override;
    RS_WorldTask
    updateEssence(const std::string &name, const rsc::RSC_EssenceVariant &essence) override;
    RS_WorldTask removeEssence(const std::string &name) override;

    // Entity.
    RS_WorldTask addEntity(const rsc::RSC_EntityVariant &entity) override;
    RS_WorldTask removeEntity(const std::string &name) override;
    RS_WorldTask freezeEntity(const std::string &name) override;
    RS_WorldTask unfreezeEntity(const std::string &name) override;

    // Record.
    RS_WorldTask addRecord(const rsc::RSC_RecordVariant &record) override;
    RS_WorldTask removeRecord(const std::string &name) override;

    // Signal.
    RS_WorldTask addSignal(const rsc::RSC_SignalVariant &signal) override;
    RS_WorldTask removeSignal(const std::string &name) override;

    // Recorder.
    RS_WorldTask addRecorder(const rsc::RSC_RecorderVariant &recorder) override;
    RS_WorldTask removeRecorder(const std::string &name) override;

    // Controller.
    RS_WorldTask addController(const rsc::RSC_ControllerVariant &controller) override;
    RS_WorldTask removeController(const std::string &name) override;

   protected:
    /// The session this handle reports every change to.
    RS_WorldSession *_session;

    /// The component this handle speaks for.
    std::string _component_name;

    /// The component's scope over the world.
    RSE_WorldSessionScope _scope;

    /**
     * @brief Returns the error when the name is outside this component's scope, empty when it is
     *        not.
     */
    std::string _getScopeError(RSE_WorldRSCType type, const std::string &name);
};

}  // namespace rise

#endif  // RS_WORLD_SESSION_HANDLE_H
