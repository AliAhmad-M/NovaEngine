#define _CRT_SECURE_NO_WARNINGS
#include <Editor/Panels/CodeEditorPanel.h>
#include <Editor/EditorIcons.h>
#include <Editor/Theme.h>
#include <Editor/AssetPath.h>
#include <Core/Debug.h>
#include <Core/Services.h>

#include <imgui_internal.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

namespace fs = std::filesystem;
using namespace Nova::Editor;

namespace
{
    const std::unordered_set<std::string>& CppKeywords()
    {
        static const std::unordered_set<std::string> kWords = {
            "alignas", "alignof", "and", "asm", "auto", "break", "case", "catch", "class",
            "const", "constexpr", "const_cast", "continue", "decltype", "default", "delete",
            "do", "dynamic_cast", "else", "enum", "explicit", "export", "extern", "false",
            "final", "for", "friend", "goto", "if", "inline", "mutable", "namespace", "new",
            "noexcept", "not", "nullptr", "operator", "or", "override", "private", "protected",
            "public", "register", "reinterpret_cast", "return", "sizeof", "static",
            "static_assert", "static_cast", "struct", "switch", "template", "this", "throw",
            "true", "try", "typedef", "typeid", "typename", "union", "using", "virtual",
            "volatile", "while"
        };
        return kWords;
    }

    const std::unordered_set<std::string>& CppTypesAndNova()
    {
        static const std::unordered_set<std::string> kTypes = {
            "bool", "char", "double", "float", "int", "long", "short", "signed", "unsigned", "void",
            "int8_t", "int16_t", "int32_t", "int64_t", "uint8_t", "uint16_t", "uint32_t", "uint64_t",
            "size_t", "ptrdiff_t", "std", "string", "vector", "map", "unordered_map", "unique_ptr",
            "shared_ptr", "array", "pair", "function",
            "Nova", "Behavior", "BehaviorRegistry", "BehaviorScript", "Inspectables",
            "Vector2", "Vector3", "Vector4", "Color", "AssetPath", "Json",
            "Transform2D", "WorldTransform2D", "Sprite2D", "Camera2D", "RigidBody2D", "Tilemap2D",
            "ECS", "EntityID", "Services", "Debug", "InputMap", "Renderer", "SceneManager", "ContentLoader",
            "NOVA_FIELDS", "NOVA_FIELD", "NOVA_FIELD_NAMED", "NOVA_FIELD_RANGE", "NOVA_ASSET_FIELD",
            "REGISTER_BEHAVIOR"
        };
        return kTypes;
    }

    enum class TokenKind
    {
        Default,
        Keyword,
        Type,
        Preprocessor,
        String,
        Number,
        Comment,
        Punctuation
    };

    struct TokenSpan
    {
        int start = 0;
        int length = 0;
        TokenKind kind = TokenKind::Default;
    };

    ImU32 TokenColor(TokenKind kind)
    {
        switch (kind)
        {
        case TokenKind::Keyword:      return IM_COL32(106, 168, 245, 255); // Blue
        case TokenKind::Type:         return IM_COL32(94, 212, 196, 255);  // Teal
        case TokenKind::Preprocessor: return IM_COL32(198, 132, 232, 255); // Purple
        case TokenKind::String:       return IM_COL32(232, 164, 118, 255); // Warm orange
        case TokenKind::Number:       return IM_COL32(174, 218, 152, 255); // Soft green
        case TokenKind::Comment:      return IM_COL32(118, 146, 112, 255); // Muted green
        case TokenKind::Punctuation:  return IM_COL32(178, 182, 190, 255); // Soft gray
        default:                      return IM_COL32(226, 228, 232, 255); // Off-white
        }
    }

    bool IsIdentStart(char c)
    {
        return std::isalpha(static_cast<unsigned char>(c)) || c == '_';
    }

    bool IsIdentChar(char c)
    {
        return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
    }

    void TokenizeCppLine(const std::string& line, bool& inBlockComment, std::vector<TokenSpan>& out)
    {
        out.clear();
        const int n = static_cast<int>(line.size());
        int i = 0;

        // Check leading preprocessor line (when not inside a block comment)
        if (!inBlockComment)
        {
            int p = 0;
            while (p < n && (line[p] == ' ' || line[p] == '\t')) ++p;
            if (p < n && line[p] == '#')
            {
                if (p > 0) out.push_back({ 0, p, TokenKind::Default });
                int start = p++;
                while (p < n && (line[p] == ' ' || line[p] == '\t')) ++p;
                while (p < n && IsIdentChar(line[p])) ++p;
                out.push_back({ start, p - start, TokenKind::Preprocessor });

                // Highlight <header> or "header" after #include
                const std::string directive = line.substr(start, p - start);
                const bool isInclude = directive.find("include") != std::string::npos;
                i = p;

                if (isInclude)
                {
                    while (i < n && (line[i] == ' ' || line[i] == '\t')) ++i;
                    if (i < n && (line[i] == '<' || line[i] == '"'))
                    {
                        const char closeCh = (line[i] == '<') ? '>' : '"';
                        int sStart = i++;
                        while (i < n && line[i] != closeCh) ++i;
                        if (i < n) ++i;
                        out.push_back({ sStart, i - sStart, TokenKind::String });
                    }
                }
            }
        }

        while (i < n)
        {
            if (inBlockComment)
            {
                int start = i;
                while (i < n)
                {
                    if (i + 1 < n && line[i] == '*' && line[i + 1] == '/')
                    {
                        i += 2;
                        inBlockComment = false;
                        break;
                    }
                    ++i;
                }
                out.push_back({ start, i - start, TokenKind::Comment });
                continue;
            }

            const char c = line[i];

            // Line comment
            if (c == '/' && i + 1 < n && line[i + 1] == '/')
            {
                out.push_back({ i, n - i, TokenKind::Comment });
                break;
            }

            // Block comment start
            if (c == '/' && i + 1 < n && line[i + 1] == '*')
            {
                int start = i;
                i += 2;
                inBlockComment = true;
                while (i < n)
                {
                    if (i + 1 < n && line[i] == '*' && line[i + 1] == '/')
                    {
                        i += 2;
                        inBlockComment = false;
                        break;
                    }
                    ++i;
                }
                out.push_back({ start, i - start, TokenKind::Comment });
                continue;
            }

            // String or char literal
            if (c == '"' || c == '\'')
            {
                const char quote = c;
                int start = i++;
                while (i < n)
                {
                    if (line[i] == '\\' && i + 1 < n) { i += 2; continue; }
                    if (line[i] == quote) { ++i; break; }
                    ++i;
                }
                out.push_back({ start, i - start, TokenKind::String });
                continue;
            }

            // Number literal
            if (std::isdigit(static_cast<unsigned char>(c)) ||
                (c == '.' && i + 1 < n && std::isdigit(static_cast<unsigned char>(line[i + 1]))))
            {
                int start = i++;
                while (i < n && (std::isalnum(static_cast<unsigned char>(line[i])) || line[i] == '.' || line[i] == '\''))
                    ++i;
                out.push_back({ start, i - start, TokenKind::Number });
                continue;
            }

            // Identifier / keyword / type
            if (IsIdentStart(c))
            {
                int start = i++;
                while (i < n && IsIdentChar(line[i])) ++i;
                const std::string word = line.substr(start, i - start);
                TokenKind kind = TokenKind::Default;
                if (CppKeywords().count(word))
                    kind = TokenKind::Keyword;
                else if (CppTypesAndNova().count(word))
                    kind = TokenKind::Type;
                out.push_back({ start, i - start, kind });
                continue;
            }

            // Whitespace
            if (c == ' ' || c == '\t')
            {
                int start = i++;
                while (i < n && (line[i] == ' ' || line[i] == '\t')) ++i;
                out.push_back({ start, i - start, TokenKind::Default });
                continue;
            }

            // Punctuation
            out.push_back({ i, 1, TokenKind::Punctuation });
            ++i;
        }
    }

