#include <Editor/EditorApp.h>
#include <Editor/Theme.h>
#include <Editor/EditorIcons.h>
#include <Editor/Panels/HierarchyPanel.h>
#include <Editor/Panels/InspectorPanel.h>
#include <Editor/Panels/AssetBrowserPanel.h>
#include <Editor/Panels/ScenePanel.h>
#include <Editor/FilePicker.h>
#include <Runtime/Engine.h>
#include <Graphics/Systems.h>
#include <Physics/Systems.h>
#include <World/Systems.h>
#include <Core/Services.h>
#include <Core/Systems.h>
#include <Editor/CommandHistory.h>

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <imgui_internal.h>

#include <GLFW/glfw3.h>
#include <Windows.h>
#include <shellapi.h>
#include <cfloat>
#include <cstdio>
#include <filesystem>
#include <iterator>
#include <fstream>
#include <cstring>

using namespace Nova;
using namespace Nova::Editor;

static bool isPathWithin(const std::filesystem::path& root, const std::filesystem::path& candidate)
{
    std::error_code ec;
    const auto normalizedRoot = std::filesystem::weakly_canonical(root, ec);
    if (ec) return false;

    ec.clear();
    const auto normalizedCandidate = std::filesystem::weakly_canonical(candidate, ec);
    if (ec) return false;

    const auto relative = normalizedCandidate.lexically_relative(normalizedRoot);
    if (relative.empty()) return normalizedCandidate == normalizedRoot;

    const auto first = relative.begin();
    return first != relative.end() && *first != "..";
}

EditorApp::EditorApp() = default;
EditorApp::~EditorApp() = default;

bool EditorApp::Init()
{
    // Init runtime
    m_runtime.Init();
    m_nativeWindow = Services::Fetch<Window>()->GetNativeWindow();


    // Initialize ImGui
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();

    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    io.ConfigWindowsMoveFromTitleBarOnly = true;
    io.ConfigDragClickToInputText = true;
    m_savedLayoutAvailable = false;
    if (io.IniFilename && std::filesystem::exists(io.IniFilename))
    {
        // Only trust a saved layout written with the current (icon) window IDs
        std::ifstream ini(io.IniFilename);
        std::string iniText((std::istreambuf_iterator<char>(ini)), std::istreambuf_iterator<char>());
        m_savedLayoutAvailable = iniText.find("###Hierarchy]") != std::string::npos;
    }

    ImFontConfig fontConfig;
    fontConfig.OversampleH = 2;
    fontConfig.OversampleV = 2;

    // Font Awesome icons are merged into each text font so icons can be used inline in any label
    static const ImWchar iconRanges[] = { ICON_MIN_FA, ICON_MAX_16_FA, 0 };
    ImFontConfig iconConfig;
    iconConfig.MergeMode = true;
    iconConfig.PixelSnapH = true;
    iconConfig.GlyphMinAdvanceX = 18.0f;
    iconConfig.GlyphOffset = ImVec2(0.0f, 0.0f);
    const char* iconFontPath = "assets/fonts/fa-solid-900.ttf";
    const bool hasIconFont = std::filesystem::exists(iconFontPath);
    if (!hasIconFont)
        Debug::LogError("Icon font not found: %s", iconFontPath);

    ImFont* font = io.Fonts->AddFontFromFileTTF("assets/fonts/Inter_18pt-Regular.ttf", 19.0f, &fontConfig);
    if (font && hasIconFont)
        io.Fonts->AddFontFromFileTTF(iconFontPath, 15.0f, &iconConfig, iconRanges);

    ImFont* boldFont = io.Fonts->AddFontFromFileTTF("assets/fonts/Inter_24pt-Bold.ttf", 21.0f, &fontConfig);
    if (boldFont && hasIconFont)
        io.Fonts->AddFontFromFileTTF(iconFontPath, 16.0f, &iconConfig, iconRanges);

    // Large icon-only font (Fonts[2]) used for asset browser thumbnails
    if (font && boldFont && hasIconFont)
    {
        ImFontConfig bigIconConfig;
        bigIconConfig.PixelSnapH = true;
        io.Fonts->AddFontFromFileTTF(iconFontPath, 64.0f, &bigIconConfig, iconRanges);
    }

    // Monospace font for the built-in Code Editor panel
    ImFont* codeFont = nullptr;
    if (std::filesystem::exists("C:/Windows/Fonts/consola.ttf"))
    {
        ImFontConfig monoConfig;
        monoConfig.OversampleH = 2;
        monoConfig.OversampleV = 2;
        codeFont = io.Fonts->AddFontFromFileTTF("C:/Windows/Fonts/consola.ttf", 16.0f, &monoConfig);
    }
    if (!font)
    {
        Debug::LogError("Failed to load editor font, using default");
        io.Fonts->AddFontDefault();
    }

    Theme::Apply();

    ImGui_ImplGlfw_InitForOpenGL(m_nativeWindow, true);
    ImGui_ImplOpenGL3_Init("#version 330");

    // Initialize project manager and launcher
    m_projects.LoadRecent();
    Services::Register<ProjectManager>(&m_projects);
    Services::Register<ProjectSettings>(&m_settings);
    m_launcher = std::make_unique<ProjectLauncher>();

    m_scripts.onBeforeUnload = [this]()
        {
            if (ECS* ecs = Services::Fetch<ECS>())
            {
                if (auto scriptSys = ecs->GetSystem<ScriptSystem>())
                    scriptSys->DestroyAllInstances();
            }
        };

    // Load panels
    m_hierarchyPanel = std::make_unique<HierarchyPanel>(&m_ctx);
    m_inspectorPanel = std::make_unique<InspectorPanel>(&m_ctx);
    m_assetBrowserPanel = std::make_unique<AssetBrowserPanel>(&m_ctx);
    m_scenePanel = std::make_unique<ScenePanel>(&m_ctx);
    m_inputMapPanel = std::make_unique<InputMapPanel>(&m_ctx);
    m_projectSettingsPanel = std::make_unique<ProjectSettingsPanel>(&m_ctx);
    m_consolePanel = std::make_unique<ConsolePanel>(&m_ctx);
    m_codeEditorPanel = std::make_unique<CodeEditorPanel>(&m_ctx);
    if (codeFont)
        m_codeEditorPanel->SetCodeFont(codeFont);

    m_codeEditorPanel->onFileSaved = [this](const std::filesystem::path& savedPath)
        {
            m_scriptWatcher.NotifyInternalSave(savedPath);
            if (m_scenePanel)
                m_scenePanel->RequestScriptBuild(false);
        };

    // Initialize scene serializer
    m_sceneSerializer = std::make_unique<SceneSerializer>();

    // Set scene panel reference
    m_ctx.scenePanelRef = m_scenePanel.get();

    m_ctx.onSaveScene = [this]() { saveActiveScene(); };
    m_ctx.onOpenScript = [this](const std::string& path, int line)
        {
            openScriptInCodeEditor(path, line);
        };
    m_ctx.onOpenExternalScript = [this](const std::string& path, int line)
        {
            openExternalScript(path, line);
        };
    m_ctx.onRequestNewScript = [this](const std::string& targetDir)
        {
            if (!m_projects.HasProject()) return;
            m_newScriptDir = targetDir.empty() ? m_projects.Current().scripts.string() : targetDir;
            std::snprintf(m_newScriptName, sizeof(m_newScriptName), "%s", "NewScript");
            m_newScriptError.clear();
            m_openNewScriptModal = true;
        };
    m_ctx.onRebuildScripts = [this](bool forceConfigure) { buildScripts(forceConfigure); };
    m_ctx.onBuildStandaloneGame = [this](bool launchAfter)
        {
            if (m_scenePanel)
                m_scenePanel->BuildStandaloneGame(launchAfter);
        };

    m_scenePanel->onBeforeEnterPlay = [this]()
        {
            applyProjectSettingsToRuntime();
        };

    m_scenePanel->onScriptsBuildFinished = [this](bool succeeded)
        {
            if (m_skipNextScriptsReload)
            {
                m_skipNextScriptsReload = false;
                return;
            }
            if (!succeeded || !m_projects.HasProject())
            {
                if (!succeeded)
                    Debug::LogWarn("[Scripts] Compile failed; keeping previous GameScripts DLL loaded.");
                return;
            }
            reloadScriptsFromDisk();
        };

    return true;
}

