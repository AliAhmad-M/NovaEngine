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
         * @brief Returns the global behavior registry instance.
         * @return Reference to the singleton registry.
         */
        static BehaviorRegistry& Get();

        /**
         * @brief Registers a behavior factory under a name.
         * @param name Unique behavior name.
         * @param factory Factory function that creates the behavior.
         */
        void Register(const std::string& name, Factory factory);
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

    private:
        /**
         * @brief Constructs an empty behavior registry.
         */
        BehaviorRegistry() = default;

        std::vector<std::string>                 m_names;
        std::unordered_map<std::string, Factory> m_factories;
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