    // Expands tabs to 4-column visual stops for consistent hit-testing and rendering
    float MeasurePrefixWidth(ImFont* font, float fontSize, const std::string& line, int col, float spaceW)
    {
        const int limit = std::clamp(col, 0, static_cast<int>(line.size()));
        float x = 0.0f;
        int i = 0;
        while (i < limit)
        {
            if (line[i] == '\t')
            {
                const int spaces = 4 - (static_cast<int>(std::round(x / std::max(1.0f, spaceW))) % 4);
                x += spaceW * static_cast<float>(spaces);
                ++i;
            }
            else
            {
                int start = i;
                while (i < limit && line[i] != '\t') ++i;
                x += font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f,
                    line.c_str() + start, line.c_str() + i).x;
            }
        }
        return x;
    }

    int ColumnFromX(ImFont* font, float fontSize, const std::string& line, float relX, float spaceW)
    {
        if (relX <= 0.0f || line.empty())
            return 0;

        float x = 0.0f;
        const int n = static_cast<int>(line.size());
        for (int i = 0; i < n; ++i)
        {
            float cw = 0.0f;
            if (line[i] == '\t')
            {
                const int spaces = 4 - (static_cast<int>(std::round(x / std::max(1.0f, spaceW))) % 4);
                cw = spaceW * static_cast<float>(spaces);
            }
            else
            {
                cw = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, &line[i], &line[i] + 1).x;
            }
            if (relX < x + cw * 0.5f)
                return i;
            x += cw;
        }
        return n;
    }
}

CodeEditorPanel::CodeEditorPanel(Context* ctx)
    : m_ctx(ctx)
{
}

