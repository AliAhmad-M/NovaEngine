#pragma once

#include <Core/ECS/ECS.h>
#include <Core/Components.h>
#include <Graphics/Components.h>
#include <Graphics/Texture.h>
#include <Physics/Components.h>
#include <World/Components.h>
#include <Runtime/ContentLoader.h>
#include <Editor/Context.h>
#include <optional>
#include <imgui.h>

namespace Nova::Editor
{
    /**
     * @brief Editor panel for inspecting and editing the selected entity.
     */
    class InspectorPanel
    {
    public:
        /**
         * @brief Constructs the inspector panel.
         * @param ctx Editor context shared across panels.
         */
        explicit InspectorPanel(EditorContext* ctx);

        /**
         * @brief Draws the inspector panel.
         */
        void Draw();
        /**
         * @brief Sets ImGui window flags used when drawing the panel.
         * @param flags ImGui window flags.
         */
        void SetWindowFlags(ImGuiWindowFlags flags) { m_windowFlags = flags; }

    private:
        /**
         * @brief Describes a pending file picker request for a component field.
         */
        struct PickerRequest
        {
            const char* popupId = nullptr;
            const char* filterExt = "";
            std::string initialPath = "";
            std::function<void(const std::string&)> onConfirm;

            /**
             * @brief Constructs a PickerRequest instance.
             */
            PickerRequest() = default;
            PickerRequest(const char* id, const char* ext, std::function<void(const std::string&)> cb)
                : popupId(id), filterExt(ext), onConfirm(std::move(cb)) {}
            PickerRequest(const char* id, const char* ext, std::string initial, std::function<void(const std::string&)> cb)
                : popupId(id), filterExt(ext), initialPath(std::move(initial)), onConfirm(std::move(cb)) {}
        };
        bool m_pickerOpen = false;
        std::optional<PickerRequest> m_pendingPicker;

        /**
         * @brief Draws the menu for adding components to the selected entity.
         */
        void drawAddComponentMenu();
        /**
         * @brief Draws the inspector UI for a behavior script component.
         * @param sc Behavior script component to edit.
         */
        void drawBehaviorScript(BehaviorScript& sc);
        /**
         * @brief Generates a behavior script stub file.
         * @param path Output script path.
         * @param className Script class name.
         */
        void generateBehaviorStub(const std::string& path, const std::string& className);

        EditorContext* m_ctxRef;
        ImGuiWindowFlags m_windowFlags = 0;

        ECS* m_ecsRef;
        ContentLoader* m_contentLoaderRef;

        // Component icons
        Texture* m_iconTransform = nullptr;
        Texture* m_iconSprite = nullptr;
        Texture* m_iconCamera = nullptr;
        Texture* m_iconRigidbody = nullptr;
        Texture* m_iconTilemap = nullptr;
        Texture* m_iconScript = nullptr;
    };
}