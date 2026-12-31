#pragma once
#include <box2d/box2d.h>
#include <algorithm>
#include <vector>
#include <Core/ECS/ECS.h>
#include <Core/Components/Transform2D.h>
#include <Physics/Components/RigidBody2D.h>

namespace Nova 
{
    /**
     * @brief Simulates 2D rigid body physics and synchronizes transforms.
     */
    class RigidBodySystem2D : public ISystem
    {
    public:

      /**
       * @brief Executes the RigidBodySystem2D operation.
       * @return Result value.
       */
        RigidBodySystem2D();

      /**
       * @brief Destroys the RigidBodySystem2D instance.
       */
        ~RigidBodySystem2D();

      /**
       * @brief Executes the RigidBodySystem2D operation.
       * @param RigidBodySystem2D Parameter value.
       * @return Result value.
       */
        RigidBodySystem2D(const RigidBodySystem2D&) = delete;
        RigidBodySystem2D& operator=(const RigidBodySystem2D&) = delete;

        /**
         * @brief Updates the object state.
         * @param dt Time elapsed since the last update in seconds.
         */
        void Update(float dt);

        /**
         * @brief Handles an entity added to the system.
         * @param e Target entity identifier.
         */
        void OnEntityAdded(EntityID e);

        /**
         * @brief Handles an entity removed from the system.
         * @param e Target entity identifier.
         */
        void OnEntityRemoved(EntityID e);

        /**
         * @brief Handles removal of all entities from the system.
         */
        void OnAllEntitiesRemoved();

        /**
         * @brief Gets the gravity. 
         */
        Vector2 GetGravity() const;

        /**
         * @brief Sets the gravity.
         * @param pixelsPerSecSq gravitational acceleration in pixels per second squared.
         */
        void SetGravity(const Vector2& pixelsPerSecSq);

        int GetSubStepCount() const { return m_subStepCount; }
        void SetSubStepCount(int count) { m_subStepCount = std::max(1, count); }

        /**
         * @brief Gets the enable sleeping state of the physics world.
         */
        bool GetEnableSleeping() const { return m_enableSleeping; }

        /**
         * @brief Sets the enable sleeping state of the physics world.
         * @param enabled Whether the option is enabled.
         */
        void SetEnableSleeping(bool enabled);

		/**
		 * @brief Gets the enable continuous collision detection state of the physics world.
		 */
        bool GetEnableContinuous() const { return m_enableContinuous; }

        /**
         * @brief Sets the enable continuous collision detection state of the physics world.
         * @param enabled Whether the option is enabled.
         */
        void SetEnableContinuous(bool enabled);

        /**
         * @brief Executes the TeleportEntity operation.
         * @param e Target entity identifier.
         */
        void TeleportEntity(EntityID e);

        /**
         * @brief Destroys and recreates (or clears) the Box2D body/shape for an entity after a shape change.
         */
        void RebuildBody(EntityID e);

		/**
		 * @brief Gets the box2D physics world identifier.
		 */
        b2WorldId GetWorldId() const { return m_worldId; }

    private:
        ECS* m_ecs;
        b2WorldId m_worldId = b2_nullWorldId;
        int m_subStepCount = 4;
        bool m_enableSleeping = true;
        bool m_enableContinuous = true;

        /**
         * @brief Executes the buildBody operation.
         * @param e Target entity identifier.
         * @param transform Parameter value.
         * @param rb Parameter value.
         */
        void buildBody(EntityID e, const Transform2D* transform, RigidBody2D* rb);

        /**
		 * @brief Synchronizes the transform of an entity with its rigid body.
         */
        void syncFromBox2D(SparseSet<Transform2D>* transformSet, SparseSet<RigidBody2D>* rigidBodySet);

        /**
		 * @brief Processes the collision contacts and handles collision events.
         */
        void processContacts(SparseSet<RigidBody2D>* rigidBodySet);
    };
}