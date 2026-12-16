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

        /**
         * @brief Sets the viewport dimensions used for frustum culling (0 falls back to window size).
         * @param width Viewport width in projection space.
         * @param height Viewport height in projection space.
         */
        void SetViewportSize(int width, int height)
        {
            m_viewportWidth = width;
            m_viewportHeight = height;
        }

        // Flag to toggle Y sort
        bool enableYSort = false;

    private:
        struct alignas(64) WorkerBatch
        {
            std::vector<SpriteInstance> instances;
            std::vector<uint32_t>       bucketOf;
            std::vector<GLuint>         bucketTex;
            std::vector<uint32_t>       bucketCounts;
            std::vector<uint32_t>       localToGlobalBucket;
            std::vector<uint32_t>       localBucketCursor;
        };

        Window* m_windowRef = nullptr;
        Renderer* m_rendererRef = nullptr;
        Camera2D* m_camera2DRef = nullptr;
        ECS* m_ecsRef = nullptr;
        ThreadPool* m_threadPoolRef = nullptr;

        int m_viewportWidth = 0;
        int m_viewportHeight = 0;

        std::vector<EntityID>       m_entities;
        std::vector<uint32_t>       m_entityToIndex;

        std::vector<WorkerBatch>    m_workerBatches;
        std::vector<SpriteInstance> m_sorted;
        std::vector<GLuint>         m_bucketTex;
        std::vector<uint32_t>       m_bucketStart;
        std::vector<uint32_t>       m_bucketCursor;
        std::vector<const SpriteInstance*> m_submitPtrs;
        std::vector<size_t>         m_submitCounts;
    };
}

