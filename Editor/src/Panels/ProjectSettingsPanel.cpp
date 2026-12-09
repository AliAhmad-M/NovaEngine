#include <Editor/Panels/ProjectSettingsPanel.h>
#include <Editor/Theme.h>
#include <Core/Services.h>
#include <Core/Debug.h>
#include <Core/ECS/ECS.h>
#include <Physics/Systems/RigidBodySystem2D.h>
#include <algorithm>
#include <imgui.h>
#include <memory>
#include <functional>

using namespace Nova;
using namespace Nova::Editor;

static PhysicsSettings s_physBefore;
static bool            s_physPending = false;
static WindowSettings  s_winBefore;
static bool            s_winPending = false;

ProjectSettingsPanel::ProjectSettingsPanel(EditorContext* ctx)
    : m_ctx(ctx)
{
}

void ProjectSettingsPanel::Reload()
{
    m_settings = Services::Fetch<ProjectSettings>();
    applyPhysicsToEngine();
}

void ProjectSettingsPanel::applyPhysicsToEngine()
{
    if (!m_settings)
        return;

    ECS* ecs = Services::Fetch<ECS>();
    if (!ecs)
        return;

    if (auto phys = ecs->GetSystem<RigidBodySystem2D>())
    {
        const PhysicsSettings& p = m_settings->Physics();
        phys->SetGravity(Vector2(p.gravityX, p.gravityY));
        phys->SetSubStepCount(p.subStepCount);
        phys->SetEnableSleeping(p.enableSleeping);
        phys->SetEnableContinuous(p.enableContinuous);
    }
}

void ProjectSettingsPanel::DrawPhysics(bool& open)

{
    if (!m_settings)
        m_settings = Services::Fetch<ProjectSettings>();

    ImGui::SetNextWindowSize(ImVec2(460.0f, 340.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(420.0f, 220.0f), ImGuiCond_FirstUseEver);

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f, 12.0f));
    if (!ImGui::Begin("Physics Settings", &open))
    {
        ImGui::PopStyleVar();
        ImGui::End();
        return;
    }
    ImGui::PopStyleVar();

    if (!m_settings || !m_settings->IsLoaded())
    {
        ImGui::TextDisabled("No project is open.");
        ImGui::End();
        return;
    }

    PhysicsSettings& p = m_settings->Physics();
    bool changed = false;

    // Snapshot before any widget can edit this frame
    if (!s_physPending && !ImGui::IsAnyItemActive())
        s_physBefore = p;

    ImGui::TextDisabled("2D Physics Simulation (Box2D)");
    ImGui::Dummy(ImVec2(0.0f, 4.0f));
    ImGui::Separator();
    ImGui::Dummy(ImVec2(0.0f, 6.0f));

    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 5.0f));

    if (ImGui::BeginTable("##physics_settings_table", 2, ImGuiTableFlags_SizingStretchProp))
    {
        ImGui::TableSetupColumn("Label", ImGuiTableColumnFlags_WidthFixed, 170.0f);
        ImGui::TableSetupColumn("Control", ImGuiTableColumnFlags_WidthStretch);

        // Gravity (m/s^2)
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Gravity (m/s\xC2\xB2)");
        ImGui::TableSetColumnIndex(1);
        float grav[2] = { p.gravityX, p.gravityY };
        ImGui::SetNextItemWidth(-64.0f);
        if (ImGui::DragFloat2("##gravity", grav, 0.05f, -200.0f, 200.0f, "%.2f"))
        {
            p.gravityX = grav[0];
            p.gravityY = grav[1];
            changed = true;
        }
        ImGui::SameLine();
        if (ImGui::Button("Reset##grav", ImVec2(-1.0f, 0.0f)))
        {
            p.gravityX = 0.0f;
            p.gravityY = 9.81f;
            changed = true;
        }

        // Sub-steps
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Sub-Step Count");
        ImGui::TableSetColumnIndex(1);
        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::SliderInt("##substeps", &p.subStepCount, 1, 16))
        {
            p.subStepCount = std::clamp(p.subStepCount, 1, 16);
            changed = true;
        }

        // Enable Sleeping
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Enable Sleeping");
        ImGui::TableSetColumnIndex(1);
        if (ImGui::Checkbox("##sleeping", &p.enableSleeping))
            changed = true;

        // Enable Continuous Collision
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Continuous Collision");
        ImGui::TableSetColumnIndex(1);
        if (ImGui::Checkbox("##continuous", &p.enableContinuous))
            changed = true;

        ImGui::EndTable();
    }

    ImGui::Dummy(ImVec2(0.0f, 10.0f));
    ImGui::Separator();
    ImGui::Dummy(ImVec2(0.0f, 6.0f));

    ImGui::PushStyleColor(ImGuiCol_Button, Theme::Accent());
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Theme::AccentHover());
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, Theme::AccentActive());
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.10f, 0.10f, 0.10f, 1.0f));
    if (ImGui::Button("Save & Apply", ImVec2(120.0f, 0.0f)))
    {
        applyPhysicsToEngine();
        if (!m_settings->Save())
            Debug::LogError("[Physics] Failed to write settings.json");
    }
    ImGui::PopStyleColor(4);

    ImGui::SameLine();
    if (ImGui::Button("Restore Defaults", ImVec2(130.0f, 0.0f)))
    {
        p = PhysicsSettings{};
        changed = true;
    }

    ImGui::PopStyleVar(2);

    if (changed)
    {
        applyPhysicsToEngine();
        m_settings->Save();
        s_physPending = true;
    }

    if (s_physPending && !ImGui::IsAnyItemActive())
    {
        s_physPending = false;
        ProjectSettings* settings = m_settings;
        PhysicsSettings before = s_physBefore;
        PhysicsSettings after = p;
        auto apply = [this, settings](const PhysicsSettings& v)
            {
                settings->Physics() = v;
                applyPhysicsToEngine();
                settings->Save();
            };
        m_ctx->history.Execute(std::make_unique<LambdaCommand>(
            [apply, after] { apply(after); },
            [apply, before] { apply(before); }));
        s_physBefore = after;
    }

    ImGui::End();
}