std::string CodeEditorPanel::normalizePathKey(const fs::path& p)
{
    std::error_code ec;
    fs::path norm = fs::weakly_canonical(p, ec);
    if (ec) norm = p.lexically_normal();
    std::string s = norm.generic_string();
#ifdef _WIN32
    std::transform(s.begin(), s.end(), s.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
#endif
    return s;
}

bool CodeEditorPanel::loadLinesFromDisk(const fs::path& p, std::vector<std::string>& outLines)
{
    std::ifstream f(p, std::ios::binary);
    if (!f)
        return false;

    outLines.clear();
    std::string line;
    while (std::getline(f, line))
    {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        outLines.push_back(std::move(line));
    }

    if (outLines.empty())
        outLines.emplace_back();
    return true;
}

bool CodeEditorPanel::saveLinesToDisk(const fs::path& p, const std::vector<std::string>& lines)
{
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    if (!f)
        return false;

    for (size_t i = 0; i < lines.size(); ++i)
    {
        f << lines[i];
        if (i + 1 < lines.size())
            f << '\n';
    }
    return f.good();
}

int CodeEditorPanel::findDocumentByKey(const std::string& key) const
{
    for (int i = 0; i < static_cast<int>(m_docs.size()); ++i)
        if (m_docs[i].normalizedKey == key)
            return i;
    return -1;
}

bool CodeEditorPanel::OpenFile(const fs::path& filePath, int line)
{
    const std::string key = normalizePathKey(filePath);
    const int existing = findDocumentByKey(key);
    if (existing >= 0)
    {
        m_tabToSelect = existing;
        m_activeDoc = existing;
        Document& doc = m_docs[existing];
        if (line >= 1)
        {
            doc.cursor.line = std::clamp(line - 1, 0, std::max(0, static_cast<int>(doc.lines.size()) - 1));
            doc.cursor.col = 0;
            clearSelection(doc);
            doc.scrollToLine = doc.cursor.line;
        }
        m_focusWindowOnce = true;
        return true;
    }

    std::vector<std::string> lines;
    if (!loadLinesFromDisk(filePath, lines))
    {
        Debug::LogError("[CodeEditor] Could not open file: %s", filePath.string().c_str());
        return false;
    }

    Document doc;
    doc.path = fs::absolute(filePath);
    doc.normalizedKey = key;
    doc.displayName = filePath.filename().string();
    doc.lines = std::move(lines);
    if (line >= 1)
    {
        doc.cursor.line = std::clamp(line - 1, 0, std::max(0, static_cast<int>(doc.lines.size()) - 1));
        doc.cursor.col = 0;
        doc.scrollToLine = doc.cursor.line;
    }

    m_docs.push_back(std::move(doc));
    m_activeDoc = static_cast<int>(m_docs.size()) - 1;
    m_tabToSelect = m_activeDoc;
    m_focusWindowOnce = true;
    return true;
}

void CodeEditorPanel::CloseAll()
{
    m_docs.clear();
    m_activeDoc = -1;
    m_tabToSelect = -1;
    m_conflicts.clear();
    m_openConflictModal = false;
    m_pendingCloseIdx = -1;
    m_openCloseModal = false;
}

bool CodeEditorPanel::HasUnsavedChanges() const
{
    for (const auto& d : m_docs)
        if (d.dirty) return true;
    return false;
}

bool CodeEditorPanel::saveDocument(Document& doc)
{
    if (!saveLinesToDisk(doc.path, doc.lines))
    {
        Debug::LogError("[CodeEditor] Failed to save '%s'", doc.path.string().c_str());
        return false;
    }

    doc.dirty = false;
    Debug::LogInfo("[CodeEditor] Saved '%s'", doc.displayName.c_str());
    if (onFileSaved)
        onFileSaved(doc.path);
    return true;
}

bool CodeEditorPanel::reloadDocumentFromDisk(Document& doc)
{
    std::vector<std::string> lines;
    if (!loadLinesFromDisk(doc.path, lines))
        return false;

    pushUndo(doc);
    doc.lines = std::move(lines);
    doc.dirty = false;
    clearSelection(doc);
    clampCursor(doc);
    return true;
}

bool CodeEditorPanel::OnExternalFileChanged(const fs::path& filePath)
{
    const std::string key = normalizePathKey(filePath);
    const int idx = findDocumentByKey(key);
    if (idx < 0)
        return false;

    Document& doc = m_docs[idx];
    if (!doc.dirty)
    {
        reloadDocumentFromDisk(doc);
        Debug::LogInfo("[CodeEditor] Reloaded '%s' from disk.", doc.displayName.c_str());
        return false;
    }

    // File has unsaved edits in the panel: queue conflict dialog (deduplicated)
    for (const auto& c : m_conflicts)
        if (c.normalizedKey == key)
            return true;

    m_conflicts.push_back({ key, doc.path });
    m_openConflictModal = true;
    return true;
}

void CodeEditorPanel::pushUndo(Document& doc)
{
    constexpr size_t kMaxUndo = 150;
    doc.undoStack.push_back({ doc.lines, doc.cursor, doc.selAnchor, doc.hasSelection });
    if (doc.undoStack.size() > kMaxUndo)
        doc.undoStack.erase(doc.undoStack.begin());
    doc.redoStack.clear();
}

void CodeEditorPanel::undo(Document& doc)
{
    if (doc.undoStack.empty()) return;
    doc.redoStack.push_back({ doc.lines, doc.cursor, doc.selAnchor, doc.hasSelection });
    UndoSnapshot snap = std::move(doc.undoStack.back());
    doc.undoStack.pop_back();
    doc.lines = std::move(snap.lines);
    doc.cursor = snap.cursor;
    doc.selAnchor = snap.selAnchor;
    doc.hasSelection = snap.hasSelection;
    doc.dirty = true;
    doc.ensureCursorVisible = true;
    clampCursor(doc);
}

void CodeEditorPanel::redo(Document& doc)
{
    if (doc.redoStack.empty()) return;
    doc.undoStack.push_back({ doc.lines, doc.cursor, doc.selAnchor, doc.hasSelection });
    UndoSnapshot snap = std::move(doc.redoStack.back());
    doc.redoStack.pop_back();
    doc.lines = std::move(snap.lines);
    doc.cursor = snap.cursor;
    doc.selAnchor = snap.selAnchor;
    doc.hasSelection = snap.hasSelection;
    doc.dirty = true;
    doc.ensureCursorVisible = true;
    clampCursor(doc);
}

bool CodeEditorPanel::hasSelection(const Document& doc) const
{
    return doc.hasSelection && doc.cursor != doc.selAnchor;
}

void CodeEditorPanel::getOrderedSelection(const Document& doc, CursorPos& outStart, CursorPos& outEnd) const
{
    if (doc.cursor < doc.selAnchor)
    {
        outStart = doc.cursor;
        outEnd = doc.selAnchor;
    }
    else
    {
        outStart = doc.selAnchor;
        outEnd = doc.cursor;
    }
}

void CodeEditorPanel::clearSelection(Document& doc)
{
    doc.hasSelection = false;
    doc.selAnchor = doc.cursor;
}

void CodeEditorPanel::clampCursor(Document& doc)
{
    if (doc.lines.empty())
        doc.lines.emplace_back();

    doc.cursor.line = std::clamp(doc.cursor.line, 0, static_cast<int>(doc.lines.size()) - 1);
    doc.cursor.col  = std::clamp(doc.cursor.col, 0, static_cast<int>(doc.lines[doc.cursor.line].size()));
    doc.selAnchor.line = std::clamp(doc.selAnchor.line, 0, static_cast<int>(doc.lines.size()) - 1);
    doc.selAnchor.col  = std::clamp(doc.selAnchor.col, 0, static_cast<int>(doc.lines[doc.selAnchor.line].size()));
}

void CodeEditorPanel::deleteSelection(Document& doc)
{
    if (!hasSelection(doc)) return;
    CursorPos s, e;
    getOrderedSelection(doc, s, e);

    if (s.line == e.line)
    {
        doc.lines[s.line].erase(s.col, e.col - s.col);
    }
    else
    {
        std::string head = doc.lines[s.line].substr(0, s.col);
        std::string tail = doc.lines[e.line].substr(e.col);
        doc.lines[s.line] = head + tail;
        doc.lines.erase(doc.lines.begin() + s.line + 1, doc.lines.begin() + e.line + 1);
    }

    doc.cursor = s;
    clearSelection(doc);
    doc.dirty = true;
}

std::string CodeEditorPanel::getSelectedText(const Document& doc) const
{
    if (!hasSelection(doc)) return {};
    CursorPos s, e;
    getOrderedSelection(doc, s, e);

    if (s.line == e.line)
        return doc.lines[s.line].substr(s.col, e.col - s.col);

    std::ostringstream oss;
    oss << doc.lines[s.line].substr(s.col) << '\n';
    for (int l = s.line + 1; l < e.line; ++l)
        oss << doc.lines[l] << '\n';
    oss << doc.lines[e.line].substr(0, e.col);
    return oss.str();
}

void CodeEditorPanel::insertText(Document& doc, const std::string& text)
{
    if (text.empty()) return;
    if (hasSelection(doc))
        deleteSelection(doc);

    std::string normalized;
    normalized.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i)
    {
        if (text[i] == '\r')
        {
            if (i + 1 < text.size() && text[i + 1] == '\n') ++i;
            normalized.push_back('\n');
        }
        else
        {
            normalized.push_back(text[i]);
        }
    }

    size_t start = 0;
    while (start <= normalized.size())
    {
        const size_t nl = normalized.find('\n', start);
        const std::string chunk = (nl == std::string::npos)
            ? normalized.substr(start)
            : normalized.substr(start, nl - start);

        if (!chunk.empty())
        {
            doc.lines[doc.cursor.line].insert(doc.cursor.col, chunk);
            doc.cursor.col += static_cast<int>(chunk.size());
        }

        if (nl == std::string::npos)
            break;

        std::string remainder = doc.lines[doc.cursor.line].substr(doc.cursor.col);
        doc.lines[doc.cursor.line].erase(doc.cursor.col);
        doc.lines.insert(doc.lines.begin() + doc.cursor.line + 1, std::move(remainder));
        doc.cursor.line++;
        doc.cursor.col = 0;
        start = nl + 1;
    }

    clearSelection(doc);
    doc.dirty = true;
    doc.ensureCursorVisible = true;
}

