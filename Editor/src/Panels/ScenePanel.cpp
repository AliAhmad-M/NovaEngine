#include <Editor/Panels/ScenePanel.h>
#include <Editor/Theme.h>
#include <Editor/EditorIcons.h>
#include <Editor/Scene/SceneSerializer.h>
#include <Editor/Project/ProjectManager.h>
#include <Editor/Project/ProjectSettings.h>
#include <Core/Services.h>
#include <Core/Components.h>
#include <Platform/Window.h>
#include <Physics/Components.h>
#include <World/Components.h>
#include <cstdio>
#include <cmath>
#include <algorithm>
#include <filesystem>
#include <glad/glad.h>
#if defined(APIENTRY)
#undef APIENTRY
#endif
#include <Windows.h>
#include <shellapi.h>
#include <memory>

using namespace Nova;
using namespace Nova::Editor;

static void removeTemp(SceneTab& tab)
{
    if (tab.tempPath.empty()) return;
    std::error_code ec;
    std::filesystem::remove(tab.tempPath, ec);
    tab.tempPath.clear();
}

struct GizmoState
{
    Transform2D local;
    WorldTransform2D world;
};

static bool       s_gizmoDragging = false;
static EntityID   s_gizmoEntity{};
static Scene* s_gizmoScene = nullptr;
static GizmoState s_gizmoBefore{};

static void applyGizmoState(ECS* ecs, EntityID id, const GizmoState& s)
{
    if (!ecs->EntityExists(id)) return;
    if (auto* t = ecs->GetComponent<Transform2D>(id)) *t = s.local;
    if (auto* w = ecs->GetComponent<WorldTransform2D>(id)) *w = s.world;
}
void ScenePanel::createFBO(int w, int h)
{
    m_vpWidth = w;
    m_vpHeight = h;

    glGenFramebuffers(1, &m_fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);

    glGenTextures(1, &m_colorTex);
    glBindTexture(GL_TEXTURE_2D, m_colorTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_colorTex, 0);

    glGenRenderbuffers(1, &m_depthRbo);
    glBindRenderbuffer(GL_RENDERBUFFER, m_depthRbo);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, w, h);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, m_depthRbo);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void ScenePanel::resizeFBO(int w, int h)
{
    destroyFBO();
    createFBO(w, h);
}

void ScenePanel::destroyFBO()
{
    if (m_depthRbo) { glDeleteRenderbuffers(1, &m_depthRbo); m_depthRbo = 0; }
    if (m_colorTex) { glDeleteTextures(1, &m_colorTex);      m_colorTex = 0; }
    if (m_fbo) { glDeleteFramebuffers(1, &m_fbo);        m_fbo = 0; }
    m_vpWidth = m_vpHeight = 0;
}

void ScenePanel::buildAndRunGame()
{
    if (m_building)
        return;

    // Save scene before building
    if (m_ctxRef->onSaveScene)
        m_ctxRef->onSaveScene();

    m_focusBuildOutputOnce = true;
    if (!BuildOnly([this](bool succeeded)
        {
            if (succeeded)
                launchBuiltGame();
        }))
    {
        appendBuildLog("[ERROR] A build is already running or no project is open.\n");
    }
}

bool ScenePanel::BuildOnly(std::function<void(bool)> onComplete)
{
    return startBuild(false, std::move(onComplete));
}

void ScenePanel::BuildScriptsNow(std::function<void(bool)> onComplete)
{
    if (m_building || m_scriptBuildPending)
    {
        m_scriptBuildPending = true;
        m_scriptBuildDue = std::chrono::steady_clock::now();
        if (onComplete)
            m_scriptBuildCompletions.push_back(std::move(onComplete));
        return;
    }

    startBuild(true, std::move(onComplete));
}

void ScenePanel::RequestScriptBuild()
{
    m_scriptBuildPending = true;
    m_scriptBuildDue = std::chrono::steady_clock::now() + std::chrono::milliseconds(400);
}

void ScenePanel::PollBuild()
{
    bool ready = false;
    bool succeeded = false;
    {
        std::lock_guard<std::mutex> lock(m_buildResultMutex);
        ready = m_buildResultReady;
        succeeded = m_buildResultSucceeded;
        m_buildResultReady = false;
    }

    if (ready)
    {
        if (m_buildThread.joinable())
            m_buildThread.join();
        m_building = false;

        auto completion = std::move(m_buildCompletion);
        if (completion)
            completion(succeeded);
    }

    if (!m_building && m_scriptBuildPending &&
        std::chrono::steady_clock::now() >= m_scriptBuildDue)
    {
        m_scriptBuildPending = false;
        auto callbacks = std::move(m_scriptBuildCompletions);
        m_scriptBuildCompletions.clear();
        startBuild(true, [callbacks = std::move(callbacks)](bool buildSucceeded)
            {
                for (const auto& callback : callbacks)
                    if (callback) callback(buildSucceeded);
            });
    }
}

void ScenePanel::appendBuildLog(const std::string& text)
{
    std::lock_guard<std::mutex> lock(m_buildLogMutex);
    m_buildLog += text;
    m_buildLogScrollToBottom = true;
}

std::string ScenePanel::GetLastBuildLogLine()
{
    std::lock_guard<std::mutex> lock(m_buildLogMutex);

    const size_t end = m_buildLog.find_last_not_of(" \r\n");
    if (end == std::string::npos)
        return {};

    size_t start = m_buildLog.find_last_of('\n', end);
    start = (start == std::string::npos) ? 0 : start + 1;
    return m_buildLog.substr(start, end - start + 1);
}

void ScenePanel::DrawBuildOutput()
{
    drawBuildLog();
}

void ScenePanel::launchBuiltGame()
{
    ProjectManager* pm = Services::Fetch<ProjectManager>();
    if (!pm || !pm->HasProject()) return;

    const ProjectInfo project = pm->Current();
    const std::filesystem::path root = std::filesystem::absolute(project.root);
    const std::filesystem::path exePath =
        std::filesystem::absolute(project.build) / "bin" / "Release" / "Game.exe";

    STARTUPINFOA startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    std::string command = "\"" + exePath.string() + "\"";

    if (!CreateProcessA(nullptr, command.data(), nullptr, nullptr, FALSE,
        CREATE_NEW_CONSOLE, nullptr, root.string().c_str(), &startup, &process))
    {
        appendBuildLog("[ERROR] Failed to launch Game.exe. Error code: " +
            std::to_string(GetLastError()) + "\n");
        return;
    }

    CloseHandle(process.hProcess);
    CloseHandle(process.hThread);
    appendBuildLog("Launching: " + exePath.string() + "\n");
}

