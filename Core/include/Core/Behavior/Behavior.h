#pragma once
#include <Core/ECS/ECS.h>
#include "Inspectables.h"
#include "ExposedFields.h"

namespace Nova
{
    /**
     * @brief Base class for runtime behavior scripts attached to entities.
     */
    class Behavior
    {
    public:
        /**
         * @brief Destroys the behavior instance.
         */
        virtual ~Behavior() = default;

        /**
         * @brief Called once when the behavior starts.
         */
        virtual void OnStart() {}
        /**
         * @brief Called every frame to update the behavior.
         * @param dt Time elapsed since the previous update in seconds.
         */
        virtual void OnUpdate(float dt) {}
        /**
         * @brief Called when the behavior is being destroyed.
         */
        virtual void OnDestroy() {}
        /**
         * @brief Called when the behavior is inspected in the editor.
         */
        virtual void OnInspect() {}
        /**
         * @brief Exposes behavior fields for inspection.
         * @param visitor Inspector interface used to publish fields.
         */
        virtual void ReflectFields(Inspectables& visitor) {}

        /**
         * @brief Returns the display name of the behavior type.
         * @return Null-terminated behavior name.
         */
        virtual const char* GetName() const = 0;

    protected:
        /**
         * @brief Retrieves a component from the owning entity.
         * @tparam T Component type to retrieve.
         * @return Pointer to the component, or nullptr if not found.
         */
        template<typename T>
        T* GetComponent() { return m_ecsRef->GetComponent<T>(m_entity); }

        /**
         * @brief Checks whether the owning entity has a component.
         * @tparam T Component type to check.
         * @return True if the component exists, otherwise false.
         */
        template<typename T>
        bool HasComponent() { return m_ecsRef->HasComponent<T>(m_entity); }

        /**
         * @brief Adds a component to the owning entity.
         * @tparam T Component type to add.
         * @tparam Args Constructor argument types for the component.
         * @param args Arguments forwarded to the component constructor.
         */
        template<typename T, typename... Args>
        void AddComponent(Args&&... args)
        {
            m_ecsRef->AddComponent<T>(m_entity, std::forward<Args>(args)...);
        }

        /**
         * @brief Returns the entity ID associated with this behavior.
         * @return Owning entity identifier.
         */
        EntityID GetEntity() const { return m_entity; }

    private:
        ECS* m_ecsRef = nullptr;
        EntityID m_entity = static_cast<EntityID>(-1);

        friend class ScriptSystem;
    };
}