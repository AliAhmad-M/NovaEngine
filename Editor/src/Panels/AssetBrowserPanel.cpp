#define _CRT_SECURE_NO_WARNINGS
#include <Editor/Panels/AssetBrowserPanel.h>
#include <Editor/Theme.h>
#include <Editor/EditorIcons.h>
#include <Editor/Panels/ScenePanel.h>
#include <Editor/FilePicker.h>
#include <Editor/AssetPath.h>
#include <Editor/Scene/SceneSerializer.h>
#include <Core/Services.h>
#include <imgui.h>
#include <algorithm>
#include <cstring>
#include <cstdio>
#include <fstream>
#include <cfloat>
#include <iterator>
#include <unordered_set>

using namespace Nova::Editor;

namespace
{
    std::string lowerExt(const std::string& filename)
    {
        std::string ext = std::filesystem::path(filename).extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
        return ext;
    }

    // Large glyph shown on an asset card
    const char* entryGlyph(const AssetEntry& e)
    {
        if (e.isDirectory) return ICON_FA_FOLDER;
        switch (e.type)
        {
        case AssetType::Texture: return ICON_FA_IMAGE;
        case AssetType::Scene:   return ICON_FA_MOUNTAIN_SUN;
        case AssetType::Font:    return ICON_FA_FONT;
        case AssetType::Audio:   return ICON_FA_MUSIC;
        case AssetType::Script:  return ICON_FA_FILE_CODE;
        default: break;
        }
        const std::string ext = lowerExt(e.filename);
        if (e.filename == ".gitignore" || e.filename == ".gitattributes") return ICON_FA_CODE_BRANCH;
        if (ext == ".txt" || ext == ".md" || ext == ".cmake") return ICON_FA_FILE_LINES;
        if (ext == ".json" || ext == ".ini" || ext == ".yaml" || ext == ".yml" || ext == ".toml") return ICON_FA_GEAR;
        if (ext == ".zip" || ext == ".7z" || ext == ".rar") return ICON_FA_FILE_ZIPPER;
        return ICON_FA_FILE;
    }

    // Large icon font loaded in EditorApp (falls back to the default font)
    ImFont* bigIconFont()
    {
        ImGuiIO& io = ImGui::GetIO();
        return io.Fonts->Fonts.Size > 2 ? io.Fonts->Fonts[2] : ImGui::GetFont();
    }

    // Truncate a label with "..." so it fits in maxW
    std::string fitLabel(const std::string& text, float maxW)
    {
        if (ImGui::CalcTextSize(text.c_str()).x <= maxW) return text;
        const float ellW = ImGui::CalcTextSize("...").x;
        size_t n = text.size();
        while (n > 0)
        {
            --n;
            while (n > 0 && (text[n] & 0xC0) == 0x80) --n;  // don't split a UTF-8 sequence
            if (ImGui::CalcTextSize(text.c_str(), text.c_str() + n).x + ellW <= maxW) break;
        }
        return text.substr(0, n) + "...";
    }
}

AssetBrowserPanel::AssetBrowserPanel(Context* ctx)
    : m_ctxRef(ctx)
{
    m_contentLoaderRef = Services::Fetch<ContentLoader>();

    m_iconFolder    = m_contentLoaderRef->LoadTexture("assets/icons/icon_folder.png");
    m_iconTexture   = m_contentLoaderRef->LoadTexture("assets/icons/icon_texture.png");
    m_iconScene     = m_contentLoaderRef->LoadTexture("assets/icons/icon_scene.png");
    m_iconAudio     = m_contentLoaderRef->LoadTexture("assets/icons/icon_audio.png");
    m_iconScript    = m_contentLoaderRef->LoadTexture("assets/icons/icon_script.png");
    m_iconFont      = m_contentLoaderRef->LoadTexture("assets/icons/icon_font.png");
    m_iconFolderNew = m_contentLoaderRef->LoadTexture("assets/icons/folder.png");
}

AssetType AssetBrowserPanel::classifyExtension(const std::string& ext) const
{
    if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" ||
        ext == ".bmp" || ext == ".tga")  return AssetType::Texture;
    if (ext == ".jso" || ext == ".nvsn") return AssetType::Scene;
    if (ext == ".ttf" || ext == ".otf")  return AssetType::Font;
    if (ext == ".wav" || ext == ".ogg" || ext == ".mp3") return AssetType::Audio;
    if (ext == ".cpp" || ext == ".h" || ext == ".hpp" || ext == ".c" || ext == ".inl") return AssetType::Script;
    return AssetType::Unknown;
}

