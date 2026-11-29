#pragma once
#include <Editor/Context.h>
#include <Editor/Project/ProjectSettings.h>
#include <imgui.h>

namespace Nova::Editor
{
    class ProjectSettingsPanel
    {
    public:
        explicit ProjectSettingsPanel(EditorContext* ctx);

        void Reload();
        void DrawPhysics(bool& open);
        void DrawResolution(bool& open);

    private:
        void applyPhysicsToEngine();

        EditorContext* m_ctx = nullptr;
        ProjectSettings* m_settings = nullptr;
    };
}

