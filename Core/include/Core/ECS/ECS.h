#pragma once
#include <Core/Debug.h>
#include "Types.h"
#include "SparseSet.h"
#include "EntityManager.h"
#include "SystemManager.h"
#include <functional>

namespace Nova
{
    /**
     * @brief Central ECS coordinator
     * @brief Manages entities, components, and systems
     */
    class ECS
    {
    public:
        /**
         * @brief Initializes ECS managers
         * @brief Call once after creation
         */
        void Init()
        {
            Debug::LogInfo("Initializing ECS...");

            m_entityManager = std::make_unique<EntityManager>();
            m_systemManager = std::make_unique<SystemManager>();
            m_entityManager->Init();

            Debug::LogInfo("ECS initialized");
        }

        /**
         * @brief Creates a new entity
         * @return New entity ID
         */
        EntityID CreateEntity()
        {
            return m_entityManager->CreateEntity();
        }

        /**
         * @brief Deletes an entity and all its components
         * @param entity ID of entity to delete
         */
        void DeleteEntity(EntityID entity)
        {
            m_systemManager->OnEntityDestroyed(entity);

            for (auto& pair : m_sparseSets)
            {
                pair.second->OnEntityDestroyed(entity);
            }

            m_entityManager->DeleteEntity(entity);
        }

        /**
         * @brief Deletes all entities and components
         */
        void DeleteAllEntities()
        {
            m_entityManager->ClearEntites();
            m_systemManager->OnAllEntitesDestroyed();

            for (auto& pair : m_sparseSets)
            {
                pair.second->OnAllEntitiesDestroyed();
            }
        }

        /**
         * @brief Checks if an entity exists or not
         * @param entity ID of entity to check
         * @return True if entity exists, false otherwise
         */
        bool EntityExists(EntityID entity)
        {
            return m_entityManager->IsActive(entity);
        }

        /**
         * @brief Gets current active entity count
         * @return Number of active entities
         */
        size_t GetEntityCount()
        {
            return m_entityManager->GetEntityCount();
        }

        /**
         * @brief Captures an entity and its components as a reusable spawn template
         * @param entity ID of entity to capture
         * @return Factory function that creates a new entity copy and returns its ID
         */
        std::function<EntityID()> CaptureEntity(EntityID entity)
        {
            std::vector<std::function<void(EntityID)>> parts;
            for (auto& pair : m_sparseSets)
                if (auto make = pair.second->BackupTemplate(entity))
                    parts.push_back(std::move(make));

            return [this, parts]() -> EntityID
                {
                    EntityID id = m_entityManager->CreateEntity();
                    for (auto& make : parts) make(id);

                    Signature signature;
                    for (auto& [type, cid] : m_componentRegistry)
                        signature.set(cid, m_sparseSets[type]->HasData(id));
                    m_entityManager->SetSignature(id, signature);
                    m_systemManager->OnEntitySignatureChanged(id, signature);
                    return id;
                };
        }

        /**
         * @brief Captures a snapshot of an entity for restoration with its original ID
         * @param entity ID of entity to snapshot
         * @return Restore function that reclaims the entity ID and restores its components, returning true on success
         */
        std::function<bool()> SnapshotEntity(EntityID entity)
        {
            Signature signature = m_entityManager->GetSignature(entity);
            std::vector<std::function<void()>> parts;
            for (auto& pair : m_sparseSets)
                if (auto restore = pair.second->Backup(entity))
                    parts.push_back(std::move(restore));

            return [this, entity, signature, parts]
                {
                    if (!m_entityManager->ReclaimEntity(entity)) return false;
                    for (auto& restore : parts) restore();
                    m_entityManager->SetSignature(entity, signature);
                    m_systemManager->OnEntitySignatureChanged(entity, signature);
                    return true;
                };
        }

        /**
         * @brief Registers a component type with the ECS
         * @tparam T Component type
         */
        template <typename T>
        void RegisterComponent()
        {
            /**
             * @brief Executes the typeIndex operation.
             * @param T Parameter value.
             * @return Requested value.
             */
            const std::type_index typeIndex(typeid(T));
            const char* componentType = typeIndex.name();

            Debug::LogInfo("Registering component: %s...", typeIndex.name());

            // Check if component already registered
            if (m_componentRegistry.count(typeIndex))
            {
                Debug::LogWarn("Component '%s' already registered, skipping", typeIndex.name());
                return;
            }

            auto sparseSet = std::make_unique<SparseSet<T>>();
            sparseSet->Init();

            m_sparseSets[typeIndex] = std::move(sparseSet);
            m_componentRegistry[typeIndex] = m_nextComponentId;
            m_nextComponentId++;

            Debug::LogInfo("Registered component: %s successfully", typeIndex.name());
        }

        /**
         * @brief Adds a component to an entity
         * @tparam T Component type
         * @param entity Target entity
         * @param component Component data
         */
        template <typename T>
        void AddComponent(EntityID entity, T component)
        {
            if (!m_entityManager->IsActive(entity))
            {
                Debug::LogWarn("Cannot add component on inactive entity");
                return;
            }

            getComponentSparseSet<T>()->AddData(entity, std::move(component));
            updateEntitySignature<T>(entity, true);
        }

