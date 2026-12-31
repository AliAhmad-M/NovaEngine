#pragma once

#include <Core/ECS/ECS.h>
#include <Core/Utilities/Json.h>
#include <Graphics/Components/Camera2D.h>
#include <Runtime/Scene/SceneManager.h>
#include <Editor/Context.h>
#include <Editor/Scene/Scene.h>
#include <string>
#include <vector>
#include <filesystem>
#include <atomic>
#include <memory>
#include <mutex>
#include <thread>
#include <functional>
#include <chrono>
#include <imgui.h>
#include <ImGuizmo.h>

namespace Nova::Editor
{
    /**
     * @brief Represents an open scene tab in the editor.
     */
    struct SceneTab
    {
        std::string name;
        std::string filePath;
        std::string tempPath;
        bool isDirty = false;
        std::unique_ptr<Scene> scene;
        bool isNew = false;
    };

    /**
     * @brief Editor panel that manages scene tabs, viewport rendering, and build/run actions.
     */
    class ScenePanel
    {
    public:
        /**
         * @brief Constructs the scene panel.
         * @param ctx Editor context shared across panels.
         */
        ScenePanel(Context* ctx);
        /**
         * @brief Destroys the scene panel and releases GPU resources.
         */
        ~ScenePanel();

        /**
         * @brief Draws the scene panel.
         */
        void Draw();
        /**
         * @brief Sets ImGui window flags used when drawing the panel.
         * @param flags ImGui window flags.
         */
        void SetWindowFlags(ImGuiWindowFlags flags) { m_windowFlags = flags; }

        /**
         * @brief Creates and opens a new untitled scene tab.
         */
        void NewScene();
        /**
         * @brief Opens a scene file in a tab, or focuses it if already open.
         * @param filePath Path to the scene file.
         */
        void OpenSceneTab(const std::string& filePath);
        /**
         * @brief Closes all open scene tabs.
         */
        void CloseAllScenes();
        /**
         * @brief Updates the file path associated with the active scene tab.
         * @param filePath New scene file path.
         */
        void SetActiveSceneFilePath(const std::string& filePath);
        /**
         * @brief Starts a full standalone Game.exe build.
         * @param onComplete Optional callback invoked with the build result.
         * @return True if the build was started.
         */
        bool BuildOnly(std::function<void(bool)> onComplete = nullptr);
        /**
         * @brief Builds the standalone Game.exe and optionally launches it.
         * @param launchAfter True to launch Game.exe if the build succeeds.
         */
        void BuildStandaloneGame(bool launchAfter);
        /**
         * @brief Builds scripts (GameScripts DLL) immediately.
         * @param onComplete Optional callback invoked with the build result.
         * @param forceConfigure True to force running CMake configure before building.
         */
        void BuildScriptsNow(std::function<void(bool)> onComplete = nullptr, bool forceConfigure = false);
        /**
         * @brief Requests a debounced script build.
         * @param forceConfigure True to force running CMake configure before building.
         */
        void RequestScriptBuild(bool forceConfigure = false);
        /**
         * @brief Enters Play-in-Editor mode, snapshotting the active scene for exact restore on Stop.
         */
        void Play();
        /**
         * @brief Toggles between Playing and Paused states.
         */
        void TogglePause();
        /**
         * @brief Advances Play-in-Editor simulation by one single frame (pausing if currently running).
         */
        void StepFrame();
        /**
         * @brief Stops Play-in-Editor mode and restores the exact pre-Play scene state.
         */
        void Stop();
        /**
         * @brief Consumes any pending single-frame step request.
         * @return True if a single step should execute this frame.
         */
        bool ConsumeStepRequest();
        /**
         * @brief Returns true when the scene viewport image is currently hovered or focused.
         */
        bool IsViewportFocused() const { return m_viewportFocused; }

        /**
         * @brief Optional callback invoked right before entering Play mode to sync project settings to runtime.
         */
        std::function<void()> onBeforeEnterPlay;

