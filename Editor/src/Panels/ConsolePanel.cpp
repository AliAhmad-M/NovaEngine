#include <Editor/Panels/ConsolePanel.h>
#include <Core/Debug.h>
#include <Editor/Theme.h>
#include <Editor/EditorIcons.h>
#include <imgui.h>
#include <algorithm>
#include <cctype>
#include <string>
#include <unordered_map>
#include <cstring>   
#include <cstdio>    

using namespace Nova::Editor;

ConsolePanel::ConsolePanel(Context* ctx) : m_ctx(ctx) {}

void ConsolePanel::Clear()
{
    Debug::Clear();
    m_selected = -1;
    m_lastCount = 0;
}

void ConsolePanel::SetSuppressLogs(bool suppress)
{
    if (m_suppressLogs && !suppress)
        Clear();
    m_suppressLogs = suppress;
}

// Icon toggle used for the toolbar options and level filters
static void ToggleButton(const char* label, bool& value, ImVec4 onColor, const char* tooltip)
{
    if (value)
    {
        ImGui::PushStyleColor(ImGuiCol_Button, Nova::Editor::Theme::Rgb(255, 255, 255, 0.08f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Nova::Editor::Theme::Rgb(255, 255, 255, 0.10f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, Nova::Editor::Theme::Rgb(255, 255, 255, 0.10f));
        ImGui::PushStyleColor(ImGuiCol_Text, onColor);
    }
    else
    {
        // Hover stays dark so the dim label keeps 7:1 contrast
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Nova::Editor::Theme::Rgb(255, 255, 255, 0.06f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, Nova::Editor::Theme::Rgb(255, 255, 255, 0.06f));
        ImGui::PushStyleColor(ImGuiCol_Text, Nova::Editor::Theme::TextDim());
    }
    if (ImGui::Button(label))
        value = !value;
    ImGui::PopStyleColor(4);
    if (tooltip && ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", tooltip);
}

static bool ParseFileLineFromLog(const std::string& msg, std::string& outFile, int& outLine)
{
    const size_t colonClose = msg.find("): ");
    if (colonClose == std::string::npos) return false;
    const size_t openParen = msg.rfind('(', colonClose);
    if (openParen == std::string::npos || openParen == 0) return false;

    const std::string pathPart = msg.substr(0, openParen);
    const std::string linePart = msg.substr(openParen + 1, colonClose - openParen - 1);
    if (pathPart.empty() || linePart.empty()) return false;

    try
    {
        outLine = std::stoi(linePart);
        outFile = pathPart;
        return outLine > 0;
    }
    catch (...)
    {
        return false;
    }
}

static bool ContainsNoCase(const std::string& hay, const char* needle)
{
    auto it = std::search(hay.begin(), hay.end(), needle, needle + strlen(needle),
        [](char a, char b) { return std::tolower((unsigned char)a) == std::tolower((unsigned char)b); });
    return it != hay.end();
}

void ConsolePanel::Draw()
{
    ImGui::Begin(NOVA_WIN_CONSOLE, nullptr, ImGuiWindowFlags_NoMove);

    static const std::vector<LogEntry> kEmptyEntries;
    const std::vector<LogEntry> copiedEntries = m_suppressLogs ? kEmptyEntries : Debug::CopyEntries();
    const auto& entries = copiedEntries;

    // Count per level (shown on the toggle buttons, like Unity)
    int nLog = 0, nInfo = 0, nWarn = 0, nError = 0;
    for (const auto& e : entries)
    {
        switch (e.level)
        {
        case Nova::LogLevel::Info:  nInfo++;  break;
        case Nova::LogLevel::Warn:  nWarn++;  break;
        case Nova::LogLevel::Error: nError++; break;
        default:                    nLog++;   break;
        }
    }

    // Toolbar
    namespace Theme = Nova::Editor::Theme;

    if (ImGui::Button(ICON_FA_TRASH_CAN "  Clear")) { Clear(); }
    ImGui::SameLine(0.0f, 4.0f);
    ToggleButton(ICON_FA_LAYER_GROUP "  Collapse", m_collapse, Theme::Text(), "Group identical messages");
    ImGui::SameLine(0.0f, 2.0f);
    ToggleButton(ICON_FA_ANGLES_DOWN "  Auto-scroll", m_autoScroll, Theme::Text(), "Follow new messages");

    // Level filters with counts
    char label[64];
    ImGui::SameLine(0.0f, 16.0f);
    std::snprintf(label, sizeof(label), ICON_FA_MESSAGE " %d##log", nLog);
    ToggleButton(label, m_showLog, Theme::Text(), "Show log messages");
    ImGui::SameLine(0.0f, 2.0f);
    std::snprintf(label, sizeof(label), ICON_FA_CIRCLE_INFO " %d##info", nInfo);
    ToggleButton(label, m_showInfo, Theme::InfoColor(), "Show info messages");
    ImGui::SameLine(0.0f, 2.0f);
    std::snprintf(label, sizeof(label), ICON_FA_TRIANGLE_EXCLAMATION " %d##warn", nWarn);
    ToggleButton(label, m_showWarn, Theme::WarnColor(), "Show warnings");
    ImGui::SameLine(0.0f, 2.0f);
    std::snprintf(label, sizeof(label), ICON_FA_CIRCLE_XMARK " %d##error", nError);
    ToggleButton(label, m_showError, Theme::ErrorColor(), "Show errors");

    // Search box on the right
    const float filterW = 220.0f;
    ImGui::SameLine(std::max(ImGui::GetWindowContentRegionMax().x - filterW, ImGui::GetCursorPosX() + 16.0f));
    ImGui::SetNextItemWidth(filterW);
    ImGui::InputTextWithHint("##filter", ICON_FA_MAGNIFYING_GLASS "  Filter...", m_filter, sizeof(m_filter));

    ImGui::Separator();

    // Log list
    const bool hasSelection = m_selected >= 0 && m_selected < (int)entries.size();
    const float detailH = hasSelection ? 110.0f : 0.0f;
    ImGui::BeginChild("##console_scroll", ImVec2(0, -detailH), false,
        ImGuiWindowFlags_HorizontalScrollbar);

    bool wasAtBottom = ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 1.0f;

    std::unordered_map<std::string, int> counts;
    if (m_collapse)
        for (const auto& e : entries)
            counts[std::to_string((int)e.level) + e.message]++;
    std::unordered_map<std::string, bool> seen;

    ImDrawList* dl = ImGui::GetWindowDrawList();
    int row = 0;

    bool rowClicked = false;

    for (int i = 0; i < (int)entries.size(); i++)
    {
        const auto& entry = entries[i];

        if (entry.level == Nova::LogLevel::Log && !m_showLog)   continue;
        if (entry.level == Nova::LogLevel::Info && !m_showInfo)  continue;
        if (entry.level == Nova::LogLevel::Warn && !m_showWarn)  continue;
        if (entry.level == Nova::LogLevel::Error && !m_showError) continue;
        if (m_filter[0] != '\0' && !ContainsNoCase(entry.message, m_filter)) continue;

        int dupCount = 1;
        if (m_collapse)
        {
            std::string key = std::to_string((int)entry.level) + entry.message;
            if (seen[key]) continue;
            seen[key] = true;
            dupCount = counts[key];
        }

        // Icon is tinted by level; message text stays readable
        ImVec4 iconColor;
        ImVec4 color;
        const char* icon;
        switch (entry.level)
        {
        case Nova::LogLevel::Info:  iconColor = Nova::Editor::Theme::InfoColor();  color = Nova::Editor::Theme::Text(); icon = ICON_FA_CIRCLE_INFO;          break;
        case Nova::LogLevel::Warn:  iconColor = Nova::Editor::Theme::WarnColor();  color = ImVec4(0.95f, 0.85f, 0.62f, 1.0f); icon = ICON_FA_TRIANGLE_EXCLAMATION; break;
        case Nova::LogLevel::Error: iconColor = Nova::Editor::Theme::ErrorColor(); color = ImVec4(0.98f, 0.66f, 0.64f, 1.0f); icon = ICON_FA_CIRCLE_XMARK;         break;
        default:                    iconColor = Nova::Editor::Theme::TextDim();    color = Nova::Editor::Theme::Text(); icon = ICON_FA_MESSAGE;              break;
        }

        // Striped background
        ImVec2 p = ImGui::GetCursorScreenPos();
        float w = ImGui::GetContentRegionAvail().x;
        if (row % 2 == 1)
            dl->AddRectFilled(p, ImVec2(p.x + w, p.y + ImGui::GetTextLineHeightWithSpacing()),
                IM_COL32(255, 255, 255, 10));
        row++;

        ImGui::PushID(i);
        ImGui::PushStyleColor(ImGuiCol_Text, color);
        bool clicked = ImGui::Selectable("##row", m_selected == i,
            ImGuiSelectableFlags_AllowOverlap, ImVec2(0, 0));
        ImGui::SameLine(0, 4.0f);
        ImGui::TextColored(iconColor, "%s", icon);
        ImGui::SameLine(0, 8.0f);
        ImGui::TextUnformatted(entry.message.c_str());
        ImGui::PopStyleColor();
        if (m_collapse && dupCount > 1)
        {
            ImGui::SameLine(0, 10.0f);
            ImGui::TextDisabled("(%d)", dupCount);
        }

        if (clicked) { m_selected = i; rowClicked = true; }

        if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
        {
            std::string file;
            int line = 0;
            if (ParseFileLineFromLog(entry.message, file, line) && m_ctx && m_ctx->onOpenScript)
                m_ctx->onOpenScript(file, line);
        }

        if (ImGui::BeginPopupContextItem("##rowctx"))
        {
            std::string file;
            int line = 0;
            if (ParseFileLineFromLog(entry.message, file, line) && m_ctx && m_ctx->onOpenScript)
            {
                if (ImGui::MenuItem("Open in Code Editor"))
                    m_ctx->onOpenScript(file, line);
            }
            if (ImGui::MenuItem("Copy"))
                ImGui::SetClipboardText(entry.message.c_str());
            ImGui::EndPopup();
        }
        ImGui::PopID();
    }

    // Only stick to the bottom if the user was already there and new logs arrived
    if (m_autoScroll && wasAtBottom && entries.size() != m_lastCount)
        ImGui::SetScrollHereY(1.0f);
    m_lastCount = entries.size();

    ImGui::EndChild();

    
    // Detail pane: only drawn while a message is selected
    bool detailHovered = false;
    if (hasSelection)
    {
        ImGui::BeginChild("##console_detail", ImVec2(0, 0), true);
        detailHovered = ImGui::IsWindowHovered();
        ImGui::TextWrapped("%s", entries[m_selected].message.c_str());
        ImGui::EndChild();
    }

    // Clicking anywhere else deselects and hides the pane
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !rowClicked && !detailHovered
        && ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByPopup)
        && !ImGui::IsAnyItemHovered())
        m_selected = -1;

    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
        !ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows))
        m_selected = -1;

    ImGui::End();
}