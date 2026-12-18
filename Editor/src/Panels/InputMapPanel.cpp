#define _CRT_SECURE_NO_WARNINGS
#ifndef GLFW_INCLUDE_NONE
#define GLFW_INCLUDE_NONE
#endif

#include <Editor/Panels/InputMapPanel.h>
#include <Editor/Theme.h>
#include <Core/Services.h>
#include <imgui.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>
#include <cstdio>
#include <memory>

using namespace Nova::Editor;

// All GLFW keyboard keys and mouse buttons.
const InputMapPanel::KeyEntry InputMapPanel::s_keys[] =
{
    // Letters
    { "A", GLFW_KEY_A }, { "B", GLFW_KEY_B },
    { "C", GLFW_KEY_C }, { "D", GLFW_KEY_D },
    { "E", GLFW_KEY_E }, { "F", GLFW_KEY_F },
    { "G", GLFW_KEY_G }, { "H", GLFW_KEY_H },
    { "I", GLFW_KEY_I }, { "J", GLFW_KEY_J },
    { "K", GLFW_KEY_K }, { "L", GLFW_KEY_L },
    { "M", GLFW_KEY_M }, { "N", GLFW_KEY_N },
    { "O", GLFW_KEY_O }, { "P", GLFW_KEY_P },
    { "Q", GLFW_KEY_Q }, { "R", GLFW_KEY_R },
    { "S", GLFW_KEY_S }, { "T", GLFW_KEY_T },
    { "U", GLFW_KEY_U }, { "V", GLFW_KEY_V },
    { "W", GLFW_KEY_W }, { "X", GLFW_KEY_X },
    { "Y", GLFW_KEY_Y }, { "Z", GLFW_KEY_Z },

    // Numbers
    { "0", GLFW_KEY_0 }, { "1", GLFW_KEY_1 },
    { "2", GLFW_KEY_2 }, { "3", GLFW_KEY_3 },
    { "4", GLFW_KEY_4 }, { "5", GLFW_KEY_5 },
    { "6", GLFW_KEY_6 }, { "7", GLFW_KEY_7 },
    { "8", GLFW_KEY_8 }, { "9", GLFW_KEY_9 },

    // Printable keys
    { "Space",       GLFW_KEY_SPACE },
    { "Apostrophe",  GLFW_KEY_APOSTROPHE },
    { "Comma",       GLFW_KEY_COMMA },
    { "Minus",       GLFW_KEY_MINUS },
    { "Period",      GLFW_KEY_PERIOD },
    { "Slash",       GLFW_KEY_SLASH },
    { "Semicolon",   GLFW_KEY_SEMICOLON },
    { "Equal",       GLFW_KEY_EQUAL },
    { "Left Bracket",  GLFW_KEY_LEFT_BRACKET },
    { "Backslash",     GLFW_KEY_BACKSLASH },
    { "Right Bracket", GLFW_KEY_RIGHT_BRACKET },
    { "Grave Accent",  GLFW_KEY_GRAVE_ACCENT },

    // International keys
    { "World 1", GLFW_KEY_WORLD_1 },
    { "World 2", GLFW_KEY_WORLD_2 },

    // Navigation and control
    { "Escape",    GLFW_KEY_ESCAPE },
    { "Enter",     GLFW_KEY_ENTER },
    { "Tab",       GLFW_KEY_TAB },
    { "Backspace", GLFW_KEY_BACKSPACE },
    { "Insert",    GLFW_KEY_INSERT },
    { "Delete",    GLFW_KEY_DELETE },
    { "Right",     GLFW_KEY_RIGHT },
    { "Left",      GLFW_KEY_LEFT },
    { "Down",      GLFW_KEY_DOWN },
    { "Up",        GLFW_KEY_UP },
    { "Page Up",   GLFW_KEY_PAGE_UP },
    { "Page Down", GLFW_KEY_PAGE_DOWN },
    { "Home",      GLFW_KEY_HOME },
    { "End",       GLFW_KEY_END },

    // Locks and special keys
    { "Caps Lock",    GLFW_KEY_CAPS_LOCK },
    { "Scroll Lock",  GLFW_KEY_SCROLL_LOCK },
    { "Num Lock",     GLFW_KEY_NUM_LOCK },
    { "Print Screen", GLFW_KEY_PRINT_SCREEN },
    { "Pause",        GLFW_KEY_PAUSE },

    // Function keys F1-F25
    { "F1",  GLFW_KEY_F1 },  { "F2",  GLFW_KEY_F2 },
    { "F3",  GLFW_KEY_F3 },  { "F4",  GLFW_KEY_F4 },
    { "F5",  GLFW_KEY_F5 },  { "F6",  GLFW_KEY_F6 },
    { "F7",  GLFW_KEY_F7 },  { "F8",  GLFW_KEY_F8 },
    { "F9",  GLFW_KEY_F9 },  { "F10", GLFW_KEY_F10 },
    { "F11", GLFW_KEY_F11 }, { "F12", GLFW_KEY_F12 },
    { "F13", GLFW_KEY_F13 }, { "F14", GLFW_KEY_F14 },
    { "F15", GLFW_KEY_F15 }, { "F16", GLFW_KEY_F16 },
    { "F17", GLFW_KEY_F17 }, { "F18", GLFW_KEY_F18 },
    { "F19", GLFW_KEY_F19 }, { "F20", GLFW_KEY_F20 },
    { "F21", GLFW_KEY_F21 }, { "F22", GLFW_KEY_F22 },
    { "F23", GLFW_KEY_F23 }, { "F24", GLFW_KEY_F24 },
    { "F25", GLFW_KEY_F25 },

    // Numeric keypad
    { "Keypad 0", GLFW_KEY_KP_0 },
    { "Keypad 1", GLFW_KEY_KP_1 },
    { "Keypad 2", GLFW_KEY_KP_2 },
    { "Keypad 3", GLFW_KEY_KP_3 },
    { "Keypad 4", GLFW_KEY_KP_4 },
    { "Keypad 5", GLFW_KEY_KP_5 },
    { "Keypad 6", GLFW_KEY_KP_6 },
    { "Keypad 7", GLFW_KEY_KP_7 },
    { "Keypad 8", GLFW_KEY_KP_8 },
    { "Keypad 9", GLFW_KEY_KP_9 },

    { "Keypad Decimal",  GLFW_KEY_KP_DECIMAL },
    { "Keypad Divide",   GLFW_KEY_KP_DIVIDE },
    { "Keypad Multiply", GLFW_KEY_KP_MULTIPLY },
    { "Keypad Subtract", GLFW_KEY_KP_SUBTRACT },
    { "Keypad Add",      GLFW_KEY_KP_ADD },
    { "Keypad Enter",    GLFW_KEY_KP_ENTER },
    { "Keypad Equal",    GLFW_KEY_KP_EQUAL },

    // Modifiers
    { "Left Shift",   GLFW_KEY_LEFT_SHIFT },
    { "Left Ctrl",    GLFW_KEY_LEFT_CONTROL },
    { "Left Alt",     GLFW_KEY_LEFT_ALT },
    { "Left Super",   GLFW_KEY_LEFT_SUPER },
    { "Right Shift",  GLFW_KEY_RIGHT_SHIFT },
    { "Right Ctrl",   GLFW_KEY_RIGHT_CONTROL },
    { "Right Alt",    GLFW_KEY_RIGHT_ALT },
    { "Right Super",  GLFW_KEY_RIGHT_SUPER },
    { "Menu",         GLFW_KEY_MENU },

    // Mouse buttons
    { "Mouse Left",   GLFW_MOUSE_BUTTON_LEFT },
    { "Mouse Right",  GLFW_MOUSE_BUTTON_RIGHT },
    { "Mouse Middle", GLFW_MOUSE_BUTTON_MIDDLE },
    { "Mouse 4",      GLFW_MOUSE_BUTTON_4 },
    { "Mouse 5",      GLFW_MOUSE_BUTTON_5 },
    { "Mouse 6",      GLFW_MOUSE_BUTTON_6 },
    { "Mouse 7",      GLFW_MOUSE_BUTTON_7 },
    { "Mouse 8",      GLFW_MOUSE_BUTTON_8 },

    { nullptr, 0 }
};


