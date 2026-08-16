// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_LOCAL_HANDLE_H
#define RS_WORLD_LOCAL_HANDLE_H

#include <memory>
#include <string>

#include "rise_origin/core/rs_world.h"
#include "rise_origin/core/rs_world_session.h"
#include "rise_origin/core/user/rs_world_user_database.h"

namespace rise {

/**
 * @brief The handle the host holds on its own world, acting as the local account.
 * @details It is the local counterpart of a remote server session: a session handle at full scope
 * that records what it makes against RS_WORLD_LOCAL_ACCOUNT, so the host holds what it made exactly
 * as a connected account does. The raw handle it wraps stays inside the engine.
 */
class RS_WorldLocalHandle : public RS_WorldSessionHandle {
   public:
    explicit RS_WorldLocalHandle(const std::shared_ptr<RS_World> &world);

    // Resource.
    RS_WorldTask addResource(const rsc::RSC_ResourceVariant &resource) override;
    RS_WorldTask removeResource(const std::string &name) override;

    // Essence.
    RS_WorldTask addEssence(const rsc::RSC_EssenceVariant &essence) override;
    RS_WorldTask removeEssence(const std::string &name) override;

    // Entity.
    RS_WorldTask addEntity(const rsc::RSC_EntityVariant &entity) override;
    RS_WorldTask removeEntity(const std::string &name) override;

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

   private:
    RS_WorldLocalHandle(
        const std::shared_ptr<RS_World> &world,
        const RS_WorldUserOwnership &ownership
    );

    /// The world whose database records what the host holds.
    std::shared_ptr<RS_World> _world;

    /**
     * @brief Puts a name in the local account's hands, refusing one another account holds.
     */
    void _takeOwnership(RSE_WorldUserObjectType type, const std::string &name);

    /**
     * @brief Takes a name out of the local account's hands.
     */
    void _dropOwnership(RSE_WorldUserObjectType type, const std::string &name);

    /**
     * @brief What the local account holds, read before the session base is seeded with it.
     */
    static RS_WorldUserOwnership _getOwnership(const std::shared_ptr<RS_World> &world);
};

}  // namespace rise

#endif  // RS_WORLD_LOCAL_HANDLE_H