bool ScenePanel::startBuild(bool scriptsOnly, std::function<void(bool)> onComplete)
{
    if (m_building)
        return false;

    ProjectManager* pm = Services::Fetch<ProjectManager>();
    if (!pm || !pm->HasProject())
        return false;

    if (m_buildThread.joinable())
        m_buildThread.join();

    const ProjectInfo project = pm->Current();
    const std::filesystem::path root = std::filesystem::absolute(project.root);
    const std::filesystem::path buildDir = std::filesystem::absolute(project.build);
    const std::filesystem::path sdkDir = std::filesystem::absolute(ProjectManager::SdkDir());
    const std::filesystem::path exePath = buildDir / "bin" / "Release" / "Game.exe";
    const std::string configuration = "Release";

    m_building = true;
    m_buildCompletion = std::move(onComplete);
    {
        std::lock_guard<std::mutex> lock(m_buildLogMutex);
        m_buildLog = scriptsOnly ? "Nova GameScripts Build Started\n" : "Nova Game Build Started\n";
        m_buildLog += "Project: " + root.string() + "\n";
        m_buildLog += "Output: " + buildDir.string() + "\n\n";
        m_buildLogScrollToBottom = true;
    }
    {
        std::lock_guard<std::mutex> lock(m_buildResultMutex);
        m_buildResultReady = false;
        m_buildResultSucceeded = false;
    }

    m_buildThread = std::thread(
        [this,
        scriptsOnly,
        root,
        buildDir,
        sdkDir,
        exePath,
        configuration]()
        {
            auto finishBuild = [this](bool succeeded)
                {
                    {
                        std::lock_guard<std::mutex> lock(m_buildResultMutex);
                        m_buildResultSucceeded = succeeded;
                        m_buildResultReady = true;
                    }
                };

            auto appendLog =
                [this](const std::string& text)
                {
                    std::lock_guard<std::mutex> lock(
                        m_buildLogMutex);

                    m_buildLog += text;
                    m_buildLogScrollToBottom = true;
                };

            // Configure the project

            std::string configureCmd =
                "cmake"
                " -S \"" + root.string() + "\""
                " -B \"" + buildDir.string() + "\""
                " -DNOVA_SDK_DIR=\"" + sdkDir.string() + "\"";

            appendLog(
                "\n[Configure]\n" +
                configureCmd +
                "\n\n");

            {
                SECURITY_ATTRIBUTES sa{};
                sa.nLength =
                    sizeof(sa);
                sa.bInheritHandle = TRUE;

                HANDLE hRead = nullptr;
                HANDLE hWrite = nullptr;

                if (!CreatePipe(
                    &hRead,
                    &hWrite,
                    &sa,
                    0))
                {
                    appendLog(
                        "[ERROR] Failed to create pipe.\n");

                    finishBuild(false);
                    return;
                }

                SetHandleInformation(
                    hRead,
                    HANDLE_FLAG_INHERIT,
                    0);

                STARTUPINFOA si{};
                si.cb = sizeof(si);
                si.hStdOutput = hWrite;
                si.hStdError = hWrite;
                si.dwFlags =
                    STARTF_USESTDHANDLES |
                    STARTF_USESHOWWINDOW;
                si.wShowWindow = SW_HIDE;

                PROCESS_INFORMATION pi{};

                std::string cmdLine =
                    configureCmd;

                bool launched =
                    CreateProcessA(
                        nullptr,
                        cmdLine.data(),
                        nullptr,
                        nullptr,
                        TRUE,
                        CREATE_NO_WINDOW,
                        nullptr,
                        root.string().c_str(),
                        &si,
                        &pi);

                CloseHandle(hWrite);

                if (!launched)
                {
                    appendLog(
                        "[ERROR] Failed to run CMake configure.\n");

                    CloseHandle(hRead);
                    finishBuild(false);
                    return;
                }

                char buffer[512];
                DWORD bytesRead = 0;

                while (ReadFile(
                    hRead,
                    buffer,
                    sizeof(buffer) - 1,
                    &bytesRead,
                    nullptr) &&
                    bytesRead > 0)
                {
                    buffer[bytesRead] = '\0';
                    appendLog(buffer);
                }

                CloseHandle(hRead);

                WaitForSingleObject(
                    pi.hProcess,
                    INFINITE);

                DWORD exitCode = 0;

                GetExitCodeProcess(
                    pi.hProcess,
                    &exitCode);

                CloseHandle(pi.hProcess);
                CloseHandle(pi.hThread);

                if (exitCode != 0)
                {
                    appendLog(
                        "\n[ERROR] CMake configure failed.\n");

                    finishBuild(false);
                    return;
                }
            }

            // Build the requested target. CMake keeps this incremental.

            std::string buildCmd =
                "cmake"
                " --build \"" +
                buildDir.string() +
                "\""
                " --config " +
                configuration;
            if (scriptsOnly)
                buildCmd += " --target GameScripts";

            appendLog(
                "\n[Build]\n" +
                buildCmd +
                "\n\n");

            {
                SECURITY_ATTRIBUTES sa{};
                sa.nLength =
                    sizeof(sa);
                sa.bInheritHandle = TRUE;

                HANDLE hRead = nullptr;
                HANDLE hWrite = nullptr;

                if (!CreatePipe(
                    &hRead,
                    &hWrite,
                    &sa,
                    0))
                {
                    appendLog(
                        "[ERROR] Failed to create pipe.\n");

                    finishBuild(false);
                    return;
                }

                SetHandleInformation(
                    hRead,
                    HANDLE_FLAG_INHERIT,
                    0);

                STARTUPINFOA si{};
                si.cb = sizeof(si);
                si.hStdOutput = hWrite;
                si.hStdError = hWrite;
                si.dwFlags =
                    STARTF_USESTDHANDLES |
                    STARTF_USESHOWWINDOW;
                si.wShowWindow = SW_HIDE;

                PROCESS_INFORMATION pi{};

                std::string cmdLine =
                    buildCmd;

                bool launched =
                    CreateProcessA(
                        nullptr,
                        cmdLine.data(),
                        nullptr,
                        nullptr,
                        TRUE,
                        CREATE_NO_WINDOW,
                        nullptr,
                        root.string().c_str(),
                        &si,
                        &pi);

                CloseHandle(hWrite);

                if (!launched)
                {
                    appendLog(
                        "[ERROR] Failed to run CMake build.\n");

                    CloseHandle(hRead);
                    finishBuild(false);
                    return;
                }

                char buffer[512];
                DWORD bytesRead = 0;

                while (ReadFile(
                    hRead,
                    buffer,
                    sizeof(buffer) - 1,
                    &bytesRead,
                    nullptr) &&
                    bytesRead > 0)
                {
                    buffer[bytesRead] = '\0';
                    appendLog(buffer);
                }

                CloseHandle(hRead);

                WaitForSingleObject(
                    pi.hProcess,
                    INFINITE);

                DWORD exitCode = 0;

                GetExitCodeProcess(
                    pi.hProcess,
                    &exitCode);

                CloseHandle(pi.hProcess);
                CloseHandle(pi.hThread);

                if (exitCode != 0)
                {
                    appendLog(
                        "\nBuild FAILED.\n");

                    finishBuild(false);
                    return;
                }
            }

            if (!scriptsOnly && !std::filesystem::exists(exePath))
            {
                appendLog(
                    "\n[ERROR] Build succeeded but "
                    "Game.exe was not found at:\n" +
                    exePath.string() +
                    "\n");

                finishBuild(false);
                return;
            }

            if (!scriptsOnly)
            {
                appendLog("\nBuild Succeeded.\n");

                // Copy vcpkg DLLs next to Game.exe
                std::error_code cec;
                for (const auto& triplet :
                    std::filesystem::directory_iterator(sdkDir / "vcpkg_installed", cec))
                {
                    const auto binDir = triplet.path() / "bin";
                    if (!std::filesystem::is_directory(binDir, cec))
                        continue;

                    for (const auto& f : std::filesystem::directory_iterator(binDir, cec))
                    {
                        if (f.path().extension() == ".dll")
                            std::filesystem::copy_file(
                                f.path(),
                                exePath.parent_path() / f.path().filename(),
                                std::filesystem::copy_options::skip_existing,
                                cec);
                    }
                }
            }
            else
                appendLog("\nGameScripts Build Succeeded.\n");

            finishBuild(true);
        });
    return true;
}

