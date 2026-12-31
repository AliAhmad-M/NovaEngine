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

        /**
         * @brief Captures live exposed field values from every active behavior into
         *        BehaviorScript::serializedFields (used before hot reload).
         */
        void CaptureAllFields();

        /**
         * @brief Destroys every live behavior instance (calling OnDestroy if started)
         *        without removing the BehaviorScript component. Must be called before
         *        unloading the GameScripts DLL.
         */
        void DestroyAllInstances();

        /**
         * @brief Instantiates behaviors for all entities with a BehaviorScript component
         *        that currently have no instance, binding entity/ECS references.
         */
        void InstantiateAllBehaviors();

        /**
         * @brief Instantiates a single entity's behavior if its name is registered.
         * @param e Entity with a BehaviorScript component.
         * @return True if an instance is live after the call.
         */
        bool InstantiateBehavior(EntityID e);

    private:
        ECS* m_ecsRef;
    };
}