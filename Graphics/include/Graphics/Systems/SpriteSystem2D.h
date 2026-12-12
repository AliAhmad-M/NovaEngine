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
    /**
     * @brief Collects and renders 2D sprite entities.
     */
    struct SpriteSystem2D : public ISystem
    {
        /**
         * @brief Executes the SpriteSystem2D operation.
         * @return Result value.
         */
        SpriteSystem2D();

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

        // Flag to toggle Y sort
        bool enableYSort = false;

    private:
        /**
         * @brief Executes the sortRenderingOrder operation.
         */
        void sortRenderingOrder();

        /**
         * @brief Returns the getGlobalYSortOrigin.
         * @param transform Parameter value.
         * @param sprite Parameter value.
         * @return Result value.
         */
        float getGlobalYSortOrigin(WorldTransform2D* transform, Sprite2D* sprite);

        Window* m_windowRef;
        Renderer* m_rendererRef;
        Camera2D* m_camera2DRef;
        ECS* m_ecsRef;

        std::vector<EntityID>       m_entities;
        std::vector<SpriteInstance> m_instances; 
        std::vector<SpriteInstance> m_sorted;
        std::vector<uint32_t>       m_bucketOf;
        std::vector<GLuint>         m_bucketTex;
        std::vector<uint32_t>       m_bucketStart;
        std::vector<uint32_t>       m_bucketCursor;

        /**
         * @brief Groups sprite instances by texture for batched rendering.
         */
        struct TextureBucket
        {
            GLuint texture = 0;
            std::vector<SpriteInstance> instances;
        };

        ThreadPool m_threadPool;
        std::vector<std::vector<TextureBucket>> m_threadBuckets;

    };
}

