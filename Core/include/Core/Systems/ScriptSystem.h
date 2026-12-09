#pragma once
#include <Core/ECS/ISystem.h>
#include <Core/ECS/ECS.h>

namespace Nova
{
    /**
     * @brief Updates and manages lifecycle callbacks for behavior script components.
     */
    struct ScriptSystem : public ISystem
    {
        /**
         * @brief Constructs the script system and resolves required services.
         */
        ScriptSystem();

        /**
         * @brief Updates all active behavior scripts.
         * @param dt Time elapsed since the previous update in seconds.
         */
        void Update(float dt)            override;
        /**
         * @brief Initializes a behavior instance when an entity enters the system.
         * @param e Entity that was added.
         */

        void OnEntityAdded(EntityID e)   override;

        /**
         * @brief Destroys a behavior instance when an entity leaves the system.
         * @param e Entity that was removed.
         */
        void OnEntityRemoved(EntityID e) override;

        /**
         * @brief Destroys all active behavior instances when entities are cleared.
         */
        void OnAllEntitiesRemoved()      override;

    private:
        ECS* m_ecsRef;
    };
}