const char* AssetBrowserPanel::assetTypeLabel(AssetType t, bool isDir) const
{
    if (isDir) return "FOLDER";
    switch (t)
    {
    case AssetType::Texture: return "TEXTURE";
    case AssetType::Scene:   return "SCENE";
    case AssetType::Font:    return "FONT";
    case AssetType::Audio:   return "AUDIO";
    case AssetType::Script:  return "SCRIPT";
    default:                 return "FILE";
    }
}

ImVec4 AssetBrowserPanel::assetTypeColor(AssetType t, bool isDir) const
{
    if (isDir) return Theme::Rgb(234, 186, 82);                  // Folder yellow
    switch (t)
    {
    case AssetType::Texture: return Theme::Rgb(168, 130, 255);   // Purple
    case AssetType::Scene:   return Theme::Accent();             // Blue
    case AssetType::Font:    return Theme::Rgb(210, 210, 215);   // Light gray
    case AssetType::Audio:   return Theme::Rgb(240, 120, 160);   // Pink
    case AssetType::Script:  return Theme::Rgb(92, 190, 122);    // Green
    default:                 return Theme::Rgb(150, 155, 165);   // Neutral
    }
}

GLuint AssetBrowserPanel::getEntryIcon(const AssetEntry& entry) const
{
    if (entry.isDirectory) 
        return m_iconFolder ? m_iconFolder->GetHandle() : 0;

    switch (entry.type)
    {
        case AssetType::Texture:  
            return m_iconTexture ? m_iconTexture->GetHandle() : 0;
        case AssetType::Scene:    
            return m_iconScene ? m_iconScene->GetHandle() : 0;
        case AssetType::Audio:    
            return m_iconAudio ? m_iconAudio->GetHandle() : 0;
        case AssetType::Font:     
            return m_iconFont ? m_iconFont->GetHandle() : 0;
        case AssetType::Script:
            return m_iconScript ? m_iconScript->GetHandle() : 0;
        default:                  
            return m_iconScript ? m_iconScript->GetHandle() : 0;
    }
}

void AssetBrowserPanel::refresh()
{
    m_entries.clear();

    if (!std::filesystem::exists(m_currentPath) || !std::filesystem::is_directory(m_currentPath))
        return;

    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(m_currentPath, ec))
    {
        if (ec) continue;

        AssetEntry a;
        a.path = entry.path().string();
        a.filename = entry.path().filename().string();
        a.isDirectory = entry.is_directory(ec);

        if (!a.isDirectory)
        {
            a.fileSize = entry.file_size(ec);
            std::string ext = entry.path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
            a.type = classifyExtension(ext);
        }

        m_entries.push_back(std::move(a));
    }

    // Directories first, then alphabetical
    std::sort(m_entries.begin(), m_entries.end(), [](const AssetEntry& a, const AssetEntry& b) 
    {
        if (a.isDirectory != b.isDirectory) return a.isDirectory > b.isDirectory;
        return a.filename < b.filename;
    });
}

void AssetBrowserPanel::SetRoot(const std::filesystem::path& root)
{
    m_rootPath = root;
    m_currentPath = root;
    m_selectedFile.clear();
    refresh();
}

void AssetBrowserPanel::importAsset()
{
    std::string src = OpenNativeFileDialog("Import Asset into Project", "All Files (*.*)", "*.*");
    if (!src.empty())
    {
        std::filesystem::path srcPath(src);
        std::filesystem::path dstPath = m_currentPath / srcPath.filename();
        std::error_code ec;
        std::filesystem::copy_file(srcPath, dstPath, std::filesystem::copy_options::overwrite_existing, ec);
        if (!ec)
        {
            refresh();
            m_selectedFile = dstPath.string();
        }
    }
}

void AssetBrowserPanel::createNewFolder(const std::string& name)
{
    std::string safeName = name.empty() ? "NewFolder" : name;
    std::filesystem::path target = m_currentPath / safeName;
    std::error_code ec;

    // Avoid collision
    int suffix = 1;
    while (std::filesystem::exists(target, ec))
    {
        target = m_currentPath / (safeName + "_" + std::to_string(suffix++));
    }

    std::filesystem::create_directories(target, ec);
    refresh();
    m_selectedFile = target.string();
}