void ScenePanel::drawBuildLog()
{
    ImGui::SetNextWindowSize(ImVec2(700, 400), ImGuiCond_FirstUseEver);
    if (m_focusBuildOutputOnce)
    {
        ImGui::SetNextWindowFocus();
        m_focusBuildOutputOnce = false;
    }

    if (!ImGui::Begin(NOVA_WIN_BUILD_OUTPUT))
    {
        ImGui::End();
        return;
    }

    if (m_building)
    {
        ImGui::TextColored(Theme::WarnColor(), ICON_FA_SPINNER "  Building...");
        ImGui::SameLine();
    }
    else
    {
        ImGui::TextDisabled(ICON_FA_CIRCLE_CHECK "  Idle");
        ImGui::SameLine();
    }

    if (ImGui::SmallButton(ICON_FA_TRASH_CAN "  Clear"))
    {
        std::lock_guard<std::mutex> lock(m_buildLogMutex);
        m_buildLog.clear();
    }

    ImGui::Separator();

    ImGui::BeginChild("##buildlog_scroll", ImVec2(0, 0), false, ImGuiWindowFlags_HorizontalScrollbar);

    bool scrollToBottom = false;
    {
        std::lock_guard<std::mutex> lock(m_buildLogMutex);
        ImGui::TextUnformatted(m_buildLog.c_str());
        scrollToBottom = m_buildLogScrollToBottom;
        m_buildLogScrollToBottom = false;
    }

    if (scrollToBottom)
    {
        ImGui::SetScrollHereY(1.0f);
    }

    ImGui::EndChild();
    ImGui::End();
}

// Icon-only button. ImGui centers text by the font's line box, so icons of
// different shapes land a pixel or two off. This centers the glyph's own bounds.
static bool iconButton(const char* icon, const ImVec2& size)
{
    ImGui::PushID(icon);
    const bool clicked = ImGui::Button("##icon", size);
    ImGui::PopID();

    // Decode the first UTF-8 codepoint of the icon string
    const unsigned char* c = reinterpret_cast<const unsigned char*>(icon);
    unsigned int cp = c[0];
    if      ((cp & 0xE0) == 0xC0) cp = ((cp & 0x1F) << 6)  |  (c[1] & 0x3F);
    else if ((cp & 0xF0) == 0xE0) cp = ((cp & 0x0F) << 12) | ((c[1] & 0x3F) << 6) | (c[2] & 0x3F);
    else if ((cp & 0xF8) == 0xF0) cp = ((cp & 0x07) << 18) | ((c[1] & 0x3F) << 12) | ((c[2] & 0x3F) << 6) | (c[3] & 0x3F);

    ImFont* font = ImGui::GetFont();
    const float fontSize = ImGui::GetFontSize();
    const ImVec2 rMin = ImGui::GetItemRectMin();
    const ImVec2 rMax = ImGui::GetItemRectMax();
    if (const ImFontGlyph* g = font->FindGlyphNoFallback(static_cast<ImWchar>(cp)))
    {
        const float scale = fontSize / font->FontSize;
        const float gw = (g->X1 - g->X0) * scale;
        const float gh = (g->Y1 - g->Y0) * scale;
        const ImVec2 pos(std::floor((rMin.x + rMax.x - gw) * 0.5f - g->X0 * scale),
                         std::floor((rMin.y + rMax.y - gh) * 0.5f - g->Y0 * scale));
        ImGui::GetWindowDrawList()->AddText(font, fontSize, pos, ImGui::GetColorU32(ImGuiCol_Text), icon);
    }
    return clicked;
}

void ScenePanel::drawTabBar()
{
    if (m_sceneTabs.empty()) return;

    ImGuiTabBarFlags tabFlags = ImGuiTabBarFlags_Reorderable |
        ImGuiTabBarFlags_AutoSelectNewTabs |
        ImGuiTabBarFlags_FittingPolicyScroll;

    if (!ImGui::BeginTabBar("##SceneTabs", tabFlags)) return;

    for (int i = 0; i < (int)m_sceneTabs.size(); i++)
    {
        SceneTab& tab = m_sceneTabs[i];

        char label[256];
        std::snprintf(label, sizeof(label), "%s###tab%d", tab.name.c_str(), i);

        ImGuiTabItemFlags itemFlags = ImGuiTabItemFlags_None;
        if (tab.isDirty)
            itemFlags |= ImGuiTabItemFlags_UnsavedDocument;
        if (m_tabToSelect == i)
        {
            itemFlags |= ImGuiTabItemFlags_SetSelected;
            m_tabToSelect = -1;
        }

        bool open = true;
        if (ImGui::BeginTabItem(label, &open, itemFlags))
        {
            if (m_activeTab != i)
            {
                m_activeTab = i;
                onTabChanged(i);
            }

            if (!tab.filePath.empty())
            {
                m_ctxRef->activeScenePath = tab.filePath;
            }
            else
            {
                m_ctxRef->activeScenePath.clear();
            }
            m_ctxRef->activeSceneRef = tab.scene.get();
            ImGui::EndTabItem();
        }

        if (!open)
        {
            if (tab.isDirty)
            {
                m_pendingClose = i;
                m_openClosePopup = true;
            }
            else
            {
                closeScene(i);
                break;
            }
        }
    }

    ImGui::EndTabBar();
    drawClosePrompt();
}