void CodeEditorPanel::Draw(bool* open)
{
    if (open && !*open)
        return;

    ImGui::SetNextWindowSize(ImVec2(760, 520), ImGuiCond_FirstUseEver);
    if (m_focusWindowOnce)
    {
        ImGui::SetNextWindowFocus();
        m_focusWindowOnce = false;
    }

    if (!ImGui::Begin(NOVA_WIN_CODE_EDITOR, open))
    {
        ImGui::End();
        return;
    }

    Document* activeDoc = (m_activeDoc >= 0 && m_activeDoc < static_cast<int>(m_docs.size()))
        ? &m_docs[m_activeDoc]
        : nullptr;

    drawToolbar(activeDoc);
    ImGui::Separator();

    if (m_docs.empty())
    {
        const ImVec2 avail = ImGui::GetContentRegionAvail();
        const char* msg = ICON_FA_FILE_CODE "  No script open";
        const char* hint = "Double-click a script in the Asset Browser, click Edit in the Inspector, or create a New Script.";
        const float msgW = ImGui::CalcTextSize(msg).x;
        const float hintW = ImGui::CalcTextSize(hint).x;
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + avail.y * 0.35f);
        ImGui::SetCursorPosX(std::max(12.0f, (avail.x - msgW) * 0.5f));
        ImGui::TextDisabled("%s", msg);
        ImGui::Spacing();
        ImGui::SetCursorPosX(std::max(12.0f, (avail.x - hintW) * 0.5f));
        ImGui::TextDisabled("%s", hint);
    }
    else
    {
        // Document tabs
        if (ImGui::BeginTabBar("##CodeTabs", ImGuiTabBarFlags_Reorderable | ImGuiTabBarFlags_FittingPolicyScroll))
        {
            for (int i = 0; i < static_cast<int>(m_docs.size()); ++i)
            {
                Document& d = m_docs[i];
                ImGuiTabItemFlags flags = ImGuiTabItemFlags_None;
                if (d.dirty) flags |= ImGuiTabItemFlags_UnsavedDocument;
                if (m_tabToSelect == i)
                {
                    flags |= ImGuiTabItemFlags_SetSelected;
                    m_tabToSelect = -1;
                }

                char tabLabel[256];
                std::snprintf(tabLabel, sizeof(tabLabel), "%s###codeTab%d", d.displayName.c_str(), i);

                const bool isActiveTab = (m_activeDoc == i);
                ImGui::PushStyleColor(ImGuiCol_Text, isActiveTab ? Theme::OnAccent() : Theme::Rgb(165, 168, 175));
                bool keepOpen = true;
                if (ImGui::BeginTabItem(tabLabel, &keepOpen, flags))
                {
                    m_activeDoc = i;
                    ImGui::EndTabItem();
                }
                ImGui::PopStyleColor();

                if (!keepOpen)
                {
                    if (d.dirty)
                    {
                        m_pendingCloseIdx = i;
                        m_openCloseModal = true;
                    }
                    else
                    {
                        m_docs.erase(m_docs.begin() + i);
                        if (m_docs.empty()) m_activeDoc = -1;
                        else if (m_activeDoc >= static_cast<int>(m_docs.size())) m_activeDoc = static_cast<int>(m_docs.size()) - 1;
                        break;
                    }
                }
            }
            ImGui::EndTabBar();
        }

        activeDoc = (m_activeDoc >= 0 && m_activeDoc < static_cast<int>(m_docs.size()))
            ? &m_docs[m_activeDoc]
            : nullptr;

        if (activeDoc)
            drawEditorCanvas(*activeDoc);
    }

    drawDiagnosticsBar();
    drawStatusBar(activeDoc);
    drawConflictModal();
    drawCloseConfirmModal();

    ImGui::End();
}

void CodeEditorPanel::drawToolbar(Document* activeDoc)
{
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 4.0f));

    if (ImGui::Button(ICON_FA_FILE_CODE "  New Script"))
    {
        if (m_ctx && m_ctx->onRequestNewScript)
            m_ctx->onRequestNewScript("");
    }

    ImGui::SameLine();
    ImGui::BeginDisabled(!activeDoc || !activeDoc->dirty);
    if (ImGui::Button(ICON_FA_FLOPPY_DISK "  Save"))
    {
        if (activeDoc) saveDocument(*activeDoc);
    }
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Save script and trigger hot reload (Ctrl+S)");
    ImGui::EndDisabled();

    ImGui::SameLine();
    if (ImGui::Button(ICON_FA_HAMMER "  Compile"))
    {
        if (activeDoc && activeDoc->dirty)
            saveDocument(*activeDoc);
        else if (m_ctx && m_ctx->onRebuildScripts)
            m_ctx->onRebuildScripts(false);
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Recompile GameScripts DLL (Ctrl+B)");

    ImGui::SameLine();
    ImGui::BeginDisabled(!activeDoc);
    if (ImGui::Button(ICON_FA_UP_RIGHT_FROM_SQUARE "  Visual Studio"))
    {
        if (activeDoc && m_ctx && m_ctx->onOpenExternalScript)
            m_ctx->onOpenExternalScript(activeDoc->path.string(), activeDoc->cursor.line + 1);
    }
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Open current script in Visual Studio");

    ImGui::SameLine();
    if (ImGui::Button(ICON_FA_ROTATE_RIGHT "  Reload"))
    {
        if (activeDoc)
            reloadDocumentFromDisk(*activeDoc);
    }
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Reload file contents from disk");
    ImGui::EndDisabled();

    ImGui::PopStyleVar();
}