void AssetBrowserPanel::createNewScene(const std::string& name)
{
    std::string safeName = name.empty() ? "NewScene" : name;
    std::filesystem::path target = m_currentPath / (safeName + ".nvsn");
    std::error_code ec;

    int suffix = 1;
    while (std::filesystem::exists(target, ec))
    {
        target = m_currentPath / (safeName + "_" + std::to_string(suffix++) + ".nvsn");
    }

    Scene newScene(target.stem().string());
    newScene.SetFilePath(target.string());
    SceneSerializer serializer;
    serializer.Save(newScene, target.string());

    refresh();
    m_selectedFile = target.string();

    if (m_ctxRef && m_ctxRef->scenePanelRef)
        m_ctxRef->scenePanelRef->OpenSceneTab(target.string());
}

void AssetBrowserPanel::Draw()
{
    ImGui::Begin(NOVA_WIN_ASSETS);

    drawToolbar();
    drawBreadcrumbs();
    ImGui::Separator();

    // Keyboard shortcuts
    if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !m_selectedFile.empty())
    {
        if (ImGui::IsKeyPressed(ImGuiKey_Delete))
        {
            m_itemToDelete = m_selectedFile;
            m_showDeleteModal = true;
        }
        else if (ImGui::IsKeyPressed(ImGuiKey_F2))
        {
            m_itemToRename = m_selectedFile;
            std::string fn = std::filesystem::path(m_selectedFile).filename().string();
            std::strncpy(m_renameBuf, fn.c_str(), sizeof(m_renameBuf) - 1);
            m_showRenameModal = true;
        }
    }

    // Directory file tree and grid
    float leftWidth = 200.0f;
    // Leave room for the status bar (separator + one text line) so the panel never scrolls
    const float statusH = ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y;
    ImGui::PushStyleColor(ImGuiCol_ChildBg, Theme::Sunken());
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 4.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6.0f, 6.0f));
    ImGui::BeginChild("##DirTree", ImVec2(leftWidth, -statusH), false, ImGuiWindowFlags_AlwaysUseWindowPadding);
    drawDirectoryTree(m_rootPath);
    ImGui::EndChild();
    ImGui::PopStyleVar();

    ImGui::SameLine();

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 10.0f));
    ImGui::BeginChild("##ContentGrid", ImVec2(0, -statusH), false, ImGuiWindowFlags_AlwaysUseWindowPadding);
    drawContentGrid();
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();

    drawStatusBar();
    drawModals();

    ImGui::End();
}

void AssetBrowserPanel::drawToolbar()
{
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 4.0f));

    // Navigation (flat icon buttons)
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
    bool canGoUp = (m_currentPath != m_rootPath && m_currentPath.has_parent_path());
    ImGui::BeginDisabled(!canGoUp);
    if (ImGui::Button(ICON_FA_ARROW_UP "##up", ImVec2(32.0f, 0.0f)))
    {
        m_currentPath = m_currentPath.parent_path();
        refresh();
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("Go up one folder");

    ImGui::SameLine(0.0f, 2.0f);
    if (ImGui::Button(ICON_FA_ROTATE_RIGHT "##refresh", ImVec2(32.0f, 0.0f))) refresh();
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Refresh");
    ImGui::PopStyleColor();

    // Divider
    ImGui::SameLine(0.0f, 8.0f);
    {
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float h = ImGui::GetFrameHeight();
        ImGui::GetWindowDrawList()->AddLine(ImVec2(p.x, p.y + 4.0f), ImVec2(p.x, p.y + h - 4.0f),
            Theme::U32(Theme::Border()), 1.0f);
        ImGui::Dummy(ImVec2(1.0f, h));
    }

    // Creating things
    ImGui::SameLine(0.0f, 8.0f);
    if (ImGui::Button(ICON_FA_FILE_IMPORT "  Import"))
        importAsset();
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Copy an external file into this folder");

    ImGui::SameLine();
    if (ImGui::Button(ICON_FA_FOLDER_PLUS "  New Folder"))
        m_showNewFolderModal = true;

    ImGui::SameLine();
    if (ImGui::Button(ICON_FA_FILE_CIRCLE_PLUS "  New Scene"))
        m_showNewSceneModal = true;

    ImGui::SameLine();
    if (ImGui::Button(ICON_FA_FILE_CODE "  New Script"))
    {
        if (m_ctxRef && m_ctxRef->onRequestNewScript)
            m_ctxRef->onRequestNewScript(m_currentPath.string());
    }

    // Viewing controls, right-aligned
    const float filterW = 220.0f;
    const float sizeW = 110.0f;
    const float sizeIconW = ImGui::CalcTextSize(ICON_FA_TABLE_CELLS_LARGE).x;
    const float rightW = filterW + sizeIconW + sizeW + ImGui::GetStyle().ItemSpacing.x * 3.0f;
    ImGui::SameLine(std::max(ImGui::GetWindowContentRegionMax().x - rightW, ImGui::GetCursorPosX() + 16.0f));
    ImGui::SetNextItemWidth(filterW);
    ImGui::InputTextWithHint("##filter", ICON_FA_MAGNIFYING_GLASS "  Search assets...", m_filter, sizeof(m_filter));

    ImGui::SameLine(0.0f, 12.0f);
    ImGui::TextDisabled(ICON_FA_TABLE_CELLS_LARGE);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(sizeW);
    ImGui::SliderFloat("##iconSize", &m_iconSize, 48.0f, 128.0f, "");
    if (ImGui::IsItemHovered() && !ImGui::GetDragDropPayload()) ImGui::SetTooltip("Thumbnail size: %.0f px", m_iconSize);

    ImGui::PopStyleVar();
}

