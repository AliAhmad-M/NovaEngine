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

    /**
     * @brief Shared editor state passed between panels and editor subsystems.
     */
    struct EditorContext
    {
        /** @brief Command history used for undo/redo operations. */
        CommandHistory history;

        /** @brief Primary selected entity identifier, or -1 when none is selected. */
        int selectedEntity = -1;
        /** @brief Path of the currently active scene. */
        std::string activeScenePath;

        /** @brief Reference to the scene currently focused in the editor. */
        Scene* activeSceneRef = nullptr;

        /** @brief Callback used to save the active scene. */
        std::function<void()> onSaveScene;

        /** @brief Reference to the scene panel controlling scene tabs and viewport. */
        ScenePanel* scenePanelRef = nullptr;

        /** @brief Current multi-selection of entity identifiers. */
        std::vector<EntityID> selection;
    };
}