InputMapPanel::InputMapPanel(EditorContext* ctx) : m_ctx(ctx)
{
    m_inputMap = Services::Fetch<InputMap>();
}


const char* InputMapPanel::glfwKeyName(int key) const
{
    if (key == GLFW_KEY_UNKNOWN)
        return "Unbound";

    for (int i = 0; s_keys[i].name != nullptr; i++)
    {
        if (s_keys[i].code == key)
            return s_keys[i].name;
    }

    return "Unknown";
}


void InputMapPanel::Draw(bool& open)
{
    // Track key transitions so holding a key doesn't repeatedly capture it.
    static std::array<bool, GLFW_KEY_LAST + 1> previousDown{};

    const bool wasWaitingForKey = m_waitingForKey;
    int pressedInput = GLFW_KEY_UNKNOWN;

    GLFWwindow* window = glfwGetCurrentContext();

    if (window)
    {
        for (int i = 0; s_keys[i].name != nullptr; i++)
        {
            const int code = s_keys[i].code;

            if (code < 0 || code > GLFW_KEY_LAST)
                continue;

            const bool isMouse =
                code >= GLFW_MOUSE_BUTTON_1 &&
                code <= GLFW_MOUSE_BUTTON_LAST;

            const bool down = isMouse
                ? glfwGetMouseButton(window, code) == GLFW_PRESS
                : glfwGetKey(window, code) == GLFW_PRESS;

            if (down && !previousDown[code] &&
                pressedInput == GLFW_KEY_UNKNOWN)
            {
                pressedInput = code;
            }

            previousDown[code] = down;
        }
    }
    else
    {
        previousDown.fill(false);
    }

    ImGui::SetNextWindowSize(ImVec2(560, 440), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(400, 200), ImGuiCond_FirstUseEver);

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f, 12.0f));
    if (!ImGui::Begin("Input Map", &open, m_windowFlags))
    {
        ImGui::PopStyleVar();
        ImGui::End();
        return;
    }
    ImGui::PopStyleVar();

    drawToolbar();

    ImGui::Dummy(ImVec2(0.0f, 6.0f));
    ImGui::Separator();
    ImGui::Dummy(ImVec2(0.0f, 6.0f));

    drawBindingList();

    if (m_openAddPopup)
    {
        ImGui::OpenPopup("AddBindingPopup");
        m_openAddPopup = false;
    }
    if (m_openEditPopup)
    {
        ImGui::OpenPopup("EditBindingPopup");
        m_openEditPopup = false;
    }

    drawAddBindingPopup();
    drawEditBindingPopup();

    // Process captured input after drawing the popup.
    // This prevents clicking the capture/stop buttons from
    // accidentally being registered as mouse bindings.
    if (wasWaitingForKey && m_waitingForKey &&
        pressedInput != GLFW_KEY_UNKNOWN)
    {
        if (m_editingIndex >= 0)
            m_editKey = pressedInput;
        else
            m_newKey = pressedInput;

        m_waitingForKey = false;

        // Escape normally closes ImGui popups. Reopen the popup
        // after capturing it so it can be used as a binding.
        const char* popupName = m_editingIndex >= 0
            ? "EditBindingPopup"
            : "AddBindingPopup";

        if (!ImGui::IsPopupOpen("AddBindingPopup") &&
            !ImGui::IsPopupOpen("EditBindingPopup"))
        {
            ImGui::OpenPopup(popupName);
        }
    }
    else if (!ImGui::IsPopupOpen("AddBindingPopup") &&
        !ImGui::IsPopupOpen("EditBindingPopup"))
    {
        m_waitingForKey = false;
    }

    ImGui::End();
}