void AssetBrowserPanel::drawBreadcrumbs()
{
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4.0f, 2.0f));
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Theme::RaisedHover());
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, Theme::Border());

    std::error_code ec;
    auto rel = std::filesystem::relative(m_currentPath, m_rootPath, ec);

    ImGui::Spacing();
    const bool atRoot = ec || rel == "." || rel.empty();

    // Root button
    ImGui::PushStyleColor(ImGuiCol_Text, atRoot ? Theme::Text() : Theme::TextDim());
    if (ImGui::SmallButton(ICON_FA_HOUSE "  Content"))
    {
        m_currentPath = m_rootPath;
        refresh();
    }
    ImGui::PopStyleColor();

    if (!atRoot)
    {
        std::filesystem::path accum = m_rootPath;
        const size_t partCount = (size_t)std::distance(rel.begin(), rel.end());
        size_t index = 0;
        for (auto it = rel.begin(); it != rel.end(); ++it, ++index)
        {
            const bool isLast = (index + 1 == partCount);
            accum /= *it;
            ImGui::SameLine(0, 4);
            ImGui::TextDisabled(ICON_FA_CHEVRON_RIGHT);
            ImGui::SameLine(0, 4);
            ImGui::PushStyleColor(ImGuiCol_Text, isLast ? Theme::Text() : Theme::TextDim());
            const bool clicked = ImGui::SmallButton(it->string().c_str());
            ImGui::PopStyleColor();
            if (clicked)
            {
                m_currentPath = accum;
                refresh();
                break;
            }
        }
    }
    ImGui::Spacing();

    ImGui::PopStyleColor(3);
    ImGui::PopStyleVar();
}