        /**
         * @brief Removes a component from an entity
         * @tparam T Component type
         * @param entity Target entity
         */
        template <typename T>
        void RemoveComponent(EntityID entity)
        {
            if (!m_entityManager->IsActive(entity))
            {
                Debug::LogWarn("Cannot remove component on inavtive entity");
                return;
            }

            getComponentSparseSet<T>()->RemoveData(entity);
            updateEntitySignature<T>(entity, false);
        }

        /**
         * @brief Checks if entity has a component
         * @tparam T Component type
         * @param entity Target entity
         * @return True if component exists
         */
        template <typename T>
        bool HasComponent(EntityID entity)
        {
            return getComponentSparseSet<T>()->HasData(entity);
        }

        /**
         * @brief Gets pointer to entity's component
         * @tparam T Component type
         * @param entity Target entity
         * @return Pointer to component, nullptr if not found
         */
        template <typename T>
        T* GetComponent(EntityID entity)
        {
            return getComponentSparseSet<T>()->GetData(entity);
        }

        /**
         * @brief Gets direct pointer to a component type's sparse set for fast batch iteration
         * @tparam T Component type
         * @return Pointer to the component sparse set
         */
        template <typename T>
        SparseSet<T>* GetComponentSparseSet()
        {
            return getComponentSparseSet<T>();
        }

        /**
         * @brief Gets the unique ID for a component type
         * @tparam T Component type
         * @return Component ID
         */
        template <typename T>
        ComponentID GetComponentID()
        {
            std::type_index typeIndex = typeid(T);
            auto it = m_componentRegistry.find(typeIndex);
            if (it != m_componentRegistry.end())
            {
                return it->second;
            }

            Debug::LogErrorAndExit("Cannot get ID on unregistered component: %s", typeIndex.name());
        }

        /**
         * @brief Captures a snapshot of an active entity's current component state
         * @param entity ID of entity whose components to snapshot
         * @return Restore function that reverts the entity's components if it still exists
         */
        std::function<void()> SnapshotComponents(EntityID entity)
        {
            std::vector<std::pair<ISparseSet*, std::function<void()>>> parts;
            for (auto& pair : m_sparseSets)
            {
                ISparseSet* set = pair.second.get();
                auto restore = set->Backup(entity);
                if (restore || !set->HasData(entity))
                    parts.push_back({ set, restore });
            }

            return [this, entity, parts]
                {
                    if (!EntityExists(entity)) return;
                    for (auto& [set, restore] : parts)
                    {
                        if (restore) restore();
                        else set->OnEntityDestroyed(entity);
                    }
                    Signature signature;
                    for (auto& [type, id] : m_componentRegistry)
                        signature.set(id, m_sparseSets[type]->HasData(entity));
                    m_entityManager->SetSignature(entity, signature);
                    m_systemManager->OnEntitySignatureChanged(entity, signature);
                };
        }

        /**
         * @brief Registers a system
         * @tparam T System type
         * @tparam Args Additional constructor argument types
         * @param args Additional constructor arguments (e.g. ECS*, Camera*, Renderer*)
         * @return Shared pointer to registered system
         */
        template <typename T>
        std::shared_ptr<T> RegisterSystem()
        {
            return m_systemManager->RegisterSystem<T>();
        }

        /**
         * @brief Retrieves a registered system
         * @tparam T System type
         * @return Shared pointer to system
         */
        template <typename T>
        std::shared_ptr<T> GetSystem()
        {
            return std::static_pointer_cast<T>(m_systemManager->GetSystem<T>());
        }

        /**
         * @brief Adds a component type to a system's signature
         * @tparam T Component type
         * @tparam U System type
         */
        template <typename T, typename U>
        void AddComponentToSystem()
        {
            Signature signature = m_systemManager->GetSignature<U>();
            signature.set(GetComponentID<T>(), true);
            m_systemManager->SetSignature<U>(signature);
        }

    private:
        /**
         * @brief Retrieves the sparse set for a component type
         * @tparam T Component type
         * @return Pointer to sparse set
         */
        /**
         * @brief Retrieves the sparse set for a component type.
         * @tparam T Component type.
         * @return Pointer to the component sparse set.
         */
        template <typename T>
        SparseSet<T>* getComponentSparseSet()
        {
            const std::type_index typeIndex(typeid(T));
            auto it = m_sparseSets.find(typeIndex);
            if (it != m_sparseSets.end())
            {
                return static_cast<SparseSet<T>*>(it->second.get());
            }

            Debug::LogErrorAndExit("Cannot get sparse set for unregistered component: %s", typeIndex.name());
        }

        /**
         * @brief Updates an entity's signature and notifies systems
         * @tparam T Component type being added/removed
         * @param entity Target entity
         * @param value True if adding, false if removing
         */
        template <typename T>
        void updateEntitySignature(EntityID entity, bool value)
        {
            Signature signature = m_entityManager->GetSignature(entity);
            signature.set(GetComponentID<T>(), value);
            m_entityManager->SetSignature(entity, signature);
            m_systemManager->OnEntitySignatureChanged(entity, signature);
        }

        std::unique_ptr<EntityManager> m_entityManager;
        std::unique_ptr<SystemManager> m_systemManager;

        std::unordered_map<std::type_index, ComponentID> m_componentRegistry;
        std::unordered_map<std::type_index, std::unique_ptr<ISparseSet>> m_sparseSets;
        ComponentID m_nextComponentId = 0;
    };
}