void InputMapPanel::Reload()
{
    m_bindings.clear();
    m_selectedIndex = -1;
    m_editingIndex = -1;
    m_waitingForKey = false;

    m_settings = Services::Fetch<ProjectSettings>();
    if (!m_settings)
        return;

    for (const auto& b : m_settings->Input())
    {
        BindingEntry e;
        e.action = b.action;
        e.glfwKey = b.key;
        m_bindings.push_back(std::move(e));
    }

    pushToInputMap();
}

void InputMapPanel::drawToolbar()
{
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.0f, 5.0f));

    ImGui::PushStyleColor(ImGuiCol_Button, Theme::AccentFill());
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Theme::AccentFillHover());
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, Theme::AccentFillActive());
    ImGui::PushStyleColor(ImGuiCol_Text, Theme::OnAccent());
    if (ImGui::Button("+ Add Action"))
    {
        m_newAction[0] = '\0';
        m_newKey = GLFW_KEY_UNKNOWN;
        m_waitingForKey = false;
        m_openAddPopup = true;
    }
    ImGui::PopStyleColor(4);

    ImGui::SameLine();

    const bool hasSelection = (m_selectedIndex >= 0 && m_selectedIndex < (int)m_bindings.size());
    if (!hasSelection)
        ImGui::BeginDisabled();

    if (ImGui::Button("Remove"))
    {
        if (hasSelection)
        {
            auto before = m_bindings;
            m_bindings.erase(m_bindings.begin() + m_selectedIndex);
            m_selectedIndex = -1;
            commitChange(before);
        }
    }

    if (!hasSelection)
        ImGui::EndDisabled();

    ImGui::SameLine();

    if (ImGui::Button("Apply"))
        applyBindings();

    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Apply bindings to InputMap service");

    ImGui::SameLine();
    ImGui::SetNextItemWidth(std::max(120.0f, ImGui::GetContentRegionAvail().x));
    ImGui::InputTextWithHint("##filter", "Filter actions...", m_filter, sizeof(m_filter));

    ImGui::PopStyleVar(2);
}