void EditorApp::Run()
{
    while (m_running && !glfwWindowShouldClose(m_nativeWindow))
    {
        glfwPollEvents();

        // Disable ImGui keyboard navigation during active Play Mode so Arrow keys,
        // Space, Enter, and Tab go exclusively to the game instead of navigating editor UI.
        {
            ImGuiIO& preIo = ImGui::GetIO();
            if (m_ctx.playMode == PlayMode::Playing)
                preIo.ConfigFlags &= ~ImGuiConfigFlags_NavEnableKeyboard;
            else
                preIo.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        }

        beginFrame();
        m_scenePanel->PollBuild();

        if (!m_projects.HasProject() || m_projectOpening)
        {
            const bool opening = m_projectOpening;

            if (opening) ImGui::BeginDisabled();
            m_launcher->Draw(m_projects, [this](const std::string& p) { openProject(p); }, opening);
            if (opening) ImGui::EndDisabled();

            if (opening)
                drawLoadingCard();

            endFrame();
            continue;
        }

        drawMenuBar();   // Draw menu bar
        buildLayout();   // Then dockspace

        ImGuiIO& io = ImGui::GetIO();

        // Undo / Redo (disabled during Play Mode so runtime edits don't corrupt Edit undo stack)
        if (!m_ctx.IsPlaying() && io.KeyCtrl && !io.WantTextInput && !ImGui::IsAnyItemActive())
        {
            if (ImGui::IsKeyPressed(ImGuiKey_Z) && !io.KeyShift && m_ctx.history.CanUndo())
            {
                m_ctx.history.Undo();
                markSceneDirty();
            }
            else if ((ImGui::IsKeyPressed(ImGuiKey_Y) ||
                (io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_Z))) && m_ctx.history.CanRedo())
            {
                m_ctx.history.Redo();
                markSceneDirty();
            }
        }

        // Play-in-Editor hotkeys: F5 Play / Shift+F5 Stop, F6 Pause/Resume, F10 Step
        if (!io.WantTextInput && m_scenePanel && m_scenePanel->HasOpenScenes())
        {
            if (ImGui::IsKeyPressed(ImGuiKey_F5, false))
            {
                if (io.KeyShift || m_ctx.IsPlaying())
                    m_scenePanel->Stop();
                else
                    m_scenePanel->Play();
            }
            if (m_ctx.IsPlaying() && ImGui::IsKeyPressed(ImGuiKey_F6, false))
                m_scenePanel->TogglePause();
            if (m_ctx.IsPlaying() && ImGui::IsKeyPressed(ImGuiKey_F10, false))
                m_scenePanel->StepFrame();
        }

        // Entity shortcuts only act when the Hierarchy or Scene window has focus
        auto focusedIn = [](const char* name)
            {
                ImGuiWindow* w = ImGui::GetCurrentContext()->NavWindow;
                return w && w->RootWindow && std::strcmp(w->RootWindow->Name, name) == 0;
            };

        if (!m_ctx.IsPlaying() && (focusedIn(NOVA_WIN_HIERARCHY) || focusedIn(NOVA_WIN_SCENE)) &&
            !io.WantTextInput && !ImGui::IsAnyItemActive() && m_hierarchyPanel)
        {
            if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_C, false)) m_hierarchyPanel->CopySelected();
            if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_V, false)) m_hierarchyPanel->Paste();
            if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_D, false)) m_hierarchyPanel->DuplicateSelected();
            if (!io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Delete, false)) m_hierarchyPanel->DeleteSelected();
            if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_A, false)) m_hierarchyPanel->SelectAll();
            if (!io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_F2, false)) m_hierarchyPanel->BeginRename();
        }

        if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_B)) buildScripts();

        // Save scene (only in Edit mode and when not typing in a code/text widget)
        if (!m_ctx.IsPlaying() && !io.WantTextInput && io.KeyCtrl && !io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_S))
        {
            if (m_scenePanel && m_scenePanel->HasOpenScenes())
                saveActiveScene();
        }

        // New scene
        if (!m_ctx.IsPlaying() && !io.WantTextInput && io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_N))
            m_scenePanel->NewScene();

        // Open scene
        if (!m_ctx.IsPlaying() && !io.WantTextInput && io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_O))
        {
            std::string path = OpenNativeFileDialog("Open Scene", "Nova Scene (*.nvsn)", "*.nvsn;*.jso", m_scenesPath);
            if (!path.empty())
                m_scenePanel->OpenSceneTab(path);
        }

        if (m_showInputMap)
            m_inputMapPanel->Draw(m_showInputMap);
        if (m_showPhysicsSettings)
            m_projectSettingsPanel->DrawPhysics(m_showPhysicsSettings);
        if (m_showResolutionSettings)
            m_projectSettingsPanel->DrawResolution(m_showResolutionSettings);

        // Open scene
        if (m_openScenePicker)
        {
            ImGui::OpenPopup("##OpenScenePicker");
            m_openScenePicker = false;
        }

        if (m_showHierarchy)    m_hierarchyPanel->Draw();
        if (m_showInspector)    m_inspectorPanel->Draw();
        if (m_showAssetBrowser) m_assetBrowserPanel->Draw();
        if (m_scenePanel)       m_scenePanel->Draw();
        if (m_showCodeEditor && m_codeEditorPanel) m_codeEditorPanel->Draw(&m_showCodeEditor);
        drawNewScriptModal();

        // Poll scripts folder for external edits (Visual Studio / filesystem changes)
        {
            const auto watch = m_scriptWatcher.Poll(glfwGetTime());
            if (!watch.modified.empty() || watch.structureChanged)
            {
                bool anyConflict = false;
                for (const auto& changedPath : watch.modified)
                {
                    if (m_codeEditorPanel && m_codeEditorPanel->OnExternalFileChanged(changedPath))
                        anyConflict = true;
                }
                if (watch.structureChanged && m_assetBrowserPanel)
                    m_assetBrowserPanel->Refresh();
                if (!anyConflict && m_scenePanel)
                    m_scenePanel->RequestScriptBuild(watch.structureChanged);
            }
        }

        if (m_waitingForStartupLogsClear)
        {
            ++m_startupWaitFrames;
            const bool sceneReady = !m_scenePanel ||
                !m_scenePanel->HasOpenScenes() ||
                (m_startupTargetTab < 0 && m_scenePanel->GetActiveTabIndex() >= 0) ||
                (m_startupTargetTab >= 0 && m_scenePanel->GetActiveTabIndex() == m_startupTargetTab) ||
                m_startupWaitFrames >= 5;

            if (sceneReady)
            {
                m_waitingForStartupLogsClear = false;
                m_startupTargetTab = -1;
                m_startupWaitFrames = 0;
                if (m_consolePanel)
                    m_consolePanel->SetSuppressLogs(false);
            }
        }

        if (m_showConsole)      m_consolePanel->Draw();

        if (m_focusAssetBrowserOnce)
        {
            if (m_showAssetBrowser)
                ImGui::SetWindowFocus(NOVA_WIN_ASSETS);
            m_focusAssetBrowserOnce = false;
        }

        DrawFilePicker("##OpenScenePicker", m_scenesPath, ".nvsn",
            [this](const std::string& path)
            {
                m_scenePanel->OpenSceneTab(path);
            });

        double currentTime = glfwGetTime();
        float dt = (float)(currentTime - m_lastFrameTime);
        m_lastFrameTime = currentTime;
        if (dt <= 0.0f || dt > 0.1f) dt = 1.0f / 60.0f;

        // Render scene into FBO (Edit Mode vs Play-in-Editor Mode)
        if (m_scenePanel && m_scenePanel->HasOpenScenes())
        {
            int vpW = m_scenePanel->GetSceneViewportWidth();
            int vpH = m_scenePanel->GetSceneViewportHeight();
            if (vpW > 0 && vpH > 0)
            {
                if (m_ctx.playMode == PlayMode::Edit)
                {
                    Services::Register<Camera2D>(&m_scenePanel->GetEditorCamera());
                    m_runtime.UpdateEditMode(m_scenePanel->GetSceneFBOId(), vpW, vpH);
                }
                else if (m_ctx.playMode == PlayMode::Playing)
                {
                    if (m_settings.IsLoaded())
                    {
                        const auto& w = m_settings.Window();
                        m_runtime.SetGameViewportConfig(w.width, w.height, w.stretchMode);
                    }
                    const bool allowInput = !io.WantTextInput && !ImGui::IsAnyItemActive();
                    m_runtime.UpdatePlayMode(m_scenePanel->GetSceneFBOId(), vpW, vpH, dt, true, allowInput);
                }
                else // PlayMode::Paused
                {
                    if (m_settings.IsLoaded())
                    {
                        const auto& w = m_settings.Window();
                        m_runtime.SetGameViewportConfig(w.width, w.height, w.stretchMode);
                    }
                    const bool step = m_scenePanel->ConsumeStepRequest();
                    const float stepDt = step ? (1.0f / 60.0f) : 0.0f;
                    const bool allowInput = step && !io.WantTextInput && !ImGui::IsAnyItemActive();
                    m_runtime.UpdatePlayMode(m_scenePanel->GetSceneFBOId(), vpW, vpH, stepDt, step, allowInput);
                }
            }
        }

        endFrame();
    }
}