void AssetBrowserPanel::drawDirectoryTree(const std::filesystem::path& root)
{
    std::error_code ec;
    if (!std::filesystem::is_directory(root, ec)) return;

    auto tmp = root;
    if (!tmp.has_filename())
        tmp = tmp.parent_path();
    std::string label = tmp.filename().string();
    if (label.empty()) label = "Content";

    std::vector<std::filesystem::path> subDirs;
    for (const auto& e : std::filesystem::directory_iterator(root, ec))
        if (e.is_directory(ec))
            subDirs.push_back(e.path());
    std::sort(subDirs.begin(), subDirs.end());

    constexpr float rowH = 24.0f;
    constexpr float iconSize = 16.0f;
    constexpr float iconGap = 6.0f;

    bool isCurrentDir = (root == m_currentPath);

    ImGuiTreeNodeFlags flags =
        ImGuiTreeNodeFlags_OpenOnArrow |
        ImGuiTreeNodeFlags_SpanAvailWidth |
        ImGuiTreeNodeFlags_FramePadding;
    if (isCurrentDir)     flags |= ImGuiTreeNodeFlags_Selected;
    if (subDirs.empty())  flags |= ImGuiTreeNodeFlags_Leaf;

    ImGui::PushID(root.string().c_str());

    float padY = (rowH - ImGui::GetFontSize()) * 0.5f;
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
        ImVec2(ImGui::GetStyle().FramePadding.x, padY));
    bool open = ImGui::TreeNodeEx("##node", flags);
    ImGui::PopStyleVar();

    ImVec2 rMin = ImGui::GetItemRectMin();
    ImVec2 rMax = ImGui::GetItemRectMax();

    if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen())
    {
        m_currentPath = root;
        refresh();
    }

    // Context menu on directory tree nodes
    if (ImGui::BeginPopupContextItem("##treeNodeCtx"))
    {
        ImGui::TextDisabled("%s", label.c_str());
        ImGui::Separator();
        if (ImGui::MenuItem(ICON_FA_FOLDER_PLUS "  New Folder"))
        {
            m_currentPath = root;
            m_showNewFolderModal = true;
        }
        if (ImGui::MenuItem("Show in Explorer"))
        {
#ifdef _WIN32
            std::string cmd = "explorer /select,\"" + root.string() + "\"";
            std::system(cmd.c_str());
#endif
        }
        ImGui::EndPopup();
    }

    ImDrawList* dl = ImGui::GetWindowDrawList();
    float cy = (rMin.y + rMax.y) * 0.5f;
    float x = rMin.x + ImGui::GetTreeNodeToLabelSpacing();

    const bool isRoot = (root == m_rootPath);
    const char* folderGlyph = isRoot ? ICON_FA_BOX_ARCHIVE : (open && !subDirs.empty() ? ICON_FA_FOLDER_OPEN : ICON_FA_FOLDER);
    const ImVec2 glyphSize = ImGui::CalcTextSize(folderGlyph);
    dl->AddText(ImVec2(x + (iconSize - glyphSize.x) * 0.5f, cy - glyphSize.y * 0.5f),
        Theme::U32(isRoot ? Theme::Accent() : assetTypeColor(AssetType::Unknown, true)), folderGlyph);
    x += iconSize + iconGap;

    dl->AddText(ImVec2(x, cy - ImGui::GetFontSize() * 0.5f),
        Theme::U32(isCurrentDir ? Theme::Text() : Theme::TextDim()), label.c_str());

    if (open)
    {
        for (const auto& sub : subDirs)
            drawDirectoryTree(sub);
        ImGui::TreePop();
    }

    ImGui::PopID();
}

