#pragma once
#include <Core/Behavior/Behavior.h>
#include <memory>
#include <string>

namespace Nova
{
    /**
     * @brief Stores script metadata and runtime instance for an entity behavior.
     */
    struct BehaviorScript
    {
        /**
         * @brief Constructs an empty behavior script component.
         */
        BehaviorScript() = default;

        /**
         * @brief Moves a behavior script component.
         */

        BehaviorScript(BehaviorScript&&) = default;

        /**
         * @brief Move-assigns a behavior script component.
         * @return Reference to this component.
         */
        BehaviorScript& operator=(BehaviorScript&&) = default;

        std::string               scriptPath;
        std::string               behaviorName;
        std::unique_ptr<Behavior> instance;
        bool started = false;
    };
}