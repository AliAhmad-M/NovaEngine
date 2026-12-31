#pragma once

#include <string>
#include <vector>
#include <Core/Utilities/Vector2.h>
#include <Core/ECS/ECS.h>
#include <Core/Components/Parent.h>
#include <Core/Services.h>

namespace Nova::Editor
{
    static constexpr EntityID NO_PARENT = static_cast<EntityID>(-1);

    /**
     * @brief Lightweight editor-side entity record stored with a scene.
     */
    struct SceneEntity
    {
        EntityID    id = 0;
        std::string name;
        EntityID    parentId = NO_PARENT;
    };

    /**
     * @brief Serializable camera settings stored with a scene.
     */
    struct SceneCamera
    {
        float left = 0.0f;
        float right = 0.0f;
        float up = 0.0f;
        float down = 0.0f;

        Vector2 offset = Vector2::ZERO;
        float   zoom = 1.0f;
    };

    /**
     * @brief Editor scene container holding entities and scene metadata.
     */
    class Scene
    {
    public:
        /**
         * @brief Constructs a Scene instance.
         */
        Scene() = default;
        /**
         * @brief Constructs a scene with a name.
         * @param name Scene name.
         */
        explicit Scene(std::string name) : m_name(std::move(name)) {}

        /**
         * @brief Gets the scene name.
         * @return Scene name.
         */
        const std::string& GetName() const { return m_name; }
        /**
         * @brief Sets the scene name.
         * @param name New scene name.
         */
        void SetName(const std::string& name) { m_name = name; }

        /**
         * @brief Gets the scene file path.
         * @return Scene file path.
         */
        const std::string& GetFilePath() const { return m_filePath; }
        /**
         * @brief Sets the scene file path.
         * @param path Scene file path.
         */
        void SetFilePath(const std::string& path) { m_filePath = path; }

        /**
         * @brief Gets the mutable scene camera settings.
         * @return Scene camera settings.
         */
        SceneCamera& GetCamera() { return m_camera; }
        /**
         * @brief Gets the read-only scene camera settings.
         * @return Scene camera settings.
         */
        const SceneCamera& GetCamera() const { return m_camera; }

        /**
         * @brief Gets the mutable scene entity list.
         * @return Scene entities.
         */
        std::vector<SceneEntity>& GetEntities() { return m_entities; }
        /**
         * @brief Gets the read-only scene entity list.
         * @return Scene entities.
         */
        const std::vector<SceneEntity>& GetEntities() const { return m_entities; }

        /**
         * @brief Adds an entity record to the scene.
         * @param id Entity identifier.
         * @param name Entity display name.
         * @param parentId Optional parent entity identifier.
         */
        void AddEntity(EntityID id, const std::string& name,
            EntityID parentId = NO_PARENT)
        {
            m_entities.push_back({ id, name, parentId });
            if (parentId != NO_PARENT)
                SetParent(id, parentId);
        }

        /**
         * @brief Removes an entity record from the scene.
         * @param id Entity identifier to remove.
         */
        void RemoveEntity(EntityID id)
        {
            // Unparent children of removed entity
            for (auto& e : m_entities)
                if (e.parentId == id)
                    SetParent(e.id, NO_PARENT);

            for (auto it = m_entities.begin(); it != m_entities.end(); ++it)
            {
                if (it->id == id)
                {
                    m_entities.erase(it);
                    return;
                }
            }
        }

        /**
         * @brief Finds an entity record by identifier.
         * @param id Entity identifier.
         * @return Pointer to the entity record, or nullptr if not found.
         */
        SceneEntity* FindEntity(EntityID id)
        {
            for (auto& e : m_entities)
                if (e.id == id) return &e;
            return nullptr;
        }

        const SceneEntity* FindEntity(EntityID id) const
        {
            for (const auto& e : m_entities)
                if (e.id == id) return &e;
            return nullptr;
        }

        // Set parent of an entity
        /**
         * @brief Sets the parent of an entity and updates ECS parent data.
         * @param childId Child entity identifier.
         * @param parentId Parent entity identifier, or NO_PARENT.
         */
        void SetParent(EntityID childId, EntityID parentId)
        {
            SceneEntity* child = FindEntity(childId);
            if (!child) return;

            child->parentId = parentId;
            ECS* ecs = Services::Fetch<ECS>();
            if (!ecs || !ecs->EntityExists(childId)) return;

            if (parentId == NO_PARENT)
            {
                if (ecs->HasComponent<Parent>(childId))
                    ecs->RemoveComponent<Parent>(childId);
            }
            else if (ecs->HasComponent<Parent>(childId))
            {
                ecs->GetComponent<Parent>(childId)->id = parentId;
            }
            else
            {
                ecs->AddComponent<Parent>(childId, Parent{ parentId });
            }
        }

        // Get direct children of an entity
        /**
         * @brief Gets the direct children of an entity.
         * @param parentId Parent entity identifier.
         * @return List of child entity identifiers.
         */
        std::vector<EntityID> GetChildren(EntityID parentId) const
        {
            std::vector<EntityID> children;
            for (const auto& e : m_entities)
                if (e.parentId == parentId)
                    children.push_back(e.id);
            return children;
        }

    private:
        std::string              m_name = "Untitled";
        std::string              m_filePath;
        SceneCamera              m_camera;
        std::vector<SceneEntity> m_entities;
    };
}