void ScenePanel::drawSceneToolBar()
{
    constexpr float kBtnH = 28.0f;   // CHANGED: one height for every item
    constexpr float kIconW = 32.0f;

    // CHANGED: vertical padding 0 so the explicit height controls the size
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 0.0f));

    auto toolBtn = [&](const char* label, bool active, const char* tooltip)
        {
            if (active)
            {
                ImGui::PushStyleColor(ImGuiCol_Button, Theme::AccentFill());
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Theme::AccentFillHover());
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, Theme::AccentFillActive());
                ImGui::PushStyleColor(ImGuiCol_Text, Theme::OnAccent());
            }

            const bool clicked = iconButton(label, ImVec2(kIconW, kBtnH));

            if (active)
                ImGui::PopStyleColor(4);

            if (tooltip && ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", tooltip);

            return clicked;
        };

    auto toggleBtn = [&](const char* label, bool& value, const char* tooltip)
        {
            if (value)
            {
                ImGui::PushStyleColor(ImGuiCol_Button, Theme::AccentSoft());
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Theme::Rgb(66, 133, 244, 0.16f));
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, Theme::Rgb(66, 133, 244, 0.16f));
                ImGui::PushStyleColor(ImGuiCol_Text, Theme::AccentText());
            }
            else
            {
                // Hover stays dark so the dim icon keeps 7:1 contrast
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Theme::Rgb(255, 255, 255, 0.06f));
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, Theme::Rgb(255, 255, 255, 0.06f));
                ImGui::PushStyleColor(ImGuiCol_Text, Theme::TextDim());
            }

            if (iconButton(label, ImVec2(kIconW, kBtnH)))
                value = !value;
            ImGui::PopStyleColor(4);

            if (tooltip && ImGui::IsItemHovered())
                ImGui::SetTooltip("%s (%s)", tooltip, value ? "on" : "off");
        };

    auto groupSeparator = [&]()
        {
            ImGui::SameLine(0.0f, 10.0f);
            const ImVec2 p = ImGui::GetCursorScreenPos();
            ImGui::GetWindowDrawList()->AddLine(ImVec2(p.x, p.y + 4.0f), ImVec2(p.x, p.y + kBtnH - 4.0f),
                Theme::U32(Theme::Border()), 1.0f);
            ImGui::Dummy(ImVec2(1.0f, kBtnH));                 // CHANGED: same height
            ImGui::SameLine(0.0f, 10.0f);
        };

    if (toolBtn(ICON_FA_ARROWS_UP_DOWN_LEFT_RIGHT, m_gizmoOp == ImGuizmo::TRANSLATE, "Translate (W)"))
        m_gizmoOp = ImGuizmo::TRANSLATE;
    ImGui::SameLine(0.0f, 2.0f);
    if (toolBtn(ICON_FA_ROTATE, m_gizmoOp == ImGuizmo::ROTATE, "Rotate (E)"))
        m_gizmoOp = ImGuizmo::ROTATE;
    ImGui::SameLine(0.0f, 2.0f);
    if (toolBtn(ICON_FA_UP_RIGHT_AND_DOWN_LEFT_FROM_CENTER, m_gizmoOp == ImGuizmo::SCALE, "Scale (R)"))
        m_gizmoOp = ImGuizmo::SCALE;

    ImGui::SameLine(0.0f, 6.0f);

    bool isLocal = (m_gizmoMode == ImGuizmo::LOCAL);
    if (ImGui::Button(isLocal ? ICON_FA_CUBE "  Local" : ICON_FA_GLOBE "  World", ImVec2(88.0f, kBtnH))) // CHANGED
        m_gizmoMode = isLocal ? ImGuizmo::WORLD : ImGuizmo::LOCAL;
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Toggle Local/World space coordinate system");

    groupSeparator();
    toggleBtn(ICON_FA_BORDER_ALL, m_showGrid, "Show grid");
    ImGui::SameLine(0.0f, 2.0f);
    toggleBtn(ICON_FA_MAGNET, m_showPhysicsDebug, "Show rigid body colliders");
    ImGui::SameLine(0.0f, 2.0f);
    toggleBtn(ICON_FA_VIDEO, m_showCameraBounds, "Show camera viewport and bounds");

    groupSeparator();
    if (ImGui::Button(ICON_FA_FILE_CIRCLE_PLUS "  New Scene", ImVec2(0.0f, kBtnH))) // CHANGED
        NewScene();

    const char* buildLabel = m_building ? ICON_FA_SPINNER "  Building..." : ICON_FA_PLAY "  Build & Run";
    const char* compileLabel = m_building ? ICON_FA_SPINNER "  Compiling..." : ICON_FA_CODE "  Compile Scripts";
    const ImGuiStyle& st = ImGui::GetStyle();
    const float buildW = ImGui::CalcTextSize(buildLabel).x + st.FramePadding.x * 2.0f;
    const float compileW = ImGui::CalcTextSize(compileLabel).x + st.FramePadding.x * 2.0f;
    const float rightX = ImGui::GetWindowContentRegionMax().x - buildW - compileW - st.ItemSpacing.x;
    // Stay on this line first, then read the cursor: reading it before SameLine
    // gives the start of the next line and lets the buttons overlap New Scene.
    ImGui::SameLine(0.0f, 20.0f);
    ImGui::SetCursorPosX(std::max(rightX, ImGui::GetCursorPosX()));

    ImGui::BeginDisabled(m_building);
    if (ImGui::Button(compileLabel, ImVec2(compileW, kBtnH)))   // CHANGED
        BuildScriptsNow();
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Button, Theme::Success());
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Theme::SuccessHover());
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, Theme::SuccessActive());
    ImGui::PushStyleColor(ImGuiCol_Text, Theme::OnAccent());
    if (ImGui::Button(buildLabel, ImVec2(buildW, kBtnH)))       // CHANGED
        buildAndRunGame();
    ImGui::PopStyleColor(4);
    ImGui::EndDisabled();

    ImGui::PopStyleVar();

    if (!ImGui::GetIO().WantTextInput)
    {
        if (ImGui::IsKeyPressed(ImGuiKey_W)) m_gizmoOp = ImGuizmo::TRANSLATE;
        if (ImGui::IsKeyPressed(ImGuiKey_E)) m_gizmoOp = ImGuizmo::ROTATE;
        if (ImGui::IsKeyPressed(ImGuiKey_R)) m_gizmoOp = ImGuizmo::SCALE;
    }
}

void ScenePanel::drawGrid()
{
    ImDrawList* dl      = ImGui::GetWindowDrawList();
    ImVec2      origin  = ImGui::GetItemRectMin();
    ImVec2      size    = ImGui::GetItemRectSize();

    float   zoom = m_editorCamera.GetZoom();
    Vector2 off = m_editorCamera.GetOffset();

    float step = (float)m_gridSize * zoom;
    if (step < 4.0f) return;

    float phaseX = std::fmod(off.x * zoom, step);
    float phaseY = std::fmod(off.y * zoom, step);
    if (phaseX < 0.0f) phaseX += step;
    if (phaseY < 0.0f) phaseY += step;

    ImU32 lineColor = IM_COL32(255, 255, 255, 30);

    for (float x = origin.x - phaseX; x <= origin.x + size.x; x += step)
    {
        if (x < origin.x) continue;
        float worldX = off.x + (x - origin.x) / zoom;
        bool  isYAxis = (std::abs(worldX) < 0.5f / zoom);
        ImU32 col = isYAxis ? IM_COL32(140, 196, 120, 200) : lineColor;
        float thick = isYAxis ? 2.0f : 1.0f;
        dl->AddLine(ImVec2(x, origin.y), ImVec2(x, origin.y + size.y), col, thick);
    }

    for (float y = origin.y - phaseY; y <= origin.y + size.y; y += step)
    {
        if (y < origin.y) continue;
        float worldY = off.y + (y - origin.y) / zoom;
        bool  isXAxis = (std::abs(worldY) < 0.5f / zoom);
        ImU32 col = isXAxis ? IM_COL32(255, 100, 100, 200) : lineColor;
        float thick = isXAxis ? 2.0f : 1.0f;
        dl->AddLine(ImVec2(origin.x, y), ImVec2(origin.x + size.x, y), col, thick);
    }
}