static bool ContainsCaseInsensitive(const std::string& haystack, const char* needle)
{
    if (!needle || needle[0] == '\0')
        return true;
    std::string h = haystack;
    std::string n = needle;
    std::transform(h.begin(), h.end(), h.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    return h.find(n) != std::string::npos;
}

void InputMapPanel::drawBindingList()
{
    ImGui::PushStyleColor(ImGuiCol_ChildBg, Theme::Sunken());
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 4.0f);

    if (ImGui::BeginChild("##inputmap_list", ImVec2(0, 0), true))
    {
        const ImGuiTableFlags tableFlags =
            ImGuiTableFlags_RowBg |
            ImGuiTableFlags_BordersInnerH |
            ImGuiTableFlags_ScrollY |
            ImGuiTableFlags_SizingStretchProp;

        if (ImGui::BeginTable("##bindings_table", 3, tableFlags))
        {
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthStretch, 1.2f);
            ImGui::TableSetupColumn("Key Binding", ImGuiTableColumnFlags_WidthStretch, 1.0f);
            ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 108.0f);
            ImGui::TableHeadersRow();

            int deleteIdx = -1;
            auto beforeDelete = m_bindings;
            int visibleCount = 0;

            for (int i = 0; i < (int)m_bindings.size(); i++)
            {
                auto& b = m_bindings[i];
                const char* keyLabel = glfwKeyName(b.glfwKey);
                if (!ContainsCaseInsensitive(b.action, m_filter) &&
                    !ContainsCaseInsensitive(keyLabel, m_filter))
                {
                    continue;
                }

                ++visibleCount;
                ImGui::PushID(i);
                ImGui::TableNextRow(ImGuiTableRowFlags_None, 28.0f);

                const bool selected = (m_selectedIndex == i);

                ImGui::TableSetColumnIndex(0);
                ImGui::AlignTextToFramePadding();
                if (ImGui::Selectable(
                    b.action.c_str(),
                    selected,
                    ImGuiSelectableFlags_AllowOverlap | ImGuiSelectableFlags_SpanAllColumns,
                    ImVec2(0.0f, 24.0f)))
                {
                    m_selectedIndex = i;
                }

                if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
                {
                    m_editingIndex = i;
                    m_editKey = b.glfwKey;
                    m_waitingForKey = false;
                    m_openEditPopup = true;
                }

                ImGui::TableSetColumnIndex(1);
                ImGui::AlignTextToFramePadding();
                ImGui::TextColored(Theme::AccentText(), "%s", keyLabel);

                ImGui::TableSetColumnIndex(2);
                ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 2.0f));
                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
                if (ImGui::SmallButton("Edit"))
                {
                    m_editingIndex = i;
                    m_editKey = b.glfwKey;
                    m_waitingForKey = false;
                    m_openEditPopup = true;
                }
                ImGui::SameLine(0.0f, 4.0f);
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.35f, 0.14f, 0.14f, 0.7f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Theme::DangerFillHover());
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, Theme::DangerFillActive());
                ImGui::PushStyleColor(ImGuiCol_Text, Theme::OnAccent());
                if (ImGui::SmallButton("Del"))
                    deleteIdx = i;
                ImGui::PopStyleColor(4);
                ImGui::PopStyleVar(2);

                ImGui::PopID();
            }

            ImGui::EndTable();

            if (deleteIdx >= 0 && deleteIdx < (int)m_bindings.size())
            {
                m_bindings.erase(m_bindings.begin() + deleteIdx);
                if (m_selectedIndex == deleteIdx)
                    m_selectedIndex = -1;
                else if (m_selectedIndex > deleteIdx)
                    --m_selectedIndex;
                commitChange(beforeDelete);
            }

            if (visibleCount == 0)
            {
                ImGui::Dummy(ImVec2(0.0f, 16.0f));
                const char* msg = m_bindings.empty()
                    ? "No actions defined. Click '+ Add Action' to start."
                    : "No actions match your filter.";
                const float w = ImGui::GetContentRegionAvail().x;
                const float tw = ImGui::CalcTextSize(msg).x;
                ImGui::SetCursorPosX(std::max(0.0f, (w - tw) * 0.5f));
                ImGui::TextDisabled("%s", msg);
            }
        }
    }
    ImGui::EndChild();

    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}