void CodeEditorPanel::drawEditorCanvas(Document& doc)
{
    clampCursor(doc);

    // Count diagnostics to reserve footer space
    int diagCount = 0;
    if (m_ctx)
    {
        for (const auto& d : m_ctx->diagnostics)
            if (d.isError) ++diagCount;
    }

    const float diagBarH = (diagCount > 0) ? 108.0f : 0.0f;
    const float statusBarH = ImGui::GetFrameHeightWithSpacing() + 4.0f;

    // Build line -> diagnostic list map for this open file
    std::unordered_map<int, std::vector<const CompileDiagnostic*>> lineDiags;
    if (m_ctx)
    {
        for (const auto& d : m_ctx->diagnostics)
        {
            if (d.file.empty() || d.line <= 0) continue;
            if (normalizePathKey(d.file) == doc.normalizedKey)
                lineDiags[d.line - 1].push_back(&d);
        }
    }

    if (m_codeFont)
        ImGui::PushFont(m_codeFont);

    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.085f, 0.088f, 0.098f, 1.0f));
    ImGui::BeginChild("##CodeCanvas", ImVec2(0.0f, -(diagBarH + statusBarH)), true,
        ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_NoMove);

    const bool canvasFocused = ImGui::IsWindowFocused();
    if (canvasFocused)
    {
        ImGui::GetIO().WantTextInput = true;
        handleKeyboard(doc);
    }

    ImFont* font = ImGui::GetFont();
    const float fontSize = ImGui::GetFontSize();
    const float lineH = ImGui::GetTextLineHeight() + 3.0f;
    const float spaceW = std::max(4.0f, font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, " ").x);

    const int totalLines = static_cast<int>(doc.lines.size());
    const int digits = std::max(3, static_cast<int>(std::to_string(totalLines).size()));
    const float gutterW = std::max(48.0f, static_cast<float>(digits + 2) * spaceW + 18.0f);
    const float textLeftPad = 10.0f;

    // Compute content size for scrollbars
    float maxLinePx = 400.0f;
    for (const auto& l : doc.lines)
    {
        const float w = MeasurePrefixWidth(font, fontSize, l, static_cast<int>(l.size()), spaceW);
        if (w > maxLinePx) maxLinePx = w;
    }

    const ImVec2 canvasOrigin = ImGui::GetCursorScreenPos();
    const float contentW = std::max(ImGui::GetContentRegionAvail().x, gutterW + textLeftPad + maxLinePx + 64.0f);
    const float contentH = std::max(ImGui::GetContentRegionAvail().y, static_cast<float>(totalLines) * lineH + 48.0f);

    if (doc.scrollToLine >= 0)
    {
        const float targetY = std::max(0.0f, (doc.scrollToLine - 3) * lineH);
        ImGui::SetScrollY(targetY);
        doc.scrollToLine = -1;
    }
    else if (doc.ensureCursorVisible)
    {
        const float curY = doc.cursor.line * lineH;
        const float scrollY = ImGui::GetScrollY();
        const float winH = ImGui::GetWindowHeight();
        if (curY < scrollY)
            ImGui::SetScrollY(curY);
        else if (curY + lineH * 2.0f > scrollY + winH)
            ImGui::SetScrollY(curY + lineH * 2.0f - winH);

        const float curX = gutterW + textLeftPad + MeasurePrefixWidth(font, fontSize, doc.lines[doc.cursor.line], doc.cursor.col, spaceW);
        const float scrollX = ImGui::GetScrollX();
        const float winW = ImGui::GetWindowWidth();
        if (curX - gutterW - textLeftPad < scrollX)
            ImGui::SetScrollX(std::max(0.0f, curX - gutterW - textLeftPad - 24.0f));
        else if (curX > scrollX + winW - 32.0f)
            ImGui::SetScrollX(curX - winW + 64.0f);

        doc.ensureCursorVisible = false;
    }

    // Reserve scrollable canvas area
    ImGui::InvisibleButton("##codeArea", ImVec2(contentW, contentH));
    const bool hovered = ImGui::IsItemHovered();
    if (hovered)
        ImGui::SetMouseCursor(ImGuiMouseCursor_TextInput);

    // Mouse click / drag / double-click word selection
    auto hitTestMouse = [&]() -> CursorPos
    {
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        int l = static_cast<int>(std::floor((mouse.y - canvasOrigin.y) / lineH));
        l = std::clamp(l, 0, totalLines - 1);
        const float relX = mouse.x - (canvasOrigin.x + gutterW + textLeftPad);
        int c = ColumnFromX(font, fontSize, doc.lines[l], relX, spaceW);
        return { l, c };
    };

    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
    {
        ImGui::SetWindowFocus();
        CursorPos hit = hitTestMouse();
        m_cursorBlinkTimer = ImGui::GetTime();

        if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
        {
            const std::string& s = doc.lines[hit.line];
            int a = hit.col;
            int b = hit.col;
            while (a > 0 && IsIdentChar(s[a - 1])) --a;
            while (b < static_cast<int>(s.size()) && IsIdentChar(s[b])) ++b;
            doc.selAnchor = { hit.line, a };
            doc.cursor = { hit.line, b };
            doc.hasSelection = (a != b);
            m_draggingSelection = false;
        }
        else
        {
            if (ImGui::GetIO().KeyShift)
            {
                if (!doc.hasSelection) doc.selAnchor = doc.cursor;
                doc.cursor = hit;
                doc.hasSelection = (doc.cursor != doc.selAnchor);
            }
            else
            {
                doc.cursor = hit;
                doc.selAnchor = hit;
                doc.hasSelection = false;
            }
            m_draggingSelection = true;
        }
    }

    if (m_draggingSelection)
    {
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left))
        {
            doc.cursor = hitTestMouse();
            doc.hasSelection = (doc.cursor != doc.selAnchor);
        }
        else
        {
            m_draggingSelection = false;
        }
    }

    // Draw visible lines
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float scrollY = ImGui::GetScrollY();
    const float winH = ImGui::GetWindowHeight();
    const int firstVis = std::max(0, static_cast<int>(std::floor(scrollY / lineH)) - 1);
    const int lastVis  = std::min(totalLines - 1, static_cast<int>(std::ceil((scrollY + winH) / lineH)) + 1);

    // Gutter background
    const float gutterX0 = canvasOrigin.x + ImGui::GetScrollX();
    const float gutterX1 = gutterX0 + gutterW;
    dl->AddRectFilled(
        ImVec2(gutterX0, canvasOrigin.y + scrollY),
        ImVec2(gutterX1, canvasOrigin.y + scrollY + winH),
        IM_COL32(28, 30, 35, 255));
    dl->AddLine(
        ImVec2(gutterX1, canvasOrigin.y + scrollY),
        ImVec2(gutterX1, canvasOrigin.y + scrollY + winH),
        IM_COL32(55, 58, 66, 255));

    // Precompute block-comment state up to firstVis
    bool inBlockComment = false;
    std::vector<TokenSpan> tokens;
    for (int l = 0; l < firstVis; ++l)
        TokenizeCppLine(doc.lines[l], inBlockComment, tokens);

    CursorPos selStart{}, selEnd{};
    const bool hasSel = hasSelection(doc);
    if (hasSel)
        getOrderedSelection(doc, selStart, selEnd);

    const float textStartX = canvasOrigin.x + gutterW + textLeftPad;

    for (int l = firstVis; l <= lastVis; ++l)
    {
        const float y0 = canvasOrigin.y + l * lineH;
        const float y1 = y0 + lineH;
        const std::string& lineText = doc.lines[l];

        // Current line highlight
        if (l == doc.cursor.line)
        {
            dl->AddRectFilled(
                ImVec2(canvasOrigin.x + gutterW, y0),
                ImVec2(canvasOrigin.x + contentW, y1),
                IM_COL32(255, 255, 255, 12));
        }

        // Compiler diagnostic row highlight
        auto diagIt = lineDiags.find(l);
        const bool hasDiag = (diagIt != lineDiags.end() && !diagIt->second.empty());
        bool hasLineErr = false;
        if (hasDiag)
        {
            for (const auto* d : diagIt->second)
                if (d->isError) { hasLineErr = true; break; }

            dl->AddRectFilled(
                ImVec2(canvasOrigin.x + gutterW, y0),
                ImVec2(canvasOrigin.x + contentW, y1),
                hasLineErr ? IM_COL32(220, 60, 60, 42) : IM_COL32(230, 180, 60, 32));
        }

        // Selection highlight on this line
        if (hasSel && l >= selStart.line && l <= selEnd.line)
        {
            const int c0 = (l == selStart.line) ? selStart.col : 0;
            const int c1 = (l == selEnd.line) ? selEnd.col : static_cast<int>(lineText.size());
            const float x0 = textStartX + MeasurePrefixWidth(font, fontSize, lineText, c0, spaceW);
            float x1 = textStartX + MeasurePrefixWidth(font, fontSize, lineText, c1, spaceW);
            if (l < selEnd.line) x1 += spaceW;
            dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y1), IM_COL32(66, 133, 244, 90));
        }

        // Syntax-highlighted tokens
        TokenizeCppLine(lineText, inBlockComment, tokens);
        float drawX = textStartX;
        for (const auto& tok : tokens)
        {
            const char* ptr = lineText.c_str() + tok.start;
            const char* end = ptr + tok.length;
            const ImU32 col = TokenColor(tok.kind);

            // Render segment handling tabs cleanly
            const char* seg = ptr;
            for (const char* p = ptr; p <= end; ++p)
            {
                if (p == end || *p == '\t')
                {
                    if (p > seg)
                    {
                        dl->AddText(font, fontSize, ImVec2(drawX, y0 + 1.5f), col, seg, p);
                        drawX += font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, seg, p).x;
                    }
                    if (p < end && *p == '\t')
                    {
                        const float rel = drawX - textStartX;
                        const int spaces = 4 - (static_cast<int>(std::round(rel / spaceW)) % 4);
                        drawX += spaceW * static_cast<float>(spaces);
                    }
                    seg = p + 1;
                }
            }
        }

        // Redraw gutter cell over any scrolled text so line numbers stay pinned left
        dl->AddRectFilled(ImVec2(gutterX0, y0), ImVec2(gutterX1, y1), IM_COL32(28, 30, 35, 255));
        if (hasDiag)
        {
            dl->AddCircleFilled(
                ImVec2(gutterX0 + 9.0f, y0 + lineH * 0.5f),
                4.0f,
                hasLineErr ? IM_COL32(240, 80, 80, 255) : IM_COL32(240, 195, 70, 255));
        }

        char lnBuf[16];
        std::snprintf(lnBuf, sizeof(lnBuf), "%d", l + 1);
        const float lnW = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, lnBuf).x;
        dl->AddText(font, fontSize,
            ImVec2(gutterX1 - lnW - 8.0f, y0 + 1.5f),
            (l == doc.cursor.line) ? IM_COL32(220, 224, 232, 255) : IM_COL32(110, 115, 126, 255),
            lnBuf);

        // Diagnostic hover tooltip
        if (hasDiag && hovered)
        {
            const ImVec2 mp = ImGui::GetIO().MousePos;
            if (mp.y >= y0 && mp.y < y1)
            {
                ImGui::BeginTooltip();
                for (const auto* d : diagIt->second)
                {
                    ImGui::TextColored(d->isError ? Theme::ErrorColor() : Theme::WarnColor(),
                        "Line %d: %s", d->line, d->message.c_str());
                }
                ImGui::EndTooltip();
            }
        }
    }

    // Re-draw gutter border on top
    dl->AddLine(
        ImVec2(gutterX1, canvasOrigin.y + scrollY),
        ImVec2(gutterX1, canvasOrigin.y + scrollY + winH),
        IM_COL32(55, 58, 66, 255));

    // Caret
    if (canvasFocused)
    {
        const double elapsed = ImGui::GetTime() - m_cursorBlinkTimer;
        if (std::fmod(elapsed, 1.0) < 0.55)
        {
            const float cx = textStartX + MeasurePrefixWidth(font, fontSize,
                doc.lines[doc.cursor.line], doc.cursor.col, spaceW);
            const float cy = canvasOrigin.y + doc.cursor.line * lineH;
            dl->AddRectFilled(
                ImVec2(cx, cy + 1.0f),
                ImVec2(cx + 2.0f, cy + lineH - 1.0f),
                IM_COL32(235, 240, 255, 255));
        }
    }

    ImGui::EndChild();
    ImGui::PopStyleColor();
    if (m_codeFont)
        ImGui::PopFont();
}