        /**
         * @brief Callback invoked whenever a GameScripts-only build finishes.
         */
        std::function<void(bool succeeded)> onScriptsBuildFinished;
        /**
         * @brief Polls asynchronous build state and dispatches completion callbacks.
         */
        void PollBuild();
        /**
         * @brief Gets the last non-empty line from the build log.
         * @return Last build log line.
         */
        std::string GetLastBuildLogLine();
        /**
         * @brief Draws the build output/log area.
         */
        void DrawBuildOutput();
        /**
         * @brief Requests that the build output be focused on the next draw.
         */
        void FocusBuildOutputOnce() { m_focusBuildOutputOnce = true; }
        /**
         * @brief Checks whether a build is currently running.
         * @return True while a build is in progress.
         */
        bool IsBuilding() const { return m_building.load(); }
        /**
         * @brief Marks the active scene tab as saved.
         */
        void MarkSceneAsSaved();
        /**
         * @brief Marks the active scene tab as modified.
         */
        void MarkSceneAsDirty();
        /**
         * @brief Draws the transform gizmo for the selected entity or multi-selection group.
         * @param imgMin Top-left viewport position in screen space.
         * @param imgSize Viewport size in pixels.
         * @return True if the gizmo is hovered or actively being dragged (consumes mouse input).
         */
        bool DrawGizmo(ImVec2 imgMin, ImVec2 imgSize);
        /**
         * @brief Draws editor-only icons for sizeless entities and selection outlines in the viewport.
         * @param imgMin Top-left viewport position in screen space.
         * @param imgSize Viewport size in pixels.
         */
        void DrawSceneIconsAndOutlines(ImVec2 imgMin, ImVec2 imgSize);
        /**
         * @brief Draws camera/view outlines in the viewport.
         * @param imgMin Top-left viewport position in screen space.
         * @param imgSize Viewport size in pixels.
         */
        void DrawViewOutlines(ImVec2 imgMin, ImVec2 imgSize);
        /**
         * @brief Draws rigid body debug shapes in the viewport.
         * @param imgMin Top-left viewport position in screen space.
         * @param imgSize Viewport size in pixels.
         */
        void DrawRigidBodyDebug(ImVec2 imgMin, ImVec2 imgSize);

        /**
         * @brief Gets the scene framebuffer object identifier.
         * @return OpenGL framebuffer object ID.
         */
        unsigned int GetSceneFBOId()          const { return m_fbo; }
        /**
         * @brief Gets the scene viewport color texture.
         * @return OpenGL texture ID.
         */
        unsigned int GetSceneColorTexture()   const { return m_colorTex; }
        /**
         * @brief Gets the scene viewport width.
         * @return Viewport width in pixels.
         */
        int          GetSceneViewportWidth()  const { return m_vpWidth; }
        /**
         * @brief Gets the scene viewport height.
         * @return Viewport height in pixels.
         */
        int          GetSceneViewportHeight() const { return m_vpHeight; }

        /**
         * @brief Checks whether any scene tabs are open.
         * @return True when at least one scene tab exists.
         */
        bool HasOpenScenes() const { return !m_sceneTabs.empty(); }

        // Returns the list of open scene file paths (for session persistence)
        /**
         * @brief Gets the file paths of all open scene tabs.
         * @return List of open scene file paths.
         */
        std::vector<std::string> GetOpenScenePaths() const;
        /**
         * @brief Gets the active tab index.
         * @return Active tab index, or -1 when none is active.
         */
        int GetActiveTabIndex() const { return m_activeTab; }
        /**
         * @brief Gets the pending tab index queued for selection.
         * @return Pending tab index, or -1 when none is queued.
         */
        int GetPendingTabIndex() const { return m_tabToSelect; }
        /**
         * @brief Sets the active scene tab by index.
         * @param index Tab index to activate.
         */
        void SetActiveTab(int index);

        // Returns the editor-owned camera
        /**
         * @brief Gets the editor viewport camera.
         * @return Reference to the editor camera.
         */
        Camera2D& GetEditorCamera() { return m_editorCamera; }

    private:

        // Gizmo
        ImGuizmo::OPERATION m_gizmoOp = ImGuizmo::TRANSLATE;
        ImGuizmo::MODE      m_gizmoMode = ImGuizmo::LOCAL;
        bool                m_useGizmo = true;

        /**
         * @brief Draws the scene tab bar.
         */
        void drawTabBar();
        /**
         * @brief Draws the scene viewport toolbar.
         */
        void drawSceneToolBar();
        /**
         * @brief Draws the viewport grid.
         */
        void drawGrid();
        /**
         * @brief Draws the scene viewport image and interaction handling.
         */
        void drawSceneViewport();
        /**
         * @brief Draws a placeholder when no scene is open.
         */
        void drawNoScenePlaceholder();
        /**
         * @brief Handles viewport click selection, overlap cycling, and box selection.
         */
        void handleViewportSelection(ImVec2 imgMin, ImVec2 imgSize, bool viewportHovered, bool gizmoConsumed);

        /**
         * @brief Clears transient viewport selection/box-drag state (e.g. on tab switch or Play).
         */
        void resetViewportSelectionState();
        /**
         * @brief Handles active tab changes.
         * @param newIndex Newly active tab index.
         */
        void onTabChanged(int newIndex);
        /**
         * @brief Resolves the camera position and zoom used for viewport rendering.
         * @param outPos Receives the camera position.
         * @param outZoom Receives the camera zoom.
         * @return True when a camera was resolved.
         */
        bool resolveSceneCamera(Vector2& outPos, float& outZoom);

