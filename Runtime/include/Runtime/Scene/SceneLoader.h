#pragma once

#include <Core/ECS/ECS.h>
#include <string>
#include <vector>

namespace Nova
{
    static constexpr EntityID NO_PARENT = static_cast<EntityID>(-1);

    /**
     * @brief Stores metadata for an entity loaded from a scene.
     */
    struct LoadedEntity
    {
        EntityID    id;
        std::string name;
        EntityID    parentId = NO_PARENT;
    };

    /**
     * @brief Loads scene data from disk into the ECS world.
     */
    class SceneLoader
    {
    public:
        /**
         * @brief Loads a new scene from file, clears previous one.
         * @param path File path to the .json scene.
         * @return True on successful scene load, false otherwise.
         */
        bool Load(const std::string& path,
            std::vector<LoadedEntity>* outEntities = nullptr);
    };
}