void AssetBrowserPanel::drawContentGrid()
{
    constexpr float kPad = 8.0f;
    constexpr float kSpacing = 8.0f;
    const float cardW = m_iconSize + kPad * 2.0f;
    const float lineH = ImGui::GetTextLineHeight();
    const float cardH = m_iconSize + kPad * 2.0f + lineH + 4.0f;
    ImFont* iconFont = bigIconFont();
    static std::unordered_set<std::string> s_failedThumbs;
    const float panelW = ImGui::GetContentRegionAvail().x;
    int cols = std::max(1, (int)((panelW + kSpacing) / (cardW + kSpacing)));

    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(kSpacing, kSpacing));

    int column = 0;
    for (const auto& entry : m_entries)
    {
        if (m_filter[0] != '\0')
        {
            std::string fLower = m_filter;
            std::string eLower = entry.filename;
            std::transform(fLower.begin(), fLower.end(), fLower.begin(), ::tolower);
            std::transform(eLower.begin(), eLower.end(), eLower.begin(), ::tolower);
            if (eLower.find(fLower) == std::string::npos)
                continue;
        }

        ImGui::PushID(entry.path.c_str());
        ImGui::BeginGroup();

        const bool isSelected = (m_selectedFile == entry.path);
        const ImVec4 typeColor = assetTypeColor(entry.type, entry.isDirectory);
        const char* glyph = entryGlyph(entry);

        // Real thumbnail for images (textures are cached by the content loader)
        GLuint thumb = 0;
        if (!entry.isDirectory && entry.type == AssetType::Texture && !s_failedThumbs.count(entry.path))
        {
            if (Texture* tex = m_contentLoaderRef->LoadTexture(entry.path))
                thumb = tex->GetHandle();
            else
                s_failedThumbs.insert(entry.path);
        }

        const bool iconClicked = ImGui::InvisibleButton("##card", ImVec2(cardW, cardH));
        const bool hovered = ImGui::IsItemHovered();
        const ImVec2 cardMin = ImGui::GetItemRectMin();
        const ImVec2 cardMax = ImGui::GetItemRectMax();
        ImDrawList* dl = ImGui::GetWindowDrawList();

        // Card background
        if (isSelected)
        {
            dl->AddRectFilled(cardMin, cardMax, Theme::U32(Theme::AccentSoft()), 6.0f);
            dl->AddRect(cardMin, cardMax, Theme::U32(Theme::Accent()), 6.0f, 0, 1.5f);
        }
        else if (hovered)
        {
            dl->AddRectFilled(cardMin, cardMax, IM_COL32(255, 255, 255, 14), 6.0f);
        }

        // Thumbnail area
        const ImVec2 thumbMin(cardMin.x + kPad, cardMin.y + kPad);
        const ImVec2 thumbMax(thumbMin.x + m_iconSize, thumbMin.y + m_iconSize);
        if (thumb)
        {
            dl->AddRectFilled(thumbMin, thumbMax, Theme::U32(Theme::Raised()), 4.0f);
            dl->AddImageRounded((ImTextureID)(intptr_t)thumb, thumbMin, thumbMax,
                ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, 4.0f);
        }
        else
        {
            const float glyphPx = m_iconSize * 0.62f;
            const ImVec2 gs = iconFont->CalcTextSizeA(glyphPx, FLT_MAX, 0.0f, glyph);
            const ImVec2 gp(thumbMin.x + (m_iconSize - gs.x) * 0.5f, thumbMin.y + (m_iconSize - gs.y) * 0.5f);
            dl->AddText(iconFont, glyphPx, ImVec2(gp.x + 1.0f, gp.y + 2.0f), IM_COL32(0, 0, 0, 90), glyph);
            dl->AddText(iconFont, glyphPx, gp, Theme::U32(typeColor, hovered || isSelected ? 1.0f : 0.88f), glyph);
        }

        // Type stripe under the thumbnail for files
        if (!entry.isDirectory)
            dl->AddRectFilled(ImVec2(thumbMin.x + m_iconSize * 0.3f, thumbMax.y + 1.0f),
                ImVec2(thumbMax.x - m_iconSize * 0.3f, thumbMax.y + 3.0f), Theme::U32(typeColor, 0.8f), 1.0f);

        // Filename, centered and truncated
        const std::string label = fitLabel(entry.filename, cardW - 6.0f);
        const float textW = ImGui::CalcTextSize(label.c_str()).x;
        dl->AddText(ImVec2(cardMin.x + (cardW - textW) * 0.5f, thumbMax.y + 6.0f),
            Theme::U32(isSelected || hovered ? Theme::Text() : Theme::TextDim()), label.c_str());

        if (!entry.isDirectory && ImGui::BeginDragDropSource())
        {
            ImGui::SetDragDropPayload(kAssetPayload, entry.path.c_str(), entry.path.size() + 1);
            if (thumb)
                ImGui::Image((ImTextureID)(intptr_t)thumb, ImVec2(32, 32));
            else
                ImGui::TextColored(typeColor, "%s", glyph);
            ImGui::SameLine();
            ImGui::TextUnformatted(entry.filename.c_str());
            ImGui::EndDragDropSource();
        }

        // Detect double click
        if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
        {
            if (entry.isDirectory)
            {
                m_currentPath = std::filesystem::path(entry.path);
                refresh();
                ImGui::EndGroup();
                ImGui::PopID();
                break;
            }
            else
            {
                m_lastSelectedPath = entry.path;
                if (entry.type == AssetType::Scene && m_ctxRef && m_ctxRef->scenePanelRef)
                {
                    m_ctxRef->scenePanelRef->OpenSceneTab(entry.path);
                }
                else if (entry.type == AssetType::Script && m_ctxRef && m_ctxRef->onOpenScript)
                {
                    m_ctxRef->onOpenScript(entry.path, 1);
                }
            }
        }

        // Context menu for each asset
        if (ImGui::BeginPopupContextItem("##assetCtx"))
        {
            ImGui::TextDisabled("%s", entry.filename.c_str());
            ImGui::Separator();

            if (entry.isDirectory)
            {
                if (ImGui::MenuItem(ICON_FA_FOLDER_OPEN "  Open Folder"))
                {
                    m_currentPath = std::filesystem::path(entry.path);
                    refresh();
                }
            }
            else
            {
                if (entry.type == AssetType::Scene && ImGui::MenuItem(ICON_FA_UP_RIGHT_FROM_SQUARE "  Open in Scene Editor"))
                {
                    if (m_ctxRef && m_ctxRef->scenePanelRef)
                        m_ctxRef->scenePanelRef->OpenSceneTab(entry.path);
                }
                if (entry.type == AssetType::Script)
                {
                    if (ImGui::MenuItem(ICON_FA_CODE "  Open in Code Editor"))
                    {
                        if (m_ctxRef && m_ctxRef->onOpenScript)
                            m_ctxRef->onOpenScript(entry.path, 1);
                    }
                    if (ImGui::MenuItem(ICON_FA_UP_RIGHT_FROM_SQUARE "  Open in Visual Studio"))
                    {
                        if (m_ctxRef && m_ctxRef->onOpenExternalScript)
                            m_ctxRef->onOpenExternalScript(entry.path, 1);
                    }
                }
            }

            if (ImGui::MenuItem(ICON_FA_FOLDER_OPEN "  Show in Explorer"))
            {
#ifdef _WIN32
                std::string cmd = "explorer /select,\"" + entry.path + "\"";
                std::system(cmd.c_str());
#endif
            }

            if (ImGui::MenuItem(ICON_FA_PEN "  Rename", "F2"))
            {
                m_itemToRename = entry.path;
                std::strncpy(m_renameBuf, entry.filename.c_str(), sizeof(m_renameBuf) - 1);
                m_showRenameModal = true;
            }

            if (ImGui::MenuItem(ICON_FA_COPY "  Copy Full Path"))
            {
                ImGui::SetClipboardText(entry.path.c_str());
            }

            ImGui::Separator();
            ImGui::PushStyleColor(ImGuiCol_Text, Theme::Danger());
            if (ImGui::MenuItem(ICON_FA_TRASH_CAN "  Delete", "Del"))
            {
                m_itemToDelete = entry.path;
                m_showDeleteModal = true;
            }
            ImGui::PopStyleColor();

            ImGui::EndPopup();
        }

        if (ImGui::IsItemHovered() && !ImGui::GetDragDropPayload())
        {
            ImGui::BeginTooltip();
            ImGui::TextUnformatted(entry.filename.c_str());
            ImGui::TextColored(typeColor, "%s  %s", glyph, assetTypeLabel(entry.type, entry.isDirectory));
            ImGui::EndTooltip();
        }

        ImGui::EndGroup();

        if (iconClicked || (ImGui::IsItemHovered() && ImGui::IsMouseClicked(0)))
        {
            m_selectedFile = entry.path;
        }

        ImGui::PopID();

        column++;
        if (column < cols)
            ImGui::SameLine();
        else
            column = 0;
    }

    // Right click on blank background of content grid
    if (ImGui::BeginPopupContextWindow("##GridBgCtx", ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems))
    {
        if (ImGui::MenuItem(ICON_FA_FOLDER_PLUS "  New Folder")) m_showNewFolderModal = true;
        if (ImGui::MenuItem(ICON_FA_FILE_CIRCLE_PLUS "  New Scene"))  m_showNewSceneModal = true;
        if (ImGui::MenuItem(ICON_FA_FILE_CODE "  New Script"))
        {
            if (m_ctxRef && m_ctxRef->onRequestNewScript)
                m_ctxRef->onRequestNewScript(m_currentPath.string());
        }
        if (ImGui::MenuItem(ICON_FA_FILE_IMPORT "  Import Asset...")) importAsset();
        ImGui::Separator();
        if (ImGui::MenuItem(ICON_FA_FOLDER_OPEN "  Show in Explorer"))
        {
#ifdef _WIN32
            std::string cmd = "explorer \"" + m_currentPath.string() + "\"";
            std::system(cmd.c_str());
#endif
        }
        if (ImGui::MenuItem(ICON_FA_ROTATE_RIGHT "  Refresh")) refresh();
        ImGui::EndPopup();
    }

    ImGui::PopStyleVar();
}

