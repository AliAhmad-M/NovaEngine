#pragma once

#include <memory>
#include <string>
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <Runtime/Engine.h>
#include <Editor/Context.h>
#include <Editor/Project/ProjectManager.h>
#include <Editor/Project/ProjectLauncher.h>
#include <Editor/Project/ProjectSettings.h>
#include <Editor/Project/ScriptHost.h>
#include <Editor/Project/ScriptWatcher.h>
#include <Editor/Panels/AssetBrowserPanel.h>
#include <Editor/Panels/CodeEditorPanel.h>
#include <Editor/Panels/HierarchyPanel.h>
#include <Editor/Panels/InspectorPanel.h>
#include <Editor/Panels/ScenePanel.h>
#include <Editor/Scene/SceneSerializer.h>
#include <Editor/Panels/InputMapPanel.h>
#include <Editor/Panels/ProjectSettingsPanel.h>
#include <Editor/Panels/ConsolePanel.h>

namespace Nova::Editor
{
    /**
     * @brief Main editor application that owns the runtime, panels, and project state.
     */
    class EditorApp
    {
    public:
        /**
         * @brief Constructs the editor application.
         */
        EditorApp();

        /**
         * @brief Destroys the editor application and releases owned resources.
         */
        ~EditorApp();

        /**
         * @brief Initializes the editor window, runtime, and UI systems.
         * @return True when initialization succeeds.
         */
        bool Init();

        /**
         * @brief Runs the main editor loop until shutdown is requested.
         */
        void Run();

        /**
         * @brief Shuts down the editor and releases runtime resources.
         */
        void Shutdown();

    private:
        /**
         * @brief Begins a new ImGui frame and updates frame timing.
         */
        void beginFrame();

        /**
         * @brief Ends the frame and presents the rendered UI.
         */
        void endFrame();

        /**
         * @brief Builds or restores the default dock layout.
         */
        void buildLayout();

        /**
         * @brief Draws the main editor menu bar.
         */
        void drawMenuBar();

        /**
         * @brief Draws the project loading overlay while a project is opening.
         */
        void drawLoadingCard();

        /**
         * @brief Saves the currently active scene to disk.
         */
        void saveActiveScene();

        /**
         * @brief Marks the active scene as modified.
         */
        void markSceneDirty();

        /**
         * @brief Starts opening a project from the given directory.
         * @param dir Project root directory to open.
         */
        void openProject(const std::string& dir);

        /**
         * @brief Finalizes project loading after script build completion.
         * @param buildSucceeded Whether the initial script build succeeded.
         */
        void finishProjectOpen(bool buildSucceeded);

        /**
         * @brief Opens a script file (and its companion .hpp/.cpp if present) in the built-in Code Editor.
         */
        void openScriptInCodeEditor(const std::string& path, int line);

        /**
         * @brief Opens a script file in Visual Studio.
         */
        void openExternalScript(const std::string& path, int line);

        /**
         * @brief Draws the New Script modal dialog.
         */
        void drawNewScriptModal();

        /**
         * @brief Creates a new registered script (.hpp/.cpp) from template and triggers a script build.
         */
        bool createNewScript(const std::filesystem::path& targetDir, const std::string& className, std::string& err);

        /**
         * @brief Opens the project's solution file in the system editor.
         * @param project Project whose solution should be opened.
         */
        void openProjectSolution(const ProjectInfo& project);

        /**
         * @brief Closes the currently open project and resets editor state.
         */
        void closeProject();

        /**
         * @brief Starts a script build for the active project.
         * @param forceConfigure True to force CMake configure before building.
         */
        void buildScripts(bool forceConfigure = false);

        /**
         * @brief Unloads the old GameScripts DLL, loads the newly built DLL, and restores behavior instances.
         */
        void reloadScriptsFromDisk();

        /**
         * @brief Creates a default main scene when a project has no scenes.
         * @param project Project to populate with a default scene.
         */
        void createDefaultMainScene(const ProjectInfo& project);

        /**
         * @brief Saves the current editor session, including open scene tabs.
         */
        void saveEditorSession();

        /**
         * @brief Applies ProjectSettings (input bindings and physics settings) to live runtime systems.
         */
        void applyProjectSettingsToRuntime();

        /**
         * @brief Restores the previous editor session for the active project.
         */
        void loadEditorSession();

        bool m_running = true;
        bool m_layoutInitialized = false;
        bool m_savedLayoutAvailable = false;
        bool m_resetLayoutRequested = false;
        bool m_focusAssetBrowserOnce = false;
        bool m_projectOpening = false;
        bool m_skipNextScriptsReload = false;
        bool m_waitingForStartupLogsClear = false;
        int  m_startupTargetTab = -1;
        int  m_startupWaitFrames = 0;
        bool m_openSceneRequested = false;
        bool m_showInputMap = false;
        bool m_showPhysicsSettings = false;
        bool m_showResolutionSettings = false;
        bool m_openScenePicker = false;
        double m_lastFrameTime = 0.0;

        // Panel visibility toggles
        bool m_showHierarchy = true;
        bool m_showInspector = true;
        bool m_showConsole = true;
        bool m_showAssetBrowser = true;
        bool m_showCodeEditor = false;
        bool m_showAbout = false;

        // New Script modal state
        bool m_openNewScriptModal = false;
        char m_newScriptName[128] = "NewScript";
        std::string m_newScriptDir;
        std::string m_newScriptError;

        GLFWwindow* m_nativeWindow = nullptr;

        Engine m_runtime;
        Context m_ctx;

        ProjectManager m_projects;
        ProjectSettings m_settings;
        ScriptHost m_scripts;
        ScriptWatcher m_scriptWatcher;
        std::unique_ptr<ProjectLauncher> m_launcher;

        std::unique_ptr<SceneSerializer> m_sceneSerializer;

        static constexpr float kHierarchyWidthRatio = 0.18f;
        static constexpr float kInspectorWidthRatio = 0.22f;
        static constexpr float kAssetBrowserHeightRatio = 0.28f;

        std::unique_ptr<InputMapPanel>        m_inputMapPanel;
        std::unique_ptr<ProjectSettingsPanel> m_projectSettingsPanel;
        std::unique_ptr<AssetBrowserPanel>    m_assetBrowserPanel;
        std::unique_ptr<HierarchyPanel>       m_hierarchyPanel;
        std::unique_ptr<InspectorPanel>       m_inspectorPanel;
        std::unique_ptr<ScenePanel>           m_scenePanel;
        std::unique_ptr<ConsolePanel>         m_consolePanel;
        std::unique_ptr<CodeEditorPanel>      m_codeEditorPanel;
        std::string m_scenesPath;
    };
}