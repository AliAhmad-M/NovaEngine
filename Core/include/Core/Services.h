#pragma once
#include "Debug.h"
#include <unordered_map>
#include <typeindex>
#include <any>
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
            /**
             * @brief Returns the value.
             * @param T Parameter value.
             * @return Result value.
             */
            return Get().m_services.find(typeid(T)) != Get().m_services.end();
        }

        /**
         * @brief Retrieves a registered service instance.
         * @tparam T Service type to retrieve.
         * @return Pointer to the registered service, or nullptr if not found.
         */
        template<typename T>
        static T* Fetch()
        {
            auto it = Get().m_services.find(typeid(T));
            if (it != Get().m_services.end())
                return std::any_cast<T*>(it->second);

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
            Get().m_services[typeid(T)] = service;
        }

        /**
         * @brief Unregisters a service instance by type.
         * @tparam T Service type to unregister.
         */
        template<typename T>
        static void Unregister()
        {
            auto& m = Get().m_services;
            auto it = m.find(typeid(T));
            if (it != m.end()) m.erase(it);
        }

    private:
        /**
         * @brief Constructs an empty service registry.
         */
        Services() = default;
        /**
         * @brief Destroys the service registry.
         */
        ~Services() = default;

      /**
       * @brief Executes the Services operation.
       * @param Services Parameter value.
       * @return Result value.
       */
        Services(const Services&) = delete;
        Services& operator=(const Services&) = delete;

        std::unordered_map<std::type_index, std::any> m_services;
        inline static Services* s_instanceRef = nullptr;
    };
}