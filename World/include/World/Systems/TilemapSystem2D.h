#pragma once
#include <Core/ECS/ISystem.h>
#include <Core/ECS/ECS.h>
#include <unordered_map>

namespace Nova
{
    class TilemapSystem2D : public ISystem
    {
    public:
        TilemapSystem2D();

        void Update(float dt = 0.0f) override;
        void OnEntityAdded(EntityID e) override;
        void OnEntityRemoved(EntityID e) override;
        void OnAllEntitiesRemoved() override;

    private:
        ECS* m_ecsRef = nullptr;
        std::unordered_map<EntityID, uint32_t>  m_cachedVersions;
    };
}