void ScenePanel::drawSceneViewport()
{
    ImVec2 viewSize = ImGui::GetContentRegionAvail();
    int w = (int)viewSize.x;
    int h = (int)viewSize.y;
    if (w < 1 || h < 1) return;

    m_editorCamera.SetViewportSize(w, h);

    if (w != m_vpWidth || h != m_vpHeight)
        resizeFBO(w, h);

    ImGui::Image(
        (ImTextureID)(intptr_t)m_colorTex,
        viewSize,
        ImVec2(0, 1),
        ImVec2(1, 0)
    );

    const ImVec2 imgMin = ImGui::GetItemRectMin();
    const ImVec2 imgSize = ImGui::GetItemRectSize();

    if (m_showPhysicsDebug)
        DrawRigidBodyDebug(imgMin, imgSize);

    DrawGizmo();

    if (ImGui::IsItemHovered())
    {
        ImVec2 delta = ImGui::GetIO().MouseDelta;
        if (ImGui::IsMouseDown(ImGuiMouseButton_Right) ||
            ImGui::IsMouseDown(ImGuiMouseButton_Middle))
        {
            panEditorCamera(-delta.x, -delta.y);
        }

        float wheel = ImGui::GetIO().MouseWheel;
        if (wheel != 0.0f)
        {
            float oldZoom = m_editorCamera.GetZoom();
            float newZoom = std::max(0.1f, std::min(oldZoom * (1.0f + wheel * 0.1f), 10.0f));
            m_editorCamera.SetZoom(newZoom);
        }
    }

    if (m_showGrid && m_vpWidth > 0 && m_vpHeight > 0)
        drawGrid();

    if (m_showCameraBounds)
        DrawViewOutlines(imgMin, imgSize);
}

void ScenePanel::panEditorCamera(float dx, float dy)
{
    float   zoom = m_editorCamera.GetZoom();
    Vector2 current = m_editorCamera.GetOffset();
    m_editorCamera.SetOffset({ current.x + dx / zoom, current.y + dy / zoom });
}

void ScenePanel::onTabChanged(int index)
{
    if (index < 0 || index >= (int)m_sceneTabs.size()) return;

    m_ctxRef->history.Clear();
    m_ctxRef->selectedEntity = -1;

    // Stash the tab whose entities are still in the ECS, if it has unsaved changes
    if (m_ecsOwner)
    {
        for (SceneTab& old : m_sceneTabs)
        {
            if (old.scene.get() != m_ecsOwner || !old.isDirty) continue;

            if (old.tempPath.empty())
            {
                static int s_counter = 0;
                std::error_code ec;
                auto dir = std::filesystem::temp_directory_path(ec) / "NovaEditorTabs";
                old.tempPath = (dir / ("tab_" + std::to_string(++s_counter) + ".nvsn")).string();
            }

            SceneSerializer serializer;
            if (!serializer.Save(*old.scene, old.tempPath))
            {
                Debug::LogWarn("Could not stash unsaved changes for '%s'", old.name.c_str());
                old.tempPath.clear();
            }
        }
    }

    SceneTab& tab = m_sceneTabs[index];

    // Prefer the unsaved copy, then the saved file
    std::error_code ec;
    std::string loadPath;
    bool fromTemp = false;
    if (!tab.tempPath.empty() && std::filesystem::exists(tab.tempPath, ec))
    {
        loadPath = tab.tempPath;
        fromTemp = true;
    }
    else if (!tab.filePath.empty() && std::filesystem::exists(tab.filePath, ec))
    {
        loadPath = tab.filePath;
    }

    if (!loadPath.empty())
    {
        std::vector<LoadedEntity> loaded;
        if (m_sceneManagerRef->GetLoader()->Load(loadPath, &loaded))
        {
            tab.scene->GetEntities().clear();
            for (const auto& e : loaded)
                tab.scene->AddEntity(e.id, e.name, e.parentId);

            if (!fromTemp) tab.isDirty = false;
            m_ecsOwner = tab.scene.get();
        }
        else
        {
            m_ecsOwner = nullptr;
        }
    }
    else
    {
        m_ecsRef->DeleteAllEntities();
        tab.scene->GetEntities().clear();
        m_ecsOwner = tab.scene.get();
    }
}

bool ScenePanel::resolveSceneCamera(Vector2& outPos, float& outZoom)
{
    if (!m_ctxRef->activeSceneRef || !m_ecsRef) return false;

    EntityID chosen   = INVALID_ENTITY;
    EntityID firstAny = INVALID_ENTITY;

    for (const auto& entity : m_ctxRef->activeSceneRef->GetEntities())
    {
        const EntityID id = static_cast<EntityID>(entity.id);
        const Camera2D* cam = m_ecsRef->GetComponent<Camera2D>(id);
        if (!cam) continue;

        if (firstAny == INVALID_ENTITY) firstAny = id;
        if (cam->isMain) { chosen = id; break; }
    }
    if (chosen == INVALID_ENTITY) chosen = firstAny;
    if (chosen == INVALID_ENTITY) return false;

    const Camera2D* cam         = m_ecsRef->GetComponent<Camera2D>(chosen);
    const WorldTransform2D* wt  = m_ecsRef->GetComponent<WorldTransform2D>(chosen);
    const Transform2D* t        = m_ecsRef->GetComponent<Transform2D>(chosen);

    outZoom = cam->GetZoom();
    outPos = wt ? wt->position : (t ? t->position : cam->GetOffset());
    return outZoom > 0.0f && std::isfinite(outZoom);
}

ScenePanel::ScenePanel(EditorContext* ctx)
    : m_ctxRef(ctx)
{
    m_editorCamera.isMain = true;
    m_ecsRef = Services::Fetch<ECS>();
    m_sceneManagerRef = Services::Fetch<SceneManager>();
}

ScenePanel::~ScenePanel()
{
    if (m_buildThread.joinable())
        m_buildThread.join();
    destroyFBO();
}

void ScenePanel::Draw()
{
    ImGui::Begin(NOVA_WIN_SCENE);
    drawSceneToolBar();
    ImGui::Separator();

    if (m_sceneTabs.empty())
    {
        drawNoScenePlaceholder();
    }
    else
    {
        drawTabBar();
        ImGui::Separator();
        drawSceneViewport();
    }

    ImGui::End();

    drawBuildLog();
}

void ScenePanel::drawNoScenePlaceholder()
{
    ImVec2 avail = ImGui::GetContentRegionAvail();
    float textHeight = ImGui::GetTextLineHeight() * 3.0f;
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (avail.y - textHeight) * 0.4f);

    const char* msg = "No scene is open";
    float textW = ImGui::CalcTextSize(msg).x;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (avail.x - textW) * 0.5f);
    ImGui::TextDisabled("%s", msg);

    const char* hint = "Use File > Open Scene or Ctrl+O to open a scene";
    float hintW = ImGui::CalcTextSize(hint).x;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (avail.x - hintW) * 0.5f);
    ImGui::TextDisabled("%s", hint);
}