void CodeEditorPanel::handleKeyboard(Document& doc)
{
    ImGuiIO& io = ImGui::GetIO();
    const bool ctrl = io.KeyCtrl;
    const bool shift = io.KeyShift;
    const bool alt = io.KeyAlt;

    auto moveCursor = [&](CursorPos target)
    {
        m_cursorBlinkTimer = ImGui::GetTime();
        if (shift)
        {
            if (!doc.hasSelection) doc.selAnchor = doc.cursor;
            doc.cursor = target;
            doc.hasSelection = (doc.cursor != doc.selAnchor);
        }
        else
        {
            doc.cursor = target;
            clearSelection(doc);
        }
        doc.ensureCursorVisible = true;
    };

    // Shortcuts
    if (ctrl && !alt)
    {
        if (ImGui::IsKeyPressed(ImGuiKey_S, false))
        {
            saveDocument(doc);
            return;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Z, true))
        {
            if (shift) redo(doc);
            else       undo(doc);
            return;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Y, true))
        {
            redo(doc);
            return;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_A, false))
        {
            doc.selAnchor = { 0, 0 };
            const int lastLine = static_cast<int>(doc.lines.size()) - 1;
            doc.cursor = { lastLine, static_cast<int>(doc.lines[lastLine].size()) };
            doc.hasSelection = (doc.cursor != doc.selAnchor);
            return;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_C, false))
        {
            if (hasSelection(doc))
                ImGui::SetClipboardText(getSelectedText(doc).c_str());
            else
                ImGui::SetClipboardText((doc.lines[doc.cursor.line] + "\n").c_str());
            return;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_X, false))
        {
            if (hasSelection(doc))
            {
                ImGui::SetClipboardText(getSelectedText(doc).c_str());
                pushUndo(doc);
                deleteSelection(doc);
                doc.ensureCursorVisible = true;
            }
            return;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_V, false))
        {
            if (const char* clip = ImGui::GetClipboardText())
            {
                pushUndo(doc);
                insertText(doc, clip);
            }
            return;
        }
    }

    // Navigation
    if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow, true))
    {
        if (!shift && hasSelection(doc))
        {
            CursorPos s, e;
            getOrderedSelection(doc, s, e);
            moveCursor(s);
        }
        else if (doc.cursor.col > 0)
        {
            int c = doc.cursor.col - 1;
            if (ctrl)
            {
                const std::string& l = doc.lines[doc.cursor.line];
                while (c > 0 && !IsIdentChar(l[c])) --c;
                while (c > 0 && IsIdentChar(l[c - 1])) --c;
            }
            moveCursor({ doc.cursor.line, c });
        }
        else if (doc.cursor.line > 0)
        {
            const int prevLine = doc.cursor.line - 1;
            moveCursor({ prevLine, static_cast<int>(doc.lines[prevLine].size()) });
        }
    }
    if (ImGui::IsKeyPressed(ImGuiKey_RightArrow, true))
    {
        if (!shift && hasSelection(doc))
        {
            CursorPos s, e;
            getOrderedSelection(doc, s, e);
            moveCursor(e);
        }
        else
        {
            const int len = static_cast<int>(doc.lines[doc.cursor.line].size());
            if (doc.cursor.col < len)
            {
                int c = doc.cursor.col + 1;
                if (ctrl)
                {
                    const std::string& l = doc.lines[doc.cursor.line];
                    while (c < len && IsIdentChar(l[c])) ++c;
                    while (c < len && !IsIdentChar(l[c])) ++c;
                }
                moveCursor({ doc.cursor.line, c });
            }
            else if (doc.cursor.line + 1 < static_cast<int>(doc.lines.size()))
            {
                moveCursor({ doc.cursor.line + 1, 0 });
            }
        }
    }
    if (ImGui::IsKeyPressed(ImGuiKey_UpArrow, true))
    {
        if (doc.cursor.line > 0)
        {
            const int nl = doc.cursor.line - 1;
            moveCursor({ nl, std::min(doc.cursor.col, static_cast<int>(doc.lines[nl].size())) });
        }
    }
    if (ImGui::IsKeyPressed(ImGuiKey_DownArrow, true))
    {
        if (doc.cursor.line + 1 < static_cast<int>(doc.lines.size()))
        {
            const int nl = doc.cursor.line + 1;
            moveCursor({ nl, std::min(doc.cursor.col, static_cast<int>(doc.lines[nl].size())) });
        }
    }
    if (ImGui::IsKeyPressed(ImGuiKey_Home, true))
    {
        moveCursor(ctrl ? CursorPos{ 0, 0 } : CursorPos{ doc.cursor.line, 0 });
    }
    if (ImGui::IsKeyPressed(ImGuiKey_End, true))
    {
        const int last = static_cast<int>(doc.lines.size()) - 1;
        moveCursor(ctrl
            ? CursorPos{ last, static_cast<int>(doc.lines[last].size()) }
            : CursorPos{ doc.cursor.line, static_cast<int>(doc.lines[doc.cursor.line].size()) });
    }
    if (ImGui::IsKeyPressed(ImGuiKey_PageUp, true))
    {
        const int nl = std::max(0, doc.cursor.line - 20);
        moveCursor({ nl, std::min(doc.cursor.col, static_cast<int>(doc.lines[nl].size())) });
    }
    if (ImGui::IsKeyPressed(ImGuiKey_PageDown, true))
    {
        const int nl = std::min(static_cast<int>(doc.lines.size()) - 1, doc.cursor.line + 20);
        moveCursor({ nl, std::min(doc.cursor.col, static_cast<int>(doc.lines[nl].size())) });
    }

    // Editing keys
    if (ImGui::IsKeyPressed(ImGuiKey_Enter, true) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, true))
    {
        pushUndo(doc);
        if (hasSelection(doc)) deleteSelection(doc);

        // Smart auto-indent
        const std::string& cur = doc.lines[doc.cursor.line];
        std::string indent;
        for (char ch : cur)
        {
            if (ch == ' ' || ch == '\t') indent.push_back(ch);
            else break;
        }
        int lastNonSpace = doc.cursor.col - 1;
        while (lastNonSpace >= 0 && (cur[lastNonSpace] == ' ' || cur[lastNonSpace] == '\t')) --lastNonSpace;
        if (lastNonSpace >= 0 && cur[lastNonSpace] == '{')
            indent += "    ";

        insertText(doc, "\n" + indent);
        m_cursorBlinkTimer = ImGui::GetTime();
        return;
    }

    if (ImGui::IsKeyPressed(ImGuiKey_Tab, true))
    {
        pushUndo(doc);
        if (shift)
        {
            // Unindent current line (or selected lines)
            CursorPos s = doc.cursor, e = doc.cursor;
            if (hasSelection(doc)) getOrderedSelection(doc, s, e);
            for (int l = s.line; l <= e.line; ++l)
            {
                std::string& line = doc.lines[l];
                int removed = 0;
                if (!line.empty() && line[0] == '\t') { line.erase(0, 1); removed = 1; }
                else
                {
                    while (removed < 4 && !line.empty() && line[0] == ' ')
                    {
                        line.erase(0, 1);
                        ++removed;
                    }
                }
                if (l == doc.cursor.line) doc.cursor.col = std::max(0, doc.cursor.col - removed);
                if (l == doc.selAnchor.line) doc.selAnchor.col = std::max(0, doc.selAnchor.col - removed);
            }
            doc.dirty = true;
        }
        else if (hasSelection(doc))
        {
            CursorPos s, e;
            getOrderedSelection(doc, s, e);
            if (s.line != e.line)
            {
                for (int l = s.line; l <= e.line; ++l)
                    doc.lines[l].insert(0, "    ");
                doc.cursor.col += 4;
                doc.selAnchor.col += 4;
                doc.dirty = true;
            }
            else
            {
                insertText(doc, "    ");
            }
        }
        else
        {
            insertText(doc, "    ");
        }
        m_cursorBlinkTimer = ImGui::GetTime();
        return;
    }

    if (ImGui::IsKeyPressed(ImGuiKey_Backspace, true))
    {
        pushUndo(doc);
        if (hasSelection(doc))
        {
            deleteSelection(doc);
        }
        else if (doc.cursor.col > 0)
        {
            doc.lines[doc.cursor.line].erase(doc.cursor.col - 1, 1);
            doc.cursor.col--;
            doc.dirty = true;
        }
        else if (doc.cursor.line > 0)
        {
            const int prevLine = doc.cursor.line - 1;
            const int joinCol = static_cast<int>(doc.lines[prevLine].size());
            doc.lines[prevLine] += doc.lines[doc.cursor.line];
            doc.lines.erase(doc.lines.begin() + doc.cursor.line);
            doc.cursor = { prevLine, joinCol };
            doc.dirty = true;
        }
        clearSelection(doc);
        doc.ensureCursorVisible = true;
        m_cursorBlinkTimer = ImGui::GetTime();
        return;
    }

    if (ImGui::IsKeyPressed(ImGuiKey_Delete, true))
    {
        pushUndo(doc);
        if (hasSelection(doc))
        {
            deleteSelection(doc);
        }
        else if (doc.cursor.col < static_cast<int>(doc.lines[doc.cursor.line].size()))
        {
            doc.lines[doc.cursor.line].erase(doc.cursor.col, 1);
            doc.dirty = true;
        }
        else if (doc.cursor.line + 1 < static_cast<int>(doc.lines.size()))
        {
            doc.lines[doc.cursor.line] += doc.lines[doc.cursor.line + 1];
            doc.lines.erase(doc.lines.begin() + doc.cursor.line + 1);
            doc.dirty = true;
        }
        clearSelection(doc);
        doc.ensureCursorVisible = true;
        m_cursorBlinkTimer = ImGui::GetTime();
        return;
    }

    // Printable character input
    if (!ctrl && !alt && io.InputQueueCharacters.Size > 0)
    {
        std::string typed;
        for (int i = 0; i < io.InputQueueCharacters.Size; ++i)
        {
            const ImWchar ch = io.InputQueueCharacters[i];
            if (ch >= 32 && ch < 127)
                typed.push_back(static_cast<char>(ch));
        }
        if (!typed.empty())
        {
            pushUndo(doc);
            insertText(doc, typed);
            m_cursorBlinkTimer = ImGui::GetTime();
        }
    }
}

