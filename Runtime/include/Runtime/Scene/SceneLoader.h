#pragma once

#include <Core/ECS/ECS.h>
#include <Core/Utilities/Json.h>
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
     * @brief Loads scene data from disk or in-memory JSON into the ECS world.
     */
    class SceneLoader
    {
    public:
        /**
         * @brief Loads a new scene from file, clears previous one.
         * @param path File path to the .nvsn scene.
         * @return True on successful scene load, false otherwise.
         */
        bool Load(const std::string& path,
            std::vector<LoadedEntity>* outEntities = nullptr);

        /**
         * @brief Loads a scene directly from an in-memory JSON document (used for Play/Stop snapshots).
         * @param root Parsed scene JSON object.
         * @param outEntities Optional output entity metadata list.
         * @return True on success, false otherwise.
         */
        bool LoadFromJson(const Json& root,
            std::vector<LoadedEntity>* outEntities = nullptr);
    };
}