void EditorApp::Shutdown()
{
    if (m_ctx.IsPlaying() && m_scenePanel)
        m_scenePanel->Stop();

    // Save editor session before shutting down
    if (m_projects.HasProject())
        saveEditorSession();

    // Unload GameScripts DLL before closing ECS/Runtime so no destructors run after FreeLibrary
    m_scripts.Unload();

    m_runtime.Close();
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwTerminate();
}

void EditorApp::beginFrame()
{
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    ImGuizmo::BeginFrame();
}

void EditorApp::endFrame()
{
    ImGui::Render();

    int w, h;
    glfwGetFramebufferSize(m_nativeWindow, &w, &h);
    glViewport(0, 0, w, h);
    glClearColor(0.10f, 0.10f, 0.10f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

    glfwSwapBuffers(m_nativeWindow);
}

void EditorApp::drawLoadingCard()
{
    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(420.0f, 0.0f), ImVec2(420.0f, FLT_MAX));

    const ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoTitleBar |
        ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_AlwaysAutoResize;

    if (ImGui::Begin("##ProjectLoading", nullptr, flags))
    {
        const std::string name = m_projects.HasProject() ? m_projects.Current().name : "project";
        ImGui::Text("Opening %s", name.c_str());
        ImGui::Spacing();

        // Negative fraction = indeterminate animated bar
        ImGui::ProgressBar(-1.0f * (float)ImGui::GetTime(), ImVec2(-FLT_MIN, 4.0f), "");
        ImGui::Spacing();

        ImGui::TextDisabled("Building project...");

        const std::string line = m_scenePanel->GetLastBuildLogLine();
        if (!line.empty())
        {
            ImGui::PushTextWrapPos(ImGui::GetCursorPos().x + 400.0f);
            ImGui::TextDisabled("%s", line.c_str());
            ImGui::PopTextWrapPos();
        }
    }
    ImGui::End();
}

