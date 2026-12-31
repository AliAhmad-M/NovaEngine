#pragma once

#include <Editor/Scene/Scene.h>
#include <Editor/Project/ProjectManager.h>
#include <Editor/Project/ScriptHost.h>
#include <Editor/CommandHistory.h> 

#include <string>
#include <functional>
#include <vector>
#include <algorithm>

namespace Nova::Editor
{
    class ScenePanel;

    /**
     * @brief Current execution state of the editor viewport.
     */
    enum class PlayMode
    {
        Edit,
        Playing,
        Paused
    };

    /**
     * @brief Shared editor state passed between panels and editor subsystems.
     */
    struct Context
    {
        /** @brief Command history used for undo/redo operations. */
        CommandHistory history;

        /** @brief Current Play-in-Editor mode. */
        PlayMode playMode = PlayMode::Edit;

        /** @brief Primary selected entity identifier, or -1 when none is selected. */
        int selectedEntity = -1;
        /** @brief Path of the currently active scene. */
        std::string activeScenePath;

        /** @brief Reference to the scene currently focused in the editor. */
        Scene* activeSceneRef = nullptr;

        /** @brief Callback used to save the active scene. */
        std::function<void()> onSaveScene;

        /** @brief Opens a script file in the built-in Code Editor panel at an optional 1-based line. */
        std::function<void(const std::string& path, int line)> onOpenScript;

        /** @brief Opens a script file in Visual Studio. */
        std::function<void(const std::string& path, int line)> onOpenExternalScript;

        /** @brief Opens the New Script modal dialog targeting an optional folder. */
        std::function<void(const std::string& targetDir)> onRequestNewScript;

        /** @brief Triggers a hot-reload script rebuild (and reload on success). */
        std::function<void(bool forceConfigure)> onRebuildScripts;

        /** @brief Triggers standalone Game.exe build (and optional launch). */
        std::function<void(bool launchAfter)> onBuildStandaloneGame;

        /** @brief Latest compiler diagnostics from the most recent script/game build. */
        std::vector<CompileDiagnostic> diagnostics;

        /** @brief Reference to the scene panel controlling scene tabs and viewport. */
        ScenePanel* scenePanelRef = nullptr;

        /** @brief Current multi-selection of entity identifiers (back = most recently selected). */
        std::vector<EntityID> selection;

        /** @brief Set when viewport selection changes so Hierarchy expands parents and scrolls to primary. */
        bool revealSelectionInHierarchy = false;

        bool IsPlaying() const { return playMode != PlayMode::Edit; }

        bool HasSelection() const { return !selection.empty(); }

        EntityID PrimarySelected() const
        {
            if (selectedEntity >= 0)
                return static_cast<EntityID>(selectedEntity);
            return selection.empty() ? INVALID_ENTITY : selection.back();
        }

        bool IsSelected(EntityID id) const
        {
            return std::find(selection.begin(), selection.end(), id) != selection.end();
        }

        void ClearSelection()
        {
            selection.clear();
            selectedEntity = -1;
            revealSelectionInHierarchy = false;
        }

        void SelectOnly(EntityID id, bool reveal = false)
        {
            if (id == INVALID_ENTITY)
            {
                ClearSelection();
                return;
            }
            selection.assign(1, id);
            selectedEntity = static_cast<int>(id);
            if (reveal) revealSelectionInHierarchy = true;
        }

        void SetSelection(const std::vector<EntityID>& ids, EntityID primary = INVALID_ENTITY, bool reveal = false)
        {
            selection.clear();
            for (EntityID id : ids)
            {
                if (id == INVALID_ENTITY) continue;
                if (std::find(selection.begin(), selection.end(), id) == selection.end())
                    selection.push_back(id);
            }
            if (selection.empty())
            {
                selectedEntity = -1;
                return;
            }
            if (primary != INVALID_ENTITY && IsSelected(primary))
                selectedEntity = static_cast<int>(primary);
            else
                selectedEntity = static_cast<int>(selection.back());
            if (reveal) revealSelectionInHierarchy = true;
        }

        void ToggleSelection(EntityID id, bool reveal = false)
        {
            if (id == INVALID_ENTITY) return;
            auto it = std::find(selection.begin(), selection.end(), id);
            if (it != selection.end())
            {
                selection.erase(it);
                selectedEntity = selection.empty() ? -1 : static_cast<int>(selection.back());
            }
            else
            {
                selection.push_back(id);
                selectedEntity = static_cast<int>(id);
                if (reveal) revealSelectionInHierarchy = true;
            }
        }

        void AddToSelection(const std::vector<EntityID>& ids, bool reveal = false)
        {
            bool addedAny = false;
            for (EntityID id : ids)
            {
                if (id == INVALID_ENTITY) continue;
                if (!IsSelected(id))
                {
                    selection.push_back(id);
                    selectedEntity = static_cast<int>(id);
                    addedAny = true;
                }
            }
            if (addedAny && reveal)
                revealSelectionInHierarchy = true;
        }

        void PruneSelection(const Scene* scene)
        {
            if (!scene)
            {
                selection.clear();
                selectedEntity = -1;
                return;
            }
            if (selection.empty() && selectedEntity >= 0)
                selection.push_back(static_cast<EntityID>(selectedEntity));

            selection.erase(std::remove_if(selection.begin(), selection.end(),
                [scene](EntityID id) { return scene->FindEntity(id) == nullptr; }),
                selection.end());

            if (selection.empty())
            {
                selectedEntity = -1;
            }
            else if (selectedEntity < 0 || !IsSelected(static_cast<EntityID>(selectedEntity)))
            {
                selectedEntity = static_cast<int>(selection.back());
            }
        }
    };
}