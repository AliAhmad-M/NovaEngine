#pragma once
#include <Editor/Context.h>
#include <Editor/Project/ProjectSettings.h>
#include <imgui.h>

namespace Nova::Editor
{
    /**
     * @brief Editor panel for editing project-level settings.
     */
    class ProjectSettingsPanel
    {
    public:
        /**
         * @brief Constructs the project settings panel.
         * @param ctx Editor context shared across panels.
         */
        explicit ProjectSettingsPanel(EditorContext* ctx);

        /**
         * @brief Reloads settings from the current project.
         */
        void Reload();
        /**
         * @brief Draws the physics settings window.
         * @param open Whether the window remains open.
         */
        void DrawPhysics(bool& open);
        /**
         * @brief Draws the resolution/window settings window.
         * @param open Whether the window remains open.
         */
        void DrawResolution(bool& open);

    private:
        /**
         * @brief Applies the current physics settings to the running engine.
         */
        void applyPhysicsToEngine();

        EditorContext* m_ctx = nullptr;
        ProjectSettings* m_settings = nullptr;
    };
}