void InputMapPanel::drawAddBindingPopup()
{
    if (!ImGui::BeginPopup("AddBindingPopup"))
        return;

    ImGui::Text("New Action");
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::SetNextItemWidth(200.0f);

    ImGui::InputTextWithHint(
        "##newaction",
        "Action name (e.g. jump)",
        m_newAction,
        sizeof(m_newAction)
    );

    ImGui::Spacing();

    ImGui::Text("Key:");
    ImGui::SameLine();

    ImGui::TextColored(
        ImVec4(0.78f, 0.76f, 0.72f, 1.0f),
        "%s",
        glfwKeyName(m_newKey)
    );

    ImGui::Spacing();

    if (m_waitingForKey)
    {
        ImGui::TextColored(
            ImVec4(0.70f, 0.68f, 0.64f, 1.0f),
            "Listening... Press any key or mouse button."
        );

        if (ImGui::Button("Stop Listening"))
            m_waitingForKey = false;
    }
    else
    {
        if (ImGui::Button("Press a Key..."))
            m_waitingForKey = true;
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    const bool canAdd =
        m_newAction[0] != '\0' &&
        m_newKey != GLFW_KEY_UNKNOWN &&
        !m_waitingForKey;

    if (!canAdd)
        ImGui::BeginDisabled();

    if (ImGui::Button("Add", ImVec2(90, 0)))
    {
        BindingEntry entry;
        entry.action = m_newAction;
        entry.glfwKey = m_newKey;

        auto before = m_bindings;
        m_bindings.push_back(entry);
        commitChange(before);

        m_waitingForKey = false;
        ImGui::CloseCurrentPopup();
    }

    if (!canAdd)
        ImGui::EndDisabled();

    ImGui::SameLine();

    if (ImGui::Button("Cancel", ImVec2(90, 0)))
    {
        m_waitingForKey = false;
        ImGui::CloseCurrentPopup();
    }

    ImGui::EndPopup();
}


void InputMapPanel::drawEditBindingPopup()
{
    if (m_editingIndex < 0 ||
        m_editingIndex >= (int)m_bindings.size())
    {
        return;
    }

    if (!ImGui::BeginPopup("EditBindingPopup"))
        return;

    auto& b = m_bindings[m_editingIndex];

    ImGui::Text("Edit: %s", b.action.c_str());

    ImGui::Separator();
    ImGui::Spacing();

    ImGui::Text("Current Key:");
    ImGui::SameLine();

    ImGui::TextColored(
        ImVec4(0.78f, 0.76f, 0.72f, 1.0f),
        "%s",
        glfwKeyName(m_editKey)
    );

    ImGui::Spacing();

    if (m_waitingForKey)
    {
        ImGui::TextColored(
            ImVec4(0.70f, 0.68f, 0.64f, 1.0f),
            "Listening... Press any key or mouse button."
        );

        if (ImGui::Button("Stop Listening"))
            m_waitingForKey = false;
    }
    else
    {
        if (ImGui::Button("Press a Key..."))
            m_waitingForKey = true;
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    const bool canSave =
        m_editKey != GLFW_KEY_UNKNOWN &&
        !m_waitingForKey;

    if (!canSave)
        ImGui::BeginDisabled();

    if (ImGui::Button("Save", ImVec2(90, 0)))
    {
        auto before = m_bindings;
        b.glfwKey = m_editKey;
        commitChange(before);

        m_editingIndex = -1;
        m_waitingForKey = false;

        ImGui::CloseCurrentPopup();
    }

    if (!canSave)
        ImGui::EndDisabled();

    ImGui::SameLine();

    if (ImGui::Button("Cancel", ImVec2(90, 0)))
    {
        m_editingIndex = -1;
        m_waitingForKey = false;

        ImGui::CloseCurrentPopup();
    }

    ImGui::EndPopup();
}

void InputMapPanel::pushToInputMap()
{
    if (!m_inputMap)
        return;

    m_inputMap->ClearBindings();
    for (const auto& b : m_bindings)
        m_inputMap->Bind(b.action, b.glfwKey);
}

void InputMapPanel::commitChange(const std::vector<BindingEntry>& before)
{
    std::vector<BindingEntry> after = m_bindings;

    // Execute() runs the redo lambda once, which applies and saves the change
    m_ctx->history.Execute(std::make_unique<LambdaCommand>(
        [this, after]
        {
            m_bindings = after;
            m_selectedIndex = -1;
            applyBindings();
        },
        [this, before]
        {
            m_bindings = before;
            m_selectedIndex = -1;
            applyBindings();
        }));
}

void InputMapPanel::applyBindings()
{
    pushToInputMap();

    if (!m_settings)
        return;

    auto& out = m_settings->Input();
    out.clear();
    for (const auto& b : m_bindings)
        out.push_back({ b.action, b.glfwKey });

    if (!m_settings->Save())
        Debug::LogError("[Input] Failed to write settings.json");
}