void ScenePanel::NewScene()
{
    ProjectManager* pm = Services::Fetch<ProjectManager>();
    std::filesystem::path scenesDir;
    if (pm && pm->HasProject())
        scenesDir = pm->Current().scenes;

    // A name is taken if a tab uses it or a scene file already exists
    auto nameTaken = [&](const std::string& n)
        {
            std::string path = scenesDir.empty() ? std::string()
                : (scenesDir / (n + ".nvsn")).lexically_normal().string();
            for (const auto& t : m_sceneTabs)
                if (t.name == n || (!path.empty() && t.filePath == path))
                    return true;
            std::error_code ec;
            return !path.empty() && std::filesystem::exists(path, ec);
        };

    int idx = 0;
    char name[64];
    do { std::snprintf(name, sizeof(name), "Untitled_%d", idx++); } while (nameTaken(name));

    SceneTab tab;
    tab.name = name;
    tab.isNew = true;

    tab.isDirty = true;
    tab.scene = std::make_unique<Scene>(name);

    if (pm && pm->HasProject())
    {
        const ProjectInfo& project =
            pm->Current();

        tab.filePath =
            (project.scenes /
                (tab.name + ".nvsn"))
            .lexically_normal()
            .string();

        tab.scene->SetFilePath(
            tab.filePath);
    }

    m_sceneTabs.push_back(
        std::move(tab));
    m_tabToSelect = (int)m_sceneTabs.size() - 1;
}

void ScenePanel::closeScene(int index)
{
    if (index < 0 || index >= (int)m_sceneTabs.size()) return;

    m_ctxRef->history.Clear();
    const bool wasOwner = (m_ecsOwner == m_sceneTabs[index].scene.get());
    removeTemp(m_sceneTabs[index]);
    if (wasOwner) m_ecsOwner = nullptr;

    m_sceneTabs.erase(m_sceneTabs.begin() + index);

    if (m_sceneTabs.empty())
    {
        m_activeTab = -1;
        m_ctxRef->activeSceneRef = nullptr;
        m_ctxRef->activeScenePath.clear();
        m_ctxRef->selectedEntity = -1;
        m_ecsRef->DeleteAllEntities();
    }
    else if (wasOwner)
    {
        // Force the next shown tab to load its own entities
        m_activeTab = -1;
        m_ctxRef->selectedEntity = -1;
    }
    else if (m_activeTab >= (int)m_sceneTabs.size())
    {
        m_activeTab = (int)m_sceneTabs.size() - 1;
    }
}

bool ScenePanel::saveTab(SceneTab& tab)
{
    if (tab.filePath.empty()) return false;

    // This tab's entities are live in the ECS: save them directly
    if (tab.scene.get() == m_ecsOwner)
    {
        SceneSerializer serializer;
        return serializer.Save(*tab.scene, tab.filePath);
    }

    // Otherwise its unsaved state is in the temp copy
    std::error_code ec;
    if (!tab.tempPath.empty() && std::filesystem::exists(tab.tempPath, ec))
    {
        std::filesystem::create_directories(
            std::filesystem::path(tab.filePath).parent_path(), ec);
        std::filesystem::copy_file(tab.tempPath, tab.filePath,
            std::filesystem::copy_options::overwrite_existing, ec);
        return !ec;
    }
    return false;
}

