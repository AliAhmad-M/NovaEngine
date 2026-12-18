#pragma once
#include <Core/ECS/ISystem.h>
#include <Core/ECS/ECS.h>
#include <Core/ECS/Constants.h>
#include <Core/Utilities/Vector2.h>
#include <unordered_map>
#include <unordered_set>

namespace Nova
{
    struct Transform2D;
    struct WorldTransform2D;
    struct Parent;
    struct RigidBody2D;

    /**
     * @brief Computes world transforms for 2D entities with hierarchy support.
     */
    class TransformSystem2D : public ISystem
    {
    public:
      /**
       * @brief Executes the TransformSystem2D operation.
       * @return Result value.
       */
        TransformSystem2D();

        /**
         * @brief Updates the object state.
         * @param dt Time elapsed since the last update in seconds.
         */
        void Update(float dt = 0.0f) override;

        /**
         * @brief Handles an entity added to the system.
         * @param e Target entity identifier.
         */
        void OnEntityAdded(EntityID e) override;
        
        /**
         * @brief Handles an entity removed from the system.
         * @param e Target entity identifier.
         */
        void OnEntityRemoved(EntityID e) override;
        
        /**
         * @brief Handles removal of all entities from the system.
         */
        void OnAllEntitiesRemoved() override;

    private:
        /**
         * @brief Caches computed world transform data for an entity.
         */
        struct CacheEntry
        {
            Vector2  pos = Vector2::ZERO;
            float    rot = 0.0f;
            Vector2  scl = Vector2::ONE;
            EntityID parentId = INVALID_ENTITY;
            uint32_t parentVersion = 0;
            uint32_t lastFrame = 0;
            bool     valid = false;
            bool     visiting = false;
        };

        /**
         * @brief Executes the Resolve operation.
         * @param entity Target entity identifier.
         * @param depth Parameter value.
         */
        
        void Resolve(EntityID entity, unsigned int depth,
            SparseSet<Transform2D>* transformSet,
            SparseSet<WorldTransform2D>* worldTransformSet,
            SparseSet<Parent>* parentSet,
            SparseSet<RigidBody2D>* rigidBodySet);
        
        /**
         * @brief Executes the WarnOnce operation.
         * @param entity Target entity identifier.
         * @param reason Parameter value.
         */
        void WarnOnce(EntityID entity, const char* reason);

        ECS* m_ecsRef = nullptr;
        uint32_t m_frame = 0;
        std::unordered_map<EntityID, CacheEntry> m_cache;
        std::unordered_set<EntityID>             m_warnedEntities;
    };
}