void AssetBrowserPanel::drawStatusBar()
{
    ImGui::Separator();

    std::string status = std::string(ICON_FA_LAYER_GROUP "  ") + std::to_string(m_entries.size()) + (m_entries.size() == 1 ? " item" : " items");

    if (!m_selectedFile.empty())
    {
        std::filesystem::path p(m_selectedFile);
        status += "      " ICON_FA_CIRCLE_CHECK "  " + p.filename().string();
        std::error_code ec;
        if (std::filesystem::is_regular_file(p, ec))
        {
            auto sizeBytes = std::filesystem::file_size(p, ec);
            if (!ec)
            {
                char sizeBuf[64];
                if (sizeBytes >= 1024 * 1024)
                    std::snprintf(sizeBuf, sizeof(sizeBuf), " (%.1f MB)", sizeBytes / (1024.0f * 1024.0f));
                else if (sizeBytes >= 1024)
                    std::snprintf(sizeBuf, sizeof(sizeBuf), " (%.1f KB)", sizeBytes / 1024.0f);
                else
                    std::snprintf(sizeBuf, sizeof(sizeBuf), " (%llu B)", (unsigned long long)sizeBytes);
                status += sizeBuf;
            }
        }
    }

    ImGui::TextDisabled("%s", status.c_str());
}