void ScenePanel::drawClosePrompt()
{
    if (m_openClosePopup)
    {
        ImGui::OpenPopup("Unsaved Changes##close");
        m_openClosePopup = false;
    }

    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(),
        ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));

    if (!ImGui::BeginPopupModal("Unsaved Changes##close", nullptr,
        ImGuiWindowFlags_AlwaysAutoResize))
        return;

    const int idx = m_pendingClose;
    if (idx < 0 || idx >= (int)m_sceneTabs.size())
    {
        m_pendingClose = -1;
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return;
    }

    SceneTab& tab = m_sceneTabs[idx];
    ImGui::Text("Save changes to '%s' before closing?", tab.name.c_str());
    ImGui::Spacing();

    if (ImGui::Button("Save", ImVec2(100, 0)))
    {
        if (saveTab(tab))
        {
            m_pendingClose = -1;
            ImGui::CloseCurrentPopup();
            closeScene(idx);
        }
        else
        {
            Debug::LogError("Could not save '%s'", tab.name.c_str());
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Don't Save", ImVec2(100, 0)))
    {
        m_pendingClose = -1;
        ImGui::CloseCurrentPopup();
        closeScene(idx);
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel", ImVec2(100, 0)))
    {
        m_pendingClose = -1;
        ImGui::CloseCurrentPopup();
    }

    ImGui::EndPopup();
}

void ScenePanel::CloseAllScenes()
{
    m_ctxRef->history.Clear();

    for (auto& t : m_sceneTabs) removeTemp(t);
    m_ecsOwner = nullptr;

    m_sceneTabs.clear();
    m_activeTab = -1;
    m_lastActiveTab = -1;
    m_tabToSelect = -1;
    m_ctxRef->activeSceneRef = nullptr;
    m_ctxRef->activeScenePath.clear();
    m_ctxRef->selectedEntity = -1;
    m_ecsRef->DeleteAllEntities();
}

void ScenePanel::SetActiveSceneFilePath(const std::string& filePath)
{
    if (m_activeTab < 0 || m_activeTab >= static_cast<int>(m_sceneTabs.size()))
        return;

    SceneTab& tab = m_sceneTabs[m_activeTab];
    tab.filePath = filePath;
    tab.name = std::filesystem::path(filePath).stem().string();
    tab.scene->SetFilePath(filePath);
    m_ctxRef->activeScenePath = filePath;
}

void ScenePanel::OpenSceneTab(const std::string& filePath)
{
    for (int i = 0; i < (int)m_sceneTabs.size(); i++)
    {
        if (m_sceneTabs[i].filePath == filePath)
        {
            m_tabToSelect = i;
            return;
        }
    }

    std::string name = std::filesystem::path(filePath).stem().string();

    SceneTab tab;
    tab.name = name;
    tab.filePath = filePath;
    tab.isDirty = false;
    tab.scene = std::make_unique<Scene>(name);
    tab.scene->SetFilePath(filePath);

    m_sceneTabs.push_back(std::move(tab));
    m_tabToSelect = (int)m_sceneTabs.size() - 1;
}

void ScenePanel::SetActiveTab(int index)
{
    if (index >= 0 && index < (int)m_sceneTabs.size())
        m_tabToSelect = index;
}

void ScenePanel::MarkSceneAsSaved()
{
    if (m_activeTab >= 0 && m_activeTab < (int)m_sceneTabs.size())
    {
        m_sceneTabs[m_activeTab].isNew = false;
        m_sceneTabs[m_activeTab].isDirty = false;
        removeTemp(m_sceneTabs[m_activeTab]);
    }
}

void ScenePanel::MarkSceneAsDirty()
{
    if (m_activeTab >= 0 && m_activeTab < (int)m_sceneTabs.size())
        m_sceneTabs[m_activeTab].isDirty = true;
}

std::vector<std::string> ScenePanel::GetOpenScenePaths() const
{
    std::vector<std::string> paths;
    for (const auto& tab : m_sceneTabs)
    {
        if (!tab.filePath.empty())
            paths.push_back(tab.filePath);
    }
    return paths;
}

void ScenePanel::DrawGizmo()
{
    if (m_ctxRef->selectedEntity == -1) return;
    if (!m_ctxRef->activeSceneRef) return;

    ECS* ecs = Services::Fetch<ECS>();
    EntityID entity = static_cast<EntityID>(m_ctxRef->selectedEntity);

    WorldTransform2D* world = ecs->GetComponent<WorldTransform2D>(entity);
    Transform2D* local = ecs->GetComponent<Transform2D>(entity);
    if (!world || !local) return;

    // Set ImGuizmo rect to match viewport
    ImVec2 viewportMin = ImGui::GetItemRectMin();
    ImVec2 viewportSize = ImGui::GetItemRectSize();

    ImGuizmo::SetOrthographic(true);
    ImGuizmo::SetDrawlist(ImGui::GetWindowDrawList());
    ImGuizmo::SetRect(
        viewportMin.x, viewportMin.y,
        viewportSize.x, viewportSize.y
    );

    float zoom = m_editorCamera.GetZoom();
    Vector2 camOffset = m_editorCamera.GetOffset();

    float left = camOffset.x;
    float right = camOffset.x + viewportSize.x / zoom;
    float top = camOffset.y;
    float bottom = camOffset.y + viewportSize.y / zoom;

    // Orthographic projection matrix
    float proj[16] = {
        2.0f / (right - left),  0,                  0,  0,
        0,                  2.0f / (top - bottom),   0,  0,
        0,                  0,                  -1,  0,
        -(right + left) / (right - left), -(top + bottom) / (top - bottom), 0, 1
    };

    // View matrix
    float view[16] = {
        1,0,0,0,
        0,1,0,0,
        0,0,1,0,
        0,0,0,1
    };

    // Build entity transform matrix from WorldTransform2D
    float translation[3] = { world->position.x, world->position.y, 0.0f };
    float rotation[3] = { 0.0f, 0.0f, world->rotation };
    float scale[3] = { world->scale.x, world->scale.y, 1.0f };

    float matrix[16];
    ImGuizmo::RecomposeMatrixFromComponents(translation, rotation, scale, matrix);

    // Draw gizmo
    ImGuizmo::Manipulate(view, proj, m_gizmoOp, m_gizmoMode, matrix);

    if (ImGuizmo::IsUsing() && !s_gizmoDragging)
    {
        // Drag started: save values before they change
        s_gizmoDragging = true;
        s_gizmoEntity = entity;
        s_gizmoScene = m_ctxRef->activeSceneRef;
        s_gizmoBefore = { *local, *world };
    }
    else if (!ImGuizmo::IsUsing() && s_gizmoDragging)
    {
        // Drag ended: record one command
        s_gizmoDragging = false;
        if (s_gizmoEntity == entity && s_gizmoScene == m_ctxRef->activeSceneRef)
        {
            GizmoState before = s_gizmoBefore;
            GizmoState after{ *local, *world };
            m_ctxRef->history.Execute(std::make_unique<LambdaCommand>(
                [ecs, entity, after] { applyGizmoState(ecs, entity, after); },
                [ecs, entity, before] { applyGizmoState(ecs, entity, before); }));
        }
    }

    // If gizmo was used, convert world delta/values back to local Transform2D
    if (ImGuizmo::IsUsing())
    {
        float newT[3], newR[3], newS[3];
        ImGuizmo::DecomposeMatrixToComponents(matrix, newT, newR, newS);

        const WorldTransform2D* parentWorld = nullptr;
        if (!ecs->HasComponent<RigidBody2D>(entity))
        {
            if (const Parent* parent = ecs->GetComponent<Parent>(entity))
            {
                if (ecs->EntityExists(parent->id) && ecs->HasComponent<Transform2D>(parent->id))
                    parentWorld = ecs->GetComponent<WorldTransform2D>(parent->id);
            }
        }

        if (m_gizmoOp == ImGuizmo::TRANSLATE)
        {
            world->position.x = newT[0];
            world->position.y = newT[1];

            if (parentWorld)
            {
                const float dx = newT[0] - parentWorld->position.x;
                const float dy = newT[1] - parentWorld->position.y;
                const float radians = parentWorld->rotation * (3.14159265358979323846f / 180.0f);
                const float cosR = std::cos(radians);
                const float sinR = std::sin(radians);
                const float unrotX = dx * cosR + dy * sinR;
                const float unrotY = -dx * sinR + dy * cosR;
                local->position.x = (std::abs(parentWorld->scale.x) > 1e-6f) ? (unrotX / parentWorld->scale.x) : 0.0f;
                local->position.y = (std::abs(parentWorld->scale.y) > 1e-6f) ? (unrotY / parentWorld->scale.y) : 0.0f;
            }
            else
            {
                local->position.x = newT[0];
                local->position.y = newT[1];
            }
        }
        else if (m_gizmoOp == ImGuizmo::ROTATE)
        {
            world->rotation = newR[2];
            local->rotation = parentWorld ? (newR[2] - parentWorld->rotation) : newR[2];
        }
        else if (m_gizmoOp == ImGuizmo::SCALE)
        {
            world->scale.x = newS[0];
            world->scale.y = newS[1];

            if (parentWorld)
            {
                if (std::abs(parentWorld->scale.x) > 1e-6f)
                    local->scale.x = newS[0] / parentWorld->scale.x;
                if (std::abs(parentWorld->scale.y) > 1e-6f)
                    local->scale.y = newS[1] / parentWorld->scale.y;
            }
            else
            {
                local->scale.x = newS[0];
                local->scale.y = newS[1];
            }
        }

        if (m_ctxRef->scenePanelRef)
            m_ctxRef->scenePanelRef->MarkSceneAsDirty();
    }
}

void ScenePanel::DrawRigidBodyDebug(ImVec2 imgMin, ImVec2 imgSize)
{
    if (!m_ctxRef->activeSceneRef || !m_ecsRef) return;

    const float zoom = m_editorCamera.GetZoom();
    if (zoom <= 0.0f || !std::isfinite(zoom)) return;

    const Vector2 offset = m_editorCamera.GetOffset();

    auto toScreen = [&](float wx, float wy)
        {
            return ImVec2(
                imgMin.x + (wx - offset.x) * zoom,
                imgMin.y + (wy - offset.y) * zoom
            );
        };

    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->PushClipRect(
        imgMin,
        ImVec2(imgMin.x + imgSize.x, imgMin.y + imgSize.y),
        true
    );

    // Dynamic = muted green, Static = neutral gray, Sensor = muted warm gray
    const ImU32 dynamicFill = IM_COL32(110, 180, 120, 50);
    const ImU32 dynamicLine = IM_COL32(120, 190, 130, 210);
    const ImU32 staticFill  = IM_COL32(160, 160, 155, 40);
    const ImU32 staticLine  = IM_COL32(185, 185, 180, 190);
    const ImU32 sensorFill  = IM_COL32(190, 180, 150, 40);
    const ImU32 sensorLine  = IM_COL32(210, 200, 170, 200);

    constexpr float DEG_TO_RAD = 3.14159265358979323846f / 180.0f;

    auto drawBody = [&](EntityID id)
    {
        const RigidBody2D* rb = m_ecsRef->GetComponent<RigidBody2D>(id);
        if (!rb) return;

        const Transform2D* transform = m_ecsRef->GetComponent<Transform2D>(id);
        if (!transform) return;

        ImU32 fill, line;
        if (rb->IsSensor()) { fill = sensorFill;  line = sensorLine; }
        else if (rb->IsStatic()) { fill = staticFill;  line = staticLine; }
        else { fill = dynamicFill; line = dynamicLine; }

        // Shape center
        const float cx = transform->position.x + rb->centerOffset.x * transform->scale.x;
        const float cy = transform->position.y + rb->centerOffset.y * transform->scale.y;

        // Rotation is in degrees
        const float rotRad = transform->rotation * DEG_TO_RAD;
        const float cosR = std::cos(rotRad);
        const float sinR = std::sin(rotRad);

        if (rb->GetShape() == Shape2D::CIRCLE)
        {
            const float r = rb->GetRadius()
                * std::max(transform->scale.x, transform->scale.y)
                * zoom;
            if (r <= 0.0f) return;

            const ImVec2 c = toScreen(cx, cy);
            dl->AddCircleFilled(c, r, fill, 0);
            dl->AddCircle(c, r, line, 0, 1.5f);

            // Radius marker so rotation is visible on a circle
            const ImVec2 edge(c.x + cosR * r, c.y + sinR * r);
            dl->AddLine(c, edge, line, 1.5f);
        }
        else
        {
            const float hw = rb->GetHalfWidth() * transform->scale.x;
            const float hh = rb->GetHalfHeight() * transform->scale.y;
            if (hw <= 0.0f || hh <= 0.0f) return;

            auto corner = [&](float lx, float ly)
                {
                    return toScreen(cx + lx * cosR - ly * sinR,
                        cy + lx * sinR + ly * cosR);
                };

            const ImVec2 c0 = corner(-hw, -hh);
            const ImVec2 c1 = corner(hw, -hh);
            const ImVec2 c2 = corner(hw, hh);
            const ImVec2 c3 = corner(-hw, hh);

            dl->AddQuadFilled(c0, c1, c2, c3, fill);
            dl->AddQuad(c0, c1, c2, c3, line, 1.5f);
        }
    };

    for (const auto& entity : m_ctxRef->activeSceneRef->GetEntities())
    {
        const EntityID id = static_cast<EntityID>(entity.id);
        drawBody(id);

        if (Tilemap2D* tm = m_ecsRef->GetComponent<Tilemap2D>(id))
        {
            for (const auto& child : tm->GetChildEntities())
            {
                if (child.type == TilemapChildType2D::RectCollider)
                    drawBody(child.id);
            }
        }
    }

    dl->PopClipRect();
}

void ScenePanel::DrawViewOutlines(ImVec2 imgMin, ImVec2 imgSize)
{
    float gameWidth = 1280.0f;
    float gameHeight = 720.0f;
    if (ProjectSettings* ps = Services::Fetch<ProjectSettings>(); ps && ps->IsLoaded())
    {
        gameWidth = (float)std::max(1, ps->Window().width);
        gameHeight = (float)std::max(1, ps->Window().height);
    }

    // Editor camera
    const float   editorZoom = m_editorCamera.GetZoom();
    const Vector2 editorOffset = m_editorCamera.GetOffset();

    if (editorZoom <= 0.0f || !std::isfinite(editorZoom))
        return;

    auto toScreen = [&](float worldX, float worldY)
        {
            return ImVec2(
                imgMin.x + (worldX - editorOffset.x) * editorZoom,
                imgMin.y + (worldY - editorOffset.y) * editorZoom
            );
        };

    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->PushClipRect(
        imgMin,
        ImVec2(imgMin.x + imgSize.x, imgMin.y + imgSize.y),
        true
    );

    // Draw camera boundaries for the active scene camera (or any selected camera)
    if (m_ctxRef->activeSceneRef && m_ecsRef)
    {
        EntityID chosen = INVALID_ENTITY;
        EntityID firstAny = INVALID_ENTITY;
        for (const auto& entity : m_ctxRef->activeSceneRef->GetEntities())
        {
            const EntityID id = static_cast<EntityID>(entity.id);
            const Camera2D* cam = m_ecsRef->GetComponent<Camera2D>(id);
            if (!cam) continue;
            if (firstAny == INVALID_ENTITY) firstAny = id;
            if (cam->isMain) { chosen = id; break; }
        }
        if (chosen == INVALID_ENTITY) chosen = firstAny;

        if (chosen != INVALID_ENTITY)
        {
            if (const Camera2D* cam = m_ecsRef->GetComponent<Camera2D>(chosen))
            {
                const auto& b = cam->GetBoundaries();
                const float visLeft = editorOffset.x;
                const float visRight = editorOffset.x + imgSize.x / editorZoom;
                const float visTop = editorOffset.y;
                const float visBottom = editorOffset.y + imgSize.y / editorZoom;

                const float spanLeft = std::isfinite(b[0]) ? b[0] : visLeft;
                const float spanRight = std::isfinite(b[1]) ? b[1] : visRight;
                const float spanTop = std::isfinite(b[2]) ? b[2] : visTop;
                const float spanBottom = std::isfinite(b[3]) ? b[3] : visBottom;

                const ImU32 boundCol = IM_COL32(255, 175, 60, 210);
                if (std::isfinite(b[0]))
                    dl->AddLine(toScreen(b[0], spanTop), toScreen(b[0], spanBottom), boundCol, 2.0f);
                if (std::isfinite(b[1]))
                    dl->AddLine(toScreen(b[1], spanTop), toScreen(b[1], spanBottom), boundCol, 2.0f);
                if (std::isfinite(b[2]))
                    dl->AddLine(toScreen(spanLeft, b[2]), toScreen(spanRight, b[2]), boundCol, 2.0f);
                if (std::isfinite(b[3]))
                    dl->AddLine(toScreen(spanLeft, b[3]), toScreen(spanRight, b[3]), boundCol, 2.0f);
            }
        }
    }

    // The scene camera's view
    Vector2 camPos{};
    float   camZoom = 1.0f;
    const bool hasCamera = resolveSceneCamera(camPos, camZoom);

    if (hasCamera)
    {
        const float width = gameWidth / camZoom;
        const float height = gameHeight / camZoom;

        dl->AddRect(
            toScreen(camPos.x, camPos.y),
            toScreen(camPos.x + width, camPos.y + height),
            IM_COL32(200, 196, 188, 200),
            0.0f, 0, 2.0f
        );
    }
    else
    {
        // No camera in the scene
        dl->AddRect(
            toScreen(0.0f, 0.0f),
            toScreen(gameWidth, gameHeight),
            IM_COL32(200, 196, 188, 160),
            0.0f, 0, 2.0f
        );
    }

    dl->PopClipRect();
}