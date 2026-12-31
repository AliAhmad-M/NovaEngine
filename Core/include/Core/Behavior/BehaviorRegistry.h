#pragma once
#include <Core/Behavior/Behavior.h>
#include <memory>
#include <string>
#include <vector>
#include <unordered_map>
#include <functional>

namespace Nova
{
    /**
     * @brief Registers and creates behavior instances by name.
     */
    class BehaviorRegistry
    {
    public:
        using Factory = std::function<std::unique_ptr<Behavior>()>;

        /**
         * @brief Returns the global behavior registry instance (or bound host instance in a DLL).
         * @return Reference to the active registry.
         */
        static BehaviorRegistry& Get();

        /**
         * @brief Returns the module-local behavior registry instance.
         * @return Reference to this module's local registry.
         */
        static BehaviorRegistry& Local();

        /**
         * @brief Binds an externally owned host registry (used across EXE/DLL boundary).
         * @param host Pointer to the host registry, or nullptr to unbind.
         */
        static void BindInstance(BehaviorRegistry* host);

        /**
         * @brief Registers a behavior factory under a name.
         * @param name Unique behavior name.
         * @param factory Factory function that creates the behavior.
         */
        void Register(const std::string& name, Factory factory);

        /**
         * @brief Unregisters a behavior factory by name.
         * @param name Registered behavior name to remove.
         */
        void Unregister(const std::string& name);

        /**
         * @brief Checks whether a behavior name is registered.
         * @param name Behavior name to look up.
         * @return True if registered.
         */
        bool Has(const std::string& name) const;

        /**
         * @brief Creates a behavior instance by registered name.
         * @param name Registered behavior name.
         * @return Newly created behavior instance, or nullptr if not found.
         */
        std::unique_ptr<Behavior> Create(const std::string& name) const;

        /**
         * @brief Returns the list of registered behavior names.
         * @return Const reference to the registered name list.
         */
        const std::vector<std::string>& GetNames() const;

        /**
         * @brief Moves all factories from this registry into target and clears this registry.
         * @param target Destination registry.
         * @return Names of behaviors transferred.
         */
        std::vector<std::string> TransferTo(BehaviorRegistry& target);

        /**
         * @brief Removes all registered factories from this registry.
         */
        void Clear();

    private:
        BehaviorRegistry() = default;

        std::vector<std::string>                 m_names;
        std::unordered_map<std::string, Factory> m_factories;
        static BehaviorRegistry*                 s_boundInstance;
    };
}

/**
 * @brief Registers a behavior type with the global behavior registry.
 * @param ClassName Behavior class to register.
 */
#define REGISTER_BEHAVIOR(ClassName)                                              \
    namespace {                                                                   \
        /**
         * @brief Static registrar that registers the behavior at startup.
         */                                                                      \
        struct ClassName##_Registrar {                                            \
            /**
             * @brief Registers the behavior type in the global registry.
             */                                                                  \
            ClassName##_Registrar() {                                             \
                Nova::BehaviorRegistry::Get().Register(                           \
                    #ClassName,                                                   \
                    []() -> std::unique_ptr<Nova::Behavior> {                     \
                        return std::make_unique<ClassName>();                     \
                    });                                                           \
            }                                                                     \
        } ClassName##_registrar_instance;                                         \
    }