void CodeEditorPanel::drawDiagnosticsBar()
{
    if (!m_ctx) return;

    std::vector<const CompileDiagnostic*> errors;
    for (const auto& d : m_ctx->diagnostics)
        if (d.isError) errors.push_back(&d);

    if (errors.empty())
        return;

    ImGui::Separator();
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.14f, 0.08f, 0.08f, 1.0f));
    ImGui::BeginChild("##CodeDiagnostics", ImVec2(0.0f, 102.0f), true);
    ImGui::TextColored(Theme::ErrorColor(), ICON_FA_CIRCLE_XMARK "  Compile Errors (%zu)", errors.size());
    ImGui::Separator();

    for (size_t i = 0; i < errors.size(); ++i)
    {
        const CompileDiagnostic* d = errors[i];
        ImGui::PushID(static_cast<int>(i));

        std::string label;
        if (!d->file.empty() && d->line > 0)
            label = fs::path(d->file).filename().string() + "(" + std::to_string(d->line) + "): " + d->message;
        else
            label = d->message;

        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.98f, 0.72f, 0.70f, 1.0f));
        if (ImGui::Selectable(label.c_str()) && !d->file.empty())
        {
            OpenFile(d->file, std::max(1, d->line));
        }
        ImGui::PopStyleColor();
        ImGui::PopID();
    }

    ImGui::EndChild();
    ImGui::PopStyleColor();
}