        /**
         * @brief Closes a scene tab by index.
         * @param index Tab index to close.
         */
        void closeScene(int index);
        /**
         * @brief Builds the project and launches the game executable.
         */
        void buildAndRunGame();
        /**
         * @brief Launches the previously built game executable.
         */
        void launchBuiltGame();
        /**
         * @brief Starts an asynchronous build process.
         * @param scriptsOnly Whether to build scripts only.
         * @param onComplete Optional completion callback.
         * @return True if the build was started.
         */
        bool startBuild(bool scriptsOnly, bool forceConfigure, std::function<void(bool)> onComplete);
        /**
         * @brief Appends text to the build log.
         * @param text Text to append.
         */
        void appendBuildLog(const std::string& text);
        /**
         * @brief Draws the build log contents.
         */
        void drawBuildLog();

        /**
         * @brief Creates the scene framebuffer.
         * @param w Framebuffer width.
         * @param h Framebuffer height.
         */
        void createFBO(int w, int h);
        /**
         * @brief Resizes the scene framebuffer.
         * @param w New framebuffer width.
         * @param h New framebuffer height.
         */
        void resizeFBO(int w, int h);
        /**
         * @brief Destroys the scene framebuffer resources.
         */
        void destroyFBO();

        // Converts a screen space ImGui delta into world space and applies it to the editor camera
        /**
         * @brief Pans the editor camera based on a screen-space delta.
         * @param dx Horizontal mouse delta in pixels.
         * @param dy Vertical mouse delta in pixels.
         */
        void panEditorCamera(float dx, float dy);

        /**
         * @brief Draws the unsaved-changes close confirmation prompt.
         */
        void drawClosePrompt();
        /**
         * @brief Saves a scene tab to disk.
         * @param tab Scene tab to save.
         * @return True when the tab was saved successfully.
         */
        bool saveTab(SceneTab& tab);

        int  m_pendingClose = -1;
        bool m_openClosePopup = false;

        Context* m_ctxRef = nullptr;

        ImGuiWindowFlags      m_windowFlags = 0;
        std::vector<SceneTab> m_sceneTabs;

        Scene* m_ecsOwner = nullptr;
        int m_activeTab = -1;
        int m_lastActiveTab = -1;
        int m_tabToSelect = -1;

        unsigned int m_fbo = 0;
        unsigned int m_colorTex = 0;
        unsigned int m_depthRbo = 0;
        int          m_vpWidth = 0;
        int          m_vpHeight = 0;

        Camera2D m_editorCamera;

        bool m_showGrid = true;
        bool m_showPhysicsDebug = true;
        bool m_showCameraBounds = true;
        int  m_gridSize = 32;

        std::string         m_buildLog;
        std::mutex          m_buildLogMutex;
        std::atomic<bool>   m_building{ false };
        bool                m_buildLogScrollToBottom = false;
        bool                m_focusBuildOutputOnce = false;
        bool                m_buildResultReady = false;
        bool                m_buildResultSucceeded = false;
        std::mutex          m_buildResultMutex;
        std::thread         m_buildThread;
        std::function<void(bool)> m_buildCompletion;
        bool m_scriptBuildPending = false;
        bool m_scriptBuildForceConfigure = false;
        bool m_lastBuildWasScriptsOnly = false;
        std::chrono::steady_clock::time_point m_scriptBuildDue;
        std::vector<std::function<void(bool)>> m_scriptBuildCompletions;

        // Play-in-Editor snapshot & restore state
        Json                  m_playSnapshot;
        bool                  m_prePlayDirty = false;
        int                   m_prePlaySelectedEntity = -1;
        std::vector<EntityID> m_prePlaySelection;
        Vector2               m_prePlayCamOffset = Vector2::ZERO;
        float                 m_prePlayCamZoom = 1.0f;
        bool                  m_stepRequested = false;
        bool                  m_viewportFocused = false;

        // Viewport selection, overlap cycling, and box-drag state
        bool                  m_mouseDownInViewport = false;
        bool                  m_boxSelecting = false;
        bool                  m_boxAdditive = false;
        ImVec2                m_dragStartScreen = ImVec2(0.0f, 0.0f);
        ImVec2                m_lastPickScreenPos = ImVec2(-1e9f, -1e9f);
        std::vector<EntityID> m_lastPickCandidates;
        size_t                m_lastPickIndex = 0;

        ECS* m_ecsRef;
        SceneManager* m_sceneManagerRef;
    };
}