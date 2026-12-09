#pragma once
#include <Core/ECS/ISystem.h>
#include <Core/ECS/ECS.h>
#include <unordered_map>

namespace Nova
{
    /**
     * @brief Builds and maintains tilemap collision entities for 2D tilemaps.
     */
    class TilemapSystem2D : public ISystem
    {
    public:
      /**
       * @brief Executes the TilemapSystem2D operation.
       * @return Result value.
       */
        TilemapSystem2D();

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
        ECS* m_ecsRef = nullptr;
        std::unordered_map<EntityID, uint32_t>  m_cachedVersions;
    };
}