void CodeEditorPanel::drawStatusBar(const Document* activeDoc)
{
    ImGui::Separator();
    if (!activeDoc)
    {
        ImGui::TextDisabled("Ready");
        return;
    }

    ProjectManager* pm = Services::Fetch<ProjectManager>();
    const fs::path root = (pm && pm->HasProject()) ? pm->Current().root : fs::path();
    const std::string rel = root.empty() ? activeDoc->path.string() : ToProjectRelative(activeDoc->path, root);

    ImGui::TextDisabled("%s   |   Ln %d, Col %d   |   %s",
        rel.c_str(),
        activeDoc->cursor.line + 1,
        activeDoc->cursor.col + 1,
        activeDoc->dirty ? "Unsaved" : "Saved");
}

void CodeEditorPanel::drawConflictModal()
{
    if (m_openConflictModal && !m_conflicts.empty())
    {
        ImGui::OpenPopup("File Changed on Disk##CodeConflict");
        m_openConflictModal = false;
    }

    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal("File Changed on Disk##CodeConflict", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        return;

    if (m_conflicts.empty())
    {
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return;
    }

    const ConflictPrompt conflict = m_conflicts.front();
    const int idx = findDocumentByKey(conflict.normalizedKey);

    ImGui::Text("'%s' was modified on disk while you have unsaved edits in the Code Editor.",
        conflict.path.filename().string().c_str());
    ImGui::Spacing();
    ImGui::TextDisabled("Which version would you like to keep?");
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    if (ImGui::Button("Keep Editor Version", ImVec2(170, 0)))
    {
        m_conflicts.erase(m_conflicts.begin());
        ImGui::CloseCurrentPopup();
        if (!m_conflicts.empty()) m_openConflictModal = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Keep & Save Editor", ImVec2(170, 0)))
    {
        if (idx >= 0) saveDocument(m_docs[idx]);
        m_conflicts.erase(m_conflicts.begin());
        ImGui::CloseCurrentPopup();
        if (!m_conflicts.empty()) m_openConflictModal = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Reload from Disk", ImVec2(160, 0)))
    {
        if (idx >= 0) reloadDocumentFromDisk(m_docs[idx]);
        m_conflicts.erase(m_conflicts.begin());
        ImGui::CloseCurrentPopup();
        if (!m_conflicts.empty()) m_openConflictModal = true;
    }

    ImGui::EndPopup();
}

void CodeEditorPanel::drawCloseConfirmModal()
{
    if (m_openCloseModal)
    {
        ImGui::OpenPopup("Unsaved Script##CodeClose");
        m_openCloseModal = false;
    }

    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal("Unsaved Script##CodeClose", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        return;

    if (m_pendingCloseIdx < 0 || m_pendingCloseIdx >= static_cast<int>(m_docs.size()))
    {
        m_pendingCloseIdx = -1;
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return;
    }

    Document& d = m_docs[m_pendingCloseIdx];
    ImGui::Text("Save changes to '%s' before closing?", d.displayName.c_str());
    ImGui::Spacing();

    auto finishClose = [&]()
    {
        m_docs.erase(m_docs.begin() + m_pendingCloseIdx);
        if (m_docs.empty()) m_activeDoc = -1;
        else if (m_activeDoc >= static_cast<int>(m_docs.size())) m_activeDoc = static_cast<int>(m_docs.size()) - 1;
        m_pendingCloseIdx = -1;
        ImGui::CloseCurrentPopup();
    };

    if (ImGui::Button("Save", ImVec2(100, 0)))
    {
        if (saveDocument(d))
            finishClose();
    }
    ImGui::SameLine();
    if (ImGui::Button("Don't Save", ImVec2(100, 0)))
    {
        finishClose();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel", ImVec2(100, 0)))
    {
        m_pendingCloseIdx = -1;
        ImGui::CloseCurrentPopup();
    }

    ImGui::EndPopup();
}