void ProjectSettingsPanel::DrawResolution(bool& open)
{
    if (!m_settings)
        m_settings = Services::Fetch<ProjectSettings>();

    ImGui::SetNextWindowSize(ImVec2(480.0f, 380.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(440.0f, 240.0f), ImGuiCond_FirstUseEver);

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f, 12.0f));
    if (!ImGui::Begin("Resolution Settings", &open))
    {
        ImGui::PopStyleVar();
        ImGui::End();
        return;
    }
    ImGui::PopStyleVar();

    if (!m_settings || !m_settings->IsLoaded())
    {
        ImGui::TextDisabled("No project is open.");
        ImGui::End();
        return;
    }

    WindowSettings& w = m_settings->Window();
    bool changed = false;

        if (!s_winPending && !ImGui::IsAnyItemActive())
        s_winBefore = w;

    ImGui::TextDisabled("Game Window & Viewport Settings");
    ImGui::Dummy(ImVec2(0.0f, 4.0f));
    ImGui::Separator();
    ImGui::Dummy(ImVec2(0.0f, 6.0f));

    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 5.0f));

    if (ImGui::BeginTable("##window_settings_table", 2, ImGuiTableFlags_SizingStretchProp))
    {
        ImGui::TableSetupColumn("Label", ImGuiTableColumnFlags_WidthFixed, 170.0f);
        ImGui::TableSetupColumn("Control", ImGuiTableColumnFlags_WidthStretch);

        // Resolution Preset
        struct Preset { const char* label; int w; int h; };
        static constexpr Preset presets[] = {
            { "Custom",            0,    0    },
            { "1280 x 720 (720p)", 1280, 720  },
            { "1920 x 1080 (1080p)", 1920, 1080 },
            { "2560 x 1440 (1440p)", 2560, 1440 },
            { "800 x 600",         800,  600  },
            { "640 x 480",         640,  480  }
        };

        int currentPreset = 0;
        for (int i = 1; i < (int)(sizeof(presets) / sizeof(presets[0])); ++i)
        {
            if (w.width == presets[i].w && w.height == presets[i].h)
            {
                currentPreset = i;
                break;
            }
        }

        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Resolution Preset");
        ImGui::TableSetColumnIndex(1);
        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::BeginCombo("##preset", presets[currentPreset].label))
        {
            for (int i = 1; i < (int)(sizeof(presets) / sizeof(presets[0])); ++i)
            {
                const bool sel = (currentPreset == i);
                if (ImGui::Selectable(presets[i].label, sel))
                {
                    w.width = presets[i].w;
                    w.height = presets[i].h;
                    changed = true;
                }
                if (sel)
                    ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }

        // Width & Height
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Viewport Width");
        ImGui::TableSetColumnIndex(1);
        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::DragInt("##win_w", &w.width, 1.0f, 1, 7680))
        {
            w.width = std::max(1, w.width);
            changed = true;
        }

        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Viewport Height");
        ImGui::TableSetColumnIndex(1);
        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::DragInt("##win_h", &w.height, 1.0f, 1, 4320))
        {
            w.height = std::max(1, w.height);
            changed = true;
        }

        // Window Mode
        static const char* windowModes[] = { "Windowed", "Fullscreen", "Borderless Fullscreen" };
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Window Mode");
        ImGui::TableSetColumnIndex(1);
        ImGui::SetNextItemWidth(-1.0f);
        w.windowMode = std::clamp(w.windowMode, 0, 2);
        if (ImGui::BeginCombo("##win_mode", windowModes[w.windowMode]))
        {
            for (int i = 0; i < 3; ++i)
            {
                const bool sel = (w.windowMode == i);
                if (ImGui::Selectable(windowModes[i], sel))
                {
                    w.windowMode = i;
                    changed = true;
                }
                if (sel)
                    ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }

        // Resizable
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Resizable");
        ImGui::TableSetColumnIndex(1);
        if (ImGui::Checkbox("##resizable", &w.resizable))
            changed = true;

        // Resize / Stretch Mode
        static const char* stretchModes[] = {
            "Disabled (1:1 Pixels)",
            "Stretch (Fill Window)",
            "Keep Aspect (Letterbox)"
        };
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Stretch Mode");
        ImGui::TableSetColumnIndex(1);
        ImGui::SetNextItemWidth(-1.0f);
        w.stretchMode = std::clamp(w.stretchMode, 0, 2);
        if (ImGui::BeginCombo("##stretch_mode", stretchModes[w.stretchMode]))
        {
            for (int i = 0; i < 3; ++i)
            {
                const bool sel = (w.stretchMode == i);
                if (ImGui::Selectable(stretchModes[i], sel))
                {
                    w.stretchMode = i;
                    changed = true;
                }
                if (sel)
                    ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }

        ImGui::EndTable();
    }

    ImGui::Dummy(ImVec2(0.0f, 4.0f));
    static const char* stretchDescriptions[] = {
        "World renders 1:1 in window pixels; resizing reveals more or less of the scene.",
        "Base resolution scales to fill the entire window (may distort aspect ratio).",
        "Base resolution scales uniformly to fit the window with letterbox/pillarbox bars."
    };
    ImGui::TextWrapped("%s", stretchDescriptions[std::clamp(w.stretchMode, 0, 2)]);

    ImGui::Dummy(ImVec2(0.0f, 10.0f));
    ImGui::Separator();
    ImGui::Dummy(ImVec2(0.0f, 6.0f));

    ImGui::PushStyleColor(ImGuiCol_Button, Theme::Accent());
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Theme::AccentHover());
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, Theme::AccentActive());
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.10f, 0.10f, 0.10f, 1.0f));
    if (ImGui::Button("Save Settings", ImVec2(120.0f, 0.0f)))
    {
        if (!m_settings->Save())
            Debug::LogError("[Window] Failed to write settings.json");
    }
    ImGui::PopStyleColor(4);

    ImGui::SameLine();
    if (ImGui::Button("Restore Defaults", ImVec2(130.0f, 0.0f)))
    {
        w = WindowSettings{};
        changed = true;
    }

    ImGui::PopStyleVar(2);

    if (changed)
    {
        m_settings->Save();
        s_winPending = true;
    }

    if (s_winPending && !ImGui::IsAnyItemActive())
    {
        s_winPending = false;
        ProjectSettings* settings = m_settings;
        WindowSettings before = s_winBefore;
        WindowSettings after = w;
        auto apply = [settings](const WindowSettings& v)
            {
                settings->Window() = v;
                settings->Save();
            };
        m_ctx->history.Execute(std::make_unique<LambdaCommand>(
            [apply, after] { apply(after); },
            [apply, before] { apply(before); }));
        s_winBefore = after;
    }

    ImGui::End();
}