void EditorApp::buildLayout()
{
    // Fullscreen host window
    ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    ImGui::SetNextWindowViewport(viewport->ID);

    ImGuiWindowFlags hostFlags =
        ImGuiWindowFlags_NoTitleBar |
        ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoBringToFrontOnFocus |
        ImGuiWindowFlags_NoNavFocus |
        ImGuiWindowFlags_NoBackground;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);

    ImGui::Begin("##DockSpaceHost", nullptr, hostFlags);
    ImGui::PopStyleVar(3);

    ImGuiID dockID = ImGui::GetID("MainDockSpace");
    ImGui::DockSpace(dockID, ImVec2(0, 0), ImGuiDockNodeFlags_None);

    // Build a default layout for first run or an explicit reset. A saved ini wins.
    const bool buildDefaultLayout = m_resetLayoutRequested ||
        (!m_layoutInitialized && !m_savedLayoutAvailable);
    if (!m_layoutInitialized)
        m_layoutInitialized = true;

    if (buildDefaultLayout)
    {
        m_resetLayoutRequested = false;

        ImGui::DockBuilderRemoveNode(dockID);
        ImGui::DockBuilderAddNode(dockID, ImGuiDockNodeFlags_DockSpace);
        ImGui::DockBuilderSetNodeSize(dockID, viewport->WorkSize);

        ImGuiID dockLeft = 0;
        ImGuiID dockRight = 0;
        ImGuiID dockBottom = 0;
        ImGuiID dockCenter = 0;

        // Split right (Inspector, full height)
        ImGui::DockBuilderSplitNode(dockID, ImGuiDir_Right, kInspectorWidthRatio, &dockRight, &dockCenter);

        // Split bottom (Asset Browser, spans Hierarchy + Scene)
        ImGui::DockBuilderSplitNode(dockCenter, ImGuiDir_Down, kAssetBrowserHeightRatio, &dockBottom, &dockCenter);

        // Split left (Hierarchy, Build Output) from remaining top area
        ImGui::DockBuilderSplitNode(dockCenter, ImGuiDir_Left, kHierarchyWidthRatio, &dockLeft, &dockCenter);

        // Assign panels. Bottom tab order: Asset Browser, Build Output, Console
        ImGui::DockBuilderDockWindow(NOVA_WIN_HIERARCHY, dockLeft);
        ImGui::DockBuilderDockWindow(NOVA_WIN_SCENE, dockCenter);
        ImGui::DockBuilderDockWindow(NOVA_WIN_CODE_EDITOR, dockCenter);
        ImGui::DockBuilderDockWindow(NOVA_WIN_INSPECTOR, dockRight);
        ImGui::DockBuilderDockWindow(NOVA_WIN_ASSETS, dockBottom);
        ImGui::DockBuilderDockWindow(NOVA_WIN_BUILD_OUTPUT, dockBottom);
        ImGui::DockBuilderDockWindow(NOVA_WIN_CONSOLE, dockBottom);

        if (ImGuiDockNode* bottomNode = ImGui::DockBuilderGetNode(dockBottom))
            bottomNode->SelectedTabId = ImHashStr(NOVA_WIN_ASSETS);

        ImGui::DockBuilderFinish(dockID);
        ImGui::GetIO().WantSaveIniSettings = true;
    }

    ImGui::End();
}

