#pragma once

#include <Editor/Scene/Scene.h>
#include <Editor/Project/ProjectManager.h>
#include <Editor/CommandHistory.h> 

#include <string>
#include <functional>
#include <vector>

namespace Nova::Editor
{
    class ScenePanel;

    struct EditorContext
    {
        CommandHistory history;

        int selectedEntity = -1;
        std::string activeScenePath;

        // Currently focused scene reference
        Scene* activeSceneRef = nullptr;

        // Function to save scene
        std::function<void()> onSaveScene;

        // Scene panel reference
        ScenePanel* scenePanelRef = nullptr;

        std::vector<EntityID> selection;
    };
}