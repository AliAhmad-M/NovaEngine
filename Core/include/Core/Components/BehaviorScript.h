#pragma once
#include <Core/Behavior/Behavior.h>
#include <Core/Utilities/Json.h>
#include <memory>
#include <string>

namespace Nova
{
    /**
     * @brief Stores script metadata, serialized exposed field values, and runtime instance for an entity behavior.
     */
    struct BehaviorScript
    {
        BehaviorScript() = default;
        BehaviorScript(BehaviorScript&&) = default;
        BehaviorScript& operator=(BehaviorScript&&) = default;

        std::string               scriptPath;
        std::string               behaviorName;
        Json                      serializedFields = Json::Object();
        std::unique_ptr<Behavior> instance;
        bool started = false;

        /**
         * @brief Captures live exposed field values from the active behavior instance into serializedFields.
         */
        void CaptureFields()
        {
            if (!instance) return;
            JsonFieldWriter writer;
            instance->ReflectFields(writer);
            serializedFields = std::move(writer.data);
        }

        /**
         * @brief Applies saved serializedFields onto the active behavior instance.
         */
        void ApplyFields()
        {
            if (!instance || !serializedFields.IsObject()) return;
            JsonFieldReader reader(serializedFields);
            instance->ReflectFields(reader);
        }
    };
}