void EditorApp::drawMenuBar()
{
    if (!ImGui::BeginMainMenuBar()) return;

    // File menu
    if (ImGui::BeginMenu("File"))
    {
        if (ImGui::MenuItem(ICON_FA_FILE_CIRCLE_PLUS "  New Project"))
        {
            // TODO: new project
        }

        if (ImGui::MenuItem(ICON_FA_FOLDER_OPEN "  Open Project"))
        {
            // Close current project to return to launcher
            closeProject();
        }

        if (ImGui::MenuItem(ICON_FA_FOLDER_CLOSED "  Close Project"))
            closeProject();

        ImGui::Separator();

        if (ImGui::MenuItem(ICON_FA_FILE "  New Scene", "Ctrl+N"))
            m_scenePanel->NewScene();

        if (ImGui::MenuItem(ICON_FA_FILE_CODE "  New Script..."))
        {
            if (m_ctx.onRequestNewScript)
                m_ctx.onRequestNewScript("");
        }

        // Guard save operations
        bool hasScene = m_scenePanel && m_scenePanel->HasOpenScenes();

        if (ImGui::MenuItem(ICON_FA_FLOPPY_DISK "  Save Scene", "Ctrl+S", false, hasScene))
            saveActiveScene();

        if (ImGui::MenuItem(ICON_FA_FILE_IMPORT "  Open Scene", "Ctrl+O"))
        {
            std::string path = OpenNativeFileDialog("Open Scene", "Nova Scene (*.nvsn)", "*.nvsn;*.jso", m_scenesPath);
            if (!path.empty())
                m_scenePanel->OpenSceneTab(path);
        }

        if (ImGui::MenuItem(ICON_FA_FILE_EXPORT "  Save Scene As", "Ctrl+Shift+S", false, hasScene))
        {
            std::string defName = m_ctx.activeSceneRef ? m_ctx.activeSceneRef->GetName() : "NewScene";
            std::string path = SaveNativeFileDialog("Save Scene As", "Nova Scene (*.nvsn)", "*.nvsn", m_scenesPath, defName);
            if (!path.empty())
            {
                if (m_sceneSerializer && m_ctx.activeSceneRef)
                {
                    if (m_sceneSerializer->Save(*m_ctx.activeSceneRef, path))
                    {
                        m_scenePanel->SetActiveSceneFilePath(path);
                        m_scenePanel->MarkSceneAsSaved();
                        Debug::LogInfo("Scene saved as: %s", path.c_str());
                    }
                }
            }
        }

        ImGui::Separator();
        if (ImGui::MenuItem(ICON_FA_RIGHT_FROM_BRACKET "  Exit"))
            m_running = false;

        ImGui::EndMenu();
    }

    // Edit menu
    if (ImGui::BeginMenu("Edit"))
    {
        if (ImGui::MenuItem(ICON_FA_ROTATE_LEFT "  Undo", "Ctrl+Z", false, m_ctx.history.CanUndo()))
        {
            m_ctx.history.Undo();
            markSceneDirty();
        }
        if (ImGui::MenuItem(ICON_FA_ROTATE_RIGHT "  Redo", "Ctrl+Y", false, m_ctx.history.CanRedo()))
        {
            m_ctx.history.Redo();
            markSceneDirty();
        }

        ImGui::EndMenu();
    }

    // Project menu
    if (ImGui::BeginMenu("Project"))
    {
        if (ImGui::MenuItem(ICON_FA_KEYBOARD "  Input"))
            m_showInputMap = true;

        if (ImGui::MenuItem(ICON_FA_MAGNET "  Physics"))
            m_showPhysicsSettings = true;

        if (ImGui::MenuItem(ICON_FA_DISPLAY "  Resolution"))
            m_showResolutionSettings = true;

        ImGui::Separator();

        const bool building = m_scenePanel && m_scenePanel->IsBuilding();
        if (ImGui::MenuItem(ICON_FA_CODE "  Compile Scripts", "Ctrl+B", false, !building))
            buildScripts(false);
        if (ImGui::MenuItem(ICON_FA_HAMMER "  Build Standalone (Game.exe)", nullptr, false, !building))
            if (m_scenePanel) m_scenePanel->BuildStandaloneGame(false);
        if (ImGui::MenuItem(ICON_FA_ROCKET "  Build & Run Standalone", nullptr, false, !building))
            if (m_scenePanel) m_scenePanel->BuildStandaloneGame(true);

        ImGui::EndMenu();
    }

    // View menu
    if (ImGui::BeginMenu("View"))
    {
        if (ImGui::MenuItem(ICON_FA_LIST "  Hierarchy", nullptr, m_showHierarchy))
            m_showHierarchy = !m_showHierarchy;
        if (ImGui::MenuItem(ICON_FA_SLIDERS "  Inspector", nullptr, m_showInspector))
            m_showInspector = !m_showInspector;
        if (ImGui::MenuItem(ICON_FA_TERMINAL "  Console", nullptr, m_showConsole))
            m_showConsole = !m_showConsole;
        if (ImGui::MenuItem(ICON_FA_FOLDER_OPEN "  Asset Browser", nullptr, m_showAssetBrowser))
            m_showAssetBrowser = !m_showAssetBrowser;
        if (ImGui::MenuItem(ICON_FA_CODE "  Code Editor", nullptr, m_showCodeEditor))
            m_showCodeEditor = !m_showCodeEditor;
        if (ImGui::MenuItem(ICON_FA_TABLE_COLUMNS "  Reset Layout"))
        {
            m_resetLayoutRequested = true;
            m_layoutInitialized = false;
            m_focusAssetBrowserOnce = true;
        }

        ImGui::EndMenu();
    }

    // Help menu
    if (ImGui::BeginMenu("Help"))
    {
        if (ImGui::MenuItem(ICON_FA_BOOK "  Docs"))
        {
            // TODO: open docs site
        }
        if (ImGui::MenuItem(ICON_FA_CIRCLE_INFO "  About"))
            m_showAbout = true;

        ImGui::EndMenu();
    }

    ImGui::EndMainMenuBar();

    // About dialog
    if (m_showAbout)
    {
        ImGui::SetNextWindowSize(ImVec2(440, 240), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowPos(ImVec2(500, 250), ImGuiCond_FirstUseEver);
        if (ImGui::Begin("About##dialog", &m_showAbout))
        {
            ImGui::Text("Nova Engine");
            ImGui::Spacing();
            ImGui::TextDisabled("An ECS based, lightweight game engine.");
            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();
            ImGui::Text("Version: 0.1.0");
            ImGui::Text("Built with ImGui, GLFW, GLAD, Box2D, JoltPhysics");
            ImGui::Spacing();
            if (ImGui::Button("Close", ImVec2(100, 0)))
                m_showAbout = false;
        }
        ImGui::End();
    }
}

void EditorApp::saveActiveScene()
{
    if (!m_ctx.activeSceneRef || !m_sceneSerializer)
    {
        Debug::LogError("Cannot save: no active scene or serializer");
        return;
    }

    // Determine save path
    std::string savePath = m_ctx.activeSceneRef->GetFilePath();
    if (savePath.empty())
        savePath = m_ctx.activeScenePath;
    if (savePath.empty())
    {
        Debug::LogError("No valid save path");
        return;
    }

    // Save the scene
    if (m_sceneSerializer->Save(*m_ctx.activeSceneRef, savePath))
    {
        m_scenePanel->MarkSceneAsSaved();
        Debug::LogInfo("Scene saved to: %s", savePath.c_str());
    }
    else
    {
        Debug::LogError("Failed to save scene to: %s", savePath.c_str());
    }
}

void EditorApp::markSceneDirty()
{
    if (m_ctx.scenePanelRef)
    {
        m_ctx.scenePanelRef->MarkSceneAsDirty();
    }
}

void EditorApp::openProject(const std::string& dir)
{
    if (m_projectOpening || (m_scenePanel && m_scenePanel->IsBuilding()))
        return;

    std::string err;
    m_scripts.Unload();

    if (!m_projects.Open(dir, err)) { m_launcher->SetError(err); return; }

    m_projectOpening = true;
    m_skipNextScriptsReload = true;
    m_scenePanel->BuildScriptsNow([this](bool succeeded)
        {
            finishProjectOpen(succeeded);
        }, true);
}

void EditorApp::finishProjectOpen(bool buildSucceeded)
{
    if (!m_projects.HasProject())
    {
        m_projectOpening = false;
        return;
    }

    const ProjectInfo p = m_projects.Current();

    // Load GameScripts DLL BEFORE opening scene tabs so BehaviorRegistry is populated during scene load
    if (buildSucceeded)
    {
        if (!m_scripts.Load(p))
            Debug::LogWarn("Project built, but GameScripts.dll could not be loaded");
        m_focusAssetBrowserOnce = true;
    }
    else
    {
        Debug::LogWarn("Project opened with build errors; see Build Output");
        m_scenePanel->FocusBuildOutputOnce();
    }

    m_settings.Load(p.root);
    m_inputMapPanel->Reload();
    m_projectSettingsPanel->Reload();

    createDefaultMainScene(p);

    m_scenesPath = p.scenes.string();
    m_ctx.selectedEntity = -1;

    m_assetBrowserPanel->SetRoot(p.root);
    m_scriptWatcher.SetRoot(p.scripts);

    // Try to restore the previous editor session
    loadEditorSession();

    // If no scenes were restored, open the default main scene
    if (!m_scenePanel->HasOpenScenes())
    {
        std::string sceneName = p.mainScene.empty() ? "Main" : p.mainScene;
        std::filesystem::path mainScene = p.scenes / (sceneName + ".nvsn");
        if (std::filesystem::exists(mainScene))
        {
            m_scenePanel->OpenSceneTab(mainScene.string());
        }
        else
        {
            // Fallback: open first .nvsn found
            std::error_code ec;
            if (std::filesystem::exists(p.scenes, ec))
            {
                for (const auto& entry : std::filesystem::directory_iterator(p.scenes, ec))
                {
                    if (entry.path().extension() == ".nvsn")
                    {
                        m_scenePanel->OpenSceneTab(entry.path().string());
                        break;
                    }
                }
            }

            // If still nothing, create a new scene
            if (!m_scenePanel->HasOpenScenes())
                m_scenePanel->NewScene();
        }
    }

    if (m_consolePanel)
        m_consolePanel->SetSuppressLogs(true);
    m_waitingForStartupLogsClear = true;
    m_startupTargetTab = m_scenePanel ? m_scenePanel->GetPendingTabIndex() : -1;
    m_startupWaitFrames = 0;

    m_projectOpening = false;
}

void EditorApp::openScriptInCodeEditor(const std::string& path, int line)
{
    if (!m_codeEditorPanel || path.empty())
        return;

    m_showCodeEditor = true;

    std::error_code ec;
    const std::filesystem::path target(path);
    std::string ext = target.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    std::filesystem::path headerPath;
    std::filesystem::path sourcePath;

    if (ext == ".hpp" || ext == ".h")
    {
        headerPath = target;
        std::filesystem::path candidate = target;
        candidate.replace_extension(".cpp");
        if (std::filesystem::exists(candidate, ec))
            sourcePath = candidate;
    }
    else if (ext == ".cpp" || ext == ".cc" || ext == ".cxx")
    {
        sourcePath = target;
        std::filesystem::path hppCandidate = target;
        hppCandidate.replace_extension(".hpp");
        std::filesystem::path hCandidate = target;
        hCandidate.replace_extension(".h");
        if (std::filesystem::exists(hppCandidate, ec))
            headerPath = hppCandidate;
        else if (std::filesystem::exists(hCandidate, ec))
            headerPath = hCandidate;
    }

    if (!headerPath.empty() && !sourcePath.empty())
    {
        const bool targetIsSource = (ext == ".cpp" || ext == ".cc" || ext == ".cxx");
        m_codeEditorPanel->OpenFile(headerPath, targetIsSource ? 0 : line);
        m_codeEditorPanel->OpenFile(sourcePath, targetIsSource ? line : 0);
        if (!targetIsSource)
            m_codeEditorPanel->OpenFile(headerPath, line);
    }
    else
    {
        m_codeEditorPanel->OpenFile(target, line);
    }
}

void EditorApp::openExternalScript(const std::string& path, int line)
{
    (void)line;
    if (!m_projects.HasProject() || path.empty())
        return;

    const ProjectInfo& project = m_projects.Current();
    const std::filesystem::path absFile = std::filesystem::absolute(path);
    const std::filesystem::path absRoot = std::filesystem::absolute(project.root);

    // Locate Visual Studio's devenv.exe (PATH first, then vswhere)
    auto findDevenv = []() -> std::wstring
    {
        static std::wstring s_cached;
        if (!s_cached.empty() && std::filesystem::exists(s_cached))
            return s_cached;

        wchar_t foundBuf[MAX_PATH] = {};
        if (SearchPathW(nullptr, L"devenv.exe", nullptr, MAX_PATH, foundBuf, nullptr) > 0)
        {
            s_cached = foundBuf;
            return s_cached;
        }

        wchar_t pf86[MAX_PATH] = {};
        const DWORD len = GetEnvironmentVariableW(L"ProgramFiles(x86)", pf86, MAX_PATH);
        if (len > 0 && len < MAX_PATH)
        {
            const std::filesystem::path vswhere =
                std::filesystem::path(pf86) / "Microsoft Visual Studio" / "Installer" / "vswhere.exe";
            if (std::filesystem::exists(vswhere))
            {
                SECURITY_ATTRIBUTES sa{};
                sa.nLength = sizeof(sa);
                sa.bInheritHandle = TRUE;

                HANDLE readPipe = nullptr;
                HANDLE writePipe = nullptr;
                if (CreatePipe(&readPipe, &writePipe, &sa, 0))
                {
                    SetHandleInformation(readPipe, HANDLE_FLAG_INHERIT, 0);

                    STARTUPINFOW si{};
                    si.cb = sizeof(si);
                    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
                    si.hStdOutput = writePipe;
                    si.hStdError = writePipe;
                    si.wShowWindow = SW_HIDE;

                    PROCESS_INFORMATION pi{};
                    std::wstring cmd = L"\"" + vswhere.wstring() +
                        L"\" -latest -products * -property productPath";
                    if (CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE,
                        CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
                    {
                        CloseHandle(writePipe);
                        writePipe = nullptr;

                        std::string out;
                        char buf[512];
                        DWORD bytesRead = 0;
                        while (ReadFile(readPipe, buf, sizeof(buf), &bytesRead, nullptr) && bytesRead > 0)
                            out.append(buf, bytesRead);

                        WaitForSingleObject(pi.hProcess, 3000);
                        CloseHandle(pi.hProcess);
                        CloseHandle(pi.hThread);

                        while (!out.empty() && (out.back() == '\r' || out.back() == '\n' || out.back() == ' '))
                            out.pop_back();
                        if (!out.empty())
                        {
                            std::filesystem::path p(out);
                            if (std::filesystem::exists(p))
                                s_cached = p.wstring();
                        }
                    }

                    if (writePipe) CloseHandle(writePipe);
                    CloseHandle(readPipe);
                }
            }
        }
        return s_cached;
    };

    const std::wstring devenv = findDevenv();
    if (!devenv.empty())
    {
        std::wstring args = L"/Edit \"" + absFile.wstring() + L"\"";
        const INT_PTR res = reinterpret_cast<INT_PTR>(ShellExecuteW(
            nullptr, L"open", devenv.c_str(), args.c_str(),
            absRoot.wstring().c_str(), SW_SHOWNORMAL));
        if (res > 32)
            return;
    }

    // Fallback: open the generated Visual Studio solution if devenv wasn't found directly
    std::filesystem::path sln = project.build / (project.name + ".slnx");
    if (!std::filesystem::exists(sln))
        sln = project.build / (project.name + ".sln");

    if (std::filesystem::exists(sln))
    {
        const INT_PTR slnRes = reinterpret_cast<INT_PTR>(ShellExecuteW(
            nullptr, L"open", std::filesystem::absolute(sln).wstring().c_str(),
            nullptr, absRoot.wstring().c_str(), SW_SHOWNORMAL));
        if (slnRes > 32)
            return;
    }

    Debug::LogWarn("[Scripts] Could not launch Visual Studio for '%s'", absFile.string().c_str());
}

bool EditorApp::createNewScript(const std::filesystem::path& targetDir, const std::string& className, std::string& err)
{
    if (className.empty())
    {
        err = "Class name cannot be empty.";
        return false;
    }

    auto validStart = [](unsigned char c) { return std::isalpha(c) || c == '_'; };
    auto validChar  = [](unsigned char c) { return std::isalnum(c) || c == '_'; };
    if (!validStart(static_cast<unsigned char>(className[0])))
    {
        err = "Class name must start with a letter or '_'.";
        return false;
    }
    for (unsigned char c : className)
    {
        if (!validChar(c))
        {
            err = "Class name may only contain letters, digits, and '_'.";
            return false;
        }
    }

    std::error_code ec;
    std::filesystem::path dir = targetDir;
    if (dir.empty() && m_projects.HasProject())
        dir = m_projects.Current().scripts;

    // Ensure scripts live inside the project's scripts/ tree so CMake compiles them into GameScripts DLL
    if (m_projects.HasProject() && !isPathWithin(m_projects.Current().scripts, dir))
        dir = m_projects.Current().scripts;

    std::filesystem::create_directories(dir, ec);
    if (ec)
    {
        err = "Could not create directory: " + ec.message();
        return false;
    }

    const std::filesystem::path hppPath = dir / (className + ".hpp");
    const std::filesystem::path cppPath = dir / (className + ".cpp");

    if (std::filesystem::exists(hppPath, ec) || std::filesystem::exists(cppPath, ec))
    {
        err = "A script named '" + className + "' already exists in this folder.";
        return false;
    }

    {
        std::ofstream hpp(hppPath, std::ios::binary);
        if (!hpp) { err = "Failed to write " + hppPath.string(); return false; }
        hpp << "#pragma once\n"
            << "#include <Core/Behavior/Behavior.h>\n"
            << "#include <Core/Components/Transform2D.h>\n"
            << "#include <Core/Debug.h>\n\n"
            << "class " << className << " : public Nova::Behavior\n"
            << "{\n"
            << "public:\n"
            << "    float speed = 100.0f;\n"
            << "    bool active = true;\n\n"
            << "    const char* GetName() const override { return \"" << className << "\"; }\n\n"
            << "    NOVA_FIELDS(\n"
            << "        NOVA_FIELD(speed),\n"
            << "        NOVA_FIELD(active)\n"
            << "    )\n\n"
            << "    void OnStart() override\n"
            << "    {\n"
            << "    }\n\n"
            << "    void OnUpdate(float dt) override\n"
            << "    {\n"
            << "        if (!active) return;\n"
            << "    }\n\n"
            << "    void OnDestroy() override\n"
            << "    {\n"
            << "    }\n"
            << "};\n";
    }

    {
        std::ofstream cpp(cppPath, std::ios::binary);
        if (!cpp) { err = "Failed to write " + cppPath.string(); return false; }
        cpp << "#include \"" << className << ".hpp\"\n"
            << "#include <Core/Behavior/BehaviorRegistry.h>\n\n"
            << "REGISTER_BEHAVIOR(" << className << ")\n";
    }

    m_scriptWatcher.NotifyInternalSave(hppPath);
    m_scriptWatcher.NotifyInternalSave(cppPath);
    if (m_assetBrowserPanel)
        m_assetBrowserPanel->Refresh();

    // Reconfigure + compile GameScripts DLL so the new script is added to the build and registered immediately
    if (m_scenePanel)
        m_scenePanel->RequestScriptBuild(true);

    openScriptInCodeEditor(hppPath.string(), 1);

    Debug::LogInfo("[Scripts] Created script '%s' in %s", className.c_str(), dir.string().c_str());
    return true;
}

void EditorApp::drawNewScriptModal()
{
    if (m_openNewScriptModal)
    {
        ImGui::OpenPopup("New Script##NovaNewScript");
        m_openNewScriptModal = false;
    }

    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal("New Script##NovaNewScript", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        return;

    ImGui::Text("Create a new C++ Behavior script (registered automatically):");
    ImGui::Spacing();

    ImGui::SetNextItemWidth(320.0f);
    if (ImGui::IsWindowAppearing())
        ImGui::SetKeyboardFocusHere();
    const bool enterPressed = ImGui::InputTextWithHint("##scriptClassName", "ClassName (e.g. PlayerController)",
        m_newScriptName, sizeof(m_newScriptName), ImGuiInputTextFlags_EnterReturnsTrue);

    ImGui::TextDisabled("Folder: %s", m_newScriptDir.c_str());

    if (!m_newScriptError.empty())
    {
        ImGui::Spacing();
        ImGui::TextColored(Theme::ErrorColor(), "%s", m_newScriptError.c_str());
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    if (ImGui::Button("Create", ImVec2(110, 0)) || enterPressed)
    {
        std::string err;
        if (createNewScript(m_newScriptDir, m_newScriptName, err))
        {
            m_newScriptError.clear();
            ImGui::CloseCurrentPopup();
        }
        else
        {
            m_newScriptError = err;
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel", ImVec2(110, 0)))
    {
        m_newScriptError.clear();
        ImGui::CloseCurrentPopup();
    }

    ImGui::EndPopup();
}

void EditorApp::openProjectSolution(const ProjectInfo& project)
{
    const std::filesystem::path solution = project.build / (project.name + ".slnx");
    if (!std::filesystem::exists(solution))
    {
        Debug::LogWarn("Project solution was not generated: %s", solution.string().c_str());
        return;
    }

    const std::wstring solutionPath = std::filesystem::absolute(solution).wstring();
    const std::wstring workingDirectory = std::filesystem::absolute(project.root).wstring();
    const INT_PTR result = reinterpret_cast<INT_PTR>(ShellExecuteW(
        nullptr, L"open", solutionPath.c_str(), nullptr,
        workingDirectory.c_str(), SW_SHOWNORMAL));
    if (result <= 32)
        Debug::LogWarn("Could not open project solution with the system handler: %s",
            solution.string().c_str());
}

void EditorApp::closeProject()
{
    if (m_projectOpening || (m_scenePanel && m_scenePanel->IsBuilding()))
    {
        Debug::LogWarn("Wait for the current build to finish before closing the project");
        return;
    }

    if (m_ctx.IsPlaying() && m_scenePanel)
        m_scenePanel->Stop();

    if (m_projects.HasProject())
        saveEditorSession();

    m_ctx.history.Clear();

    if (m_scenePanel)
        m_scenePanel->CloseAllScenes();

    if (m_codeEditorPanel)
        m_codeEditorPanel->CloseAll();
    m_scriptWatcher.Clear();
    m_ctx.diagnostics.clear();

    m_scripts.Unload();
    m_projects.Close();
    m_settings.Clear();
    m_ctx.selectedEntity = -1;
    m_focusAssetBrowserOnce = false;
    m_waitingForStartupLogsClear = false;
    m_startupTargetTab = -1;
    m_startupWaitFrames = 0;
    if (m_consolePanel)
        m_consolePanel->SetSuppressLogs(true);
}

void EditorApp::buildScripts(bool forceConfigure)
{
    if (!m_projects.HasProject() || !m_scenePanel)
        return;

    Debug::LogInfo("[Scripts] Building GameScripts DLL...");
    m_scenePanel->BuildScriptsNow(nullptr, forceConfigure);
}

void EditorApp::reloadScriptsFromDisk()
{
    if (!m_projects.HasProject())
        return;

    ECS* ecs = Services::Fetch<ECS>();
    auto scriptSys = ecs ? ecs->GetSystem<ScriptSystem>() : nullptr;

    // 1. Capture live exposed field values from all active behaviors BEFORE unloading old DLL
    if (scriptSys)
        scriptSys->CaptureAllFields();

    // 2. Unload old DLL (destroys behavior instances via onBeforeUnload, unregisters factories, FreeLibrary)
    m_scripts.Unload();

    // 3. Load newly compiled GameScripts DLL and re-instantiate behaviors with preserved exposed fields
    if (m_scripts.Load(m_projects.Current()))
    {
        if (scriptSys)
            scriptSys->InstantiateAllBehaviors();

        Debug::LogInfo("[Hot Reload] Scripts reloaded%s (%zu registered behavior%s).",
            m_ctx.IsPlaying() ? " while playing" : "",
            m_scripts.GetRegisteredBehaviors().size(),
            m_scripts.GetRegisteredBehaviors().size() == 1 ? "" : "s");
    }
    else
    {
        Debug::LogError("[Hot Reload] Built, but failed to load GameScripts DLL.");
    }
}

void EditorApp::applyProjectSettingsToRuntime()
{
    if (m_settings.IsLoaded())
    {
        const auto& w = m_settings.Window();
        m_runtime.SetGameViewportConfig(w.width, w.height, w.stretchMode);
    }

    if (InputMap* input = Services::Fetch<InputMap>())
    {
        input->ClearBindings();
        for (const auto& binding : m_settings.Input())
        {
            if (!binding.action.empty() && binding.key >= 0)
                input->Bind(binding.action, binding.key);
        }
    }

    if (ECS* ecs = Services::Fetch<ECS>())
    {
        if (auto phys = ecs->GetSystem<RigidBodySystem2D>())
        {
            const auto& p = m_settings.Physics();
            phys->SetGravity(Vector2(p.gravityX, p.gravityY));
            phys->SetSubStepCount(p.subStepCount);
            phys->SetEnableSleeping(p.enableSleeping);
            phys->SetEnableContinuous(p.enableContinuous);
        }
    }
}

void EditorApp::createDefaultMainScene(
    const ProjectInfo& project)
{
    std::string sceneName = project.mainScene.empty() ? "Main" : project.mainScene;
    const std::filesystem::path mainPath =
        project.scenes / (sceneName + ".nvsn");

    if (std::filesystem::exists(mainPath))
        return;

    Scene mainScene(sceneName);
    mainScene.SetFilePath(mainPath.string());

    if (!m_sceneSerializer->Save(
        mainScene,
        mainPath.string()))
    {
        Debug::LogError(
            "Failed to create default %s.nvsn", sceneName.c_str());
    }
}

void EditorApp::saveEditorSession()
{
    if (!m_projects.HasProject() || !m_scenePanel)
        return;

    const ProjectInfo& p = m_projects.Current();
    std::filesystem::path sessionPath = p.root / ".nova_session.json";

    Json session = Json::Object();
    session["version"] = 1;

    const auto openScenePaths = m_scenePanel->GetOpenScenePaths();
    std::vector<std::string> scenePaths;
    int activeTab = -1;
    const int currentActiveTab = m_scenePanel->GetActiveTabIndex();
    for (size_t i = 0; i < openScenePaths.size(); i++)
    {
        if (!isPathWithin(p.root, openScenePaths[i]))
            continue;

        if (static_cast<int>(i) == currentActiveTab)
            activeTab = static_cast<int>(scenePaths.size());
        scenePaths.push_back(openScenePaths[i]);
    }

    session["openScenes"] = scenePaths;
    session["activeTab"] = activeTab;

    session.SaveToFile(sessionPath.string(), 2);
}

void EditorApp::loadEditorSession()
{
    if (!m_projects.HasProject() || !m_scenePanel)
        return;

    const ProjectInfo& p = m_projects.Current();
    std::filesystem::path sessionPath = p.root / ".nova_session.json";

    if (!std::filesystem::exists(sessionPath))
        return;

    ContentLoader* loader = Services::Fetch<ContentLoader>();
    const Json* sessionPtr = loader ? loader->LoadJson(sessionPath.string(), true) : nullptr;
    if (!sessionPtr || !sessionPtr->IsObject())
    {
        Debug::LogWarn("Failed to restore editor session: %s", sessionPath.string().c_str());
        return;
    }

    const Json& session = *sessionPtr;

    if (session.Contains("openScenes") && session["openScenes"].IsArray())
    {
        for (const auto& path : session["openScenes"])
        {
            if (!path.IsString())
                continue;

            std::string scenePath = path.AsString();
            if (!isPathWithin(p.root, scenePath))
            {
                Debug::LogWarn("Ignoring scene outside the current project: %s", scenePath.c_str());
                continue;
            }

            if (std::filesystem::exists(scenePath))
            {
                m_scenePanel->OpenSceneTab(scenePath);
            }
        }
    }

    if (session.Contains("activeTab") && session["activeTab"].IsInt())
    {
        int activeIdx = session["activeTab"].AsInt();
        m_scenePanel->SetActiveTab(activeIdx);
    }
}