void AssetBrowserPanel::drawModals()
{
    // Delete Confirmation Modal
    if (m_showDeleteModal)
    {
        ImGui::OpenPopup("Delete Asset?##modal");
        m_showDeleteModal = false;
    }

    if (ImGui::BeginPopupModal("Delete Asset?##modal", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        std::filesystem::path p(m_itemToDelete);
        ImGui::Text("Are you sure you want to permanently delete:\n\"%s\"?", p.filename().string().c_str());
        ImGui::Spacing();
        ImGui::TextDisabled("This operation cannot be undone.");
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        ImGui::PushStyleColor(ImGuiCol_Button, Theme::DangerFill());
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Theme::DangerFillHover());
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, Theme::DangerFillActive());
        ImGui::PushStyleColor(ImGuiCol_Text, Theme::OnAccent());
        if (ImGui::Button("Delete", ImVec2(100, 0)))
        {
            std::error_code ec;
            std::filesystem::remove_all(m_itemToDelete, ec);
            if (m_selectedFile == m_itemToDelete)
                m_selectedFile.clear();
            m_itemToDelete.clear();
            refresh();
            ImGui::CloseCurrentPopup();
        }
        ImGui::PopStyleColor(4);

        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(100, 0)))
        {
            m_itemToDelete.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    // Rename Modal
    if (m_showRenameModal)
    {
        ImGui::OpenPopup("Rename Asset##modal");
        m_showRenameModal = false;
    }

    if (ImGui::BeginPopupModal("Rename Asset##modal", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::Text("Enter new name:");
        ImGui::SetNextItemWidth(300.0f);
        bool enterPressed = ImGui::InputText("##renameInput", m_renameBuf, sizeof(m_renameBuf), ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        if (enterPressed || ImGui::Button("Rename", ImVec2(100, 0)))
        {
            if (m_renameBuf[0] != '\0')
            {
                std::filesystem::path oldP(m_itemToRename);
                std::filesystem::path newP = oldP.parent_path() / m_renameBuf;
                std::error_code ec;
                std::filesystem::rename(oldP, newP, ec);
                if (!ec)
                {
                    m_selectedFile = newP.string();
                    refresh();
                }
            }
            ImGui::CloseCurrentPopup();
        }

        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(100, 0)))
        {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    // New Folder Modal
    if (m_showNewFolderModal)
    {
        ImGui::OpenPopup("New Folder##modal");
        m_showNewFolderModal = false;
    }

    if (ImGui::BeginPopupModal("New Folder##modal", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::Text("Folder name:");
        ImGui::SetNextItemWidth(260.0f);
        bool enterPressed = ImGui::InputText("##folderInput", m_newFolderBuf, sizeof(m_newFolderBuf), ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        if (enterPressed || ImGui::Button("Create", ImVec2(100, 0)))
        {
            createNewFolder(m_newFolderBuf);
            std::strncpy(m_newFolderBuf, "NewFolder", sizeof(m_newFolderBuf));
            ImGui::CloseCurrentPopup();
        }

        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(100, 0)))
        {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    // New Scene Modal
    if (m_showNewSceneModal)
    {
        ImGui::OpenPopup("New Scene##modal");
        m_showNewSceneModal = false;
    }

    if (ImGui::BeginPopupModal("New Scene##modal", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::Text("Scene name:");
        ImGui::SetNextItemWidth(260.0f);
        bool enterPressed = ImGui::InputText("##sceneInput", m_newSceneBuf, sizeof(m_newSceneBuf), ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        if (enterPressed || ImGui::Button("Create", ImVec2(100, 0)))
        {
            createNewScene(m_newSceneBuf);
            std::strncpy(m_newSceneBuf, "NewScene", sizeof(m_newSceneBuf));
            ImGui::CloseCurrentPopup();
        }

        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(100, 0)))
        {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}