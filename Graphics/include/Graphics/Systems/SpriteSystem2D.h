#pragma once

#include <Core/ECS/ECS.h>
#include <Core/ThreadPool.h>
#include <Core/Components/WorldTransform2D.h>
#include <Platform/Window.h>
#include <Graphics/Components/Sprite2D.h>
#include <Graphics/Components/Camera2D.h>
#include <Graphics/Renderer.h>

namespace Nova 
{
    struct SpriteSystem2D : public ISystem
    {
        SpriteSystem2D();
        void Update(float dt = 0.0f) override;
        void OnEntityAdded(EntityID e) override;
        void OnEntityRemoved(EntityID e) override;
        void OnAllEntitiesRemoved() override;

        // Flag to toggle Y sort
        bool enableYSort = false;

    private:
        struct TextureBucket
        {
            GLuint texture = 0;
            std::vector<SpriteInstance> instances;
        };

        ThreadPool m_threadPool;
        std::vector<std::vector<TextureBucket>> m_threadBuckets;

        Window* m_windowRef;
        Renderer* m_rendererRef;
        Camera2D* m_camera2DRef;
        ECS* m_ecsRef;



        std::vector<EntityID> m_entities;
        bool zSortingNeeded = false;

        void sortRenderingOrder();
        float getGlobalYSortOrigin(WorldTransform2D* transform, Sprite2D* sprite);
    };
}

