#pragma once
#include <Core/ECS/ISystem.h>
#include <Core/ECS/ECS.h>
#include <Core/ECS/Constants.h>
#include <Core/Utilities/Vector2.h>
#include <unordered_map>
#include <unordered_set>

namespace Nova
{
    class TransformSystem2D : public ISystem
    {
    public:
        TransformSystem2D();

        void Update(float dt = 0.0f) override;
        void OnEntityAdded(EntityID e) override;
        void OnEntityRemoved(EntityID e) override;
        void OnAllEntitiesRemoved() override;

    private:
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

        void Resolve(EntityID entity, unsigned int depth);
        void WarnOnce(EntityID entity, const char* reason);

        ECS* m_ecsRef = nullptr;
        uint32_t m_frame = 0;
        std::unordered_map<EntityID, CacheEntry> m_cache;
        std::unordered_set<EntityID>             m_warnedEntities;
    };
}