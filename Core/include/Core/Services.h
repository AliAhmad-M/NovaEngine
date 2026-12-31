#pragma once
#include "Debug.h"
#include <unordered_map>
#include <string>
#include <typeinfo>
#include <cassert>

namespace Nova 
{
    /**
     * @brief Provides global access to registered engine services.
     */
    class Services
    {
    public:
        /**
         * @brief Initializes the global service registry instance.
         */
        static void Init()
        {
            if (s_instanceRef)
                Debug::LogWarn("Services already initialized");

            s_instanceRef = new Services();
        }

        /**
         * @brief Destroys the global service registry instance.
         */
        static void Shutdown()
        {
            delete s_instanceRef;
            s_instanceRef = nullptr;
        }

        /**
         * @brief Binds an externally owned Services instance (used across EXE/DLL boundary).
         * @param instance Pointer to the host Services instance, or nullptr to unbind.
         */
        static void BindInstance(Services* instance)
        {
            s_instanceRef = instance;
        }

        /**
         * @brief Returns the raw pointer to the active Services instance (may be nullptr).
         */
        static Services* GetInstance()
        {
            return s_instanceRef;
        }

        /**
         * @brief Returns the active service registry instance.
         * @return Reference to the service registry.
         */
        static Services& Get()
        {
            if (!s_instanceRef)
            {
                static Services fallback;
                return fallback;
            }

            return *s_instanceRef;
        }

        /**
         * @brief Checks whether a service of the specified type is registered.
         * @tparam T Service type to query.
         * @return True if the service is registered, otherwise false.
         */
        template<typename T>
        static bool Has()
        {
            const std::string key(typeid(T).name());
            return Get().m_services.find(key) != Get().m_services.end();
        }

        /**
         * @brief Retrieves a registered service instance.
         * @tparam T Service type to retrieve.
         * @return Pointer to the registered service, or nullptr if not found.
         */
        template<typename T>
        static T* Fetch()
        {
            const std::string key(typeid(T).name());
            auto it = Get().m_services.find(key);
            if (it != Get().m_services.end())
                return static_cast<T*>(it->second);

            Debug::LogError("Service '%s' has not been registered yet", typeid(T).name());
            return nullptr;
        }

        /**
         * @brief Registers a service instance by type.
         * @tparam T Service type to register.
         * @param service Pointer to the service instance.
         */
        template<typename T>
        static void Register(T* service)
        {
            if (!service) return;
            Get().m_services[std::string(typeid(T).name())] = static_cast<void*>(service);
        }

        /**
         * @brief Unregisters a service instance by type.
         * @tparam T Service type to unregister.
         */
        template<typename T>
        static void Unregister()
        {
            auto& m = Get().m_services;
            auto it = m.find(std::string(typeid(T).name()));
            if (it != m.end()) m.erase(it);
        }

    private:
        Services() = default;
        ~Services() = default;

        Services(const Services&) = delete;
        Services& operator=(const Services&) = delete;

        std::unordered_map<std::string, void*> m_services;
        inline static Services* s_instanceRef = nullptr;
    };
}