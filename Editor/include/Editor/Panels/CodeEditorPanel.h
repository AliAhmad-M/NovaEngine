#pragma once

#include <Editor/Context.h>
#include <imgui.h>

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace Nova::Editor
{
    /**
     * @brief Built-in ImGui C++ script editor panel with syntax highlighting,
     *        compile diagnostics, save/hot-reload integration, and disk conflict prompts.
     */
    class CodeEditorPanel
    {
    public:
        explicit CodeEditorPanel(Context* ctx);

        /**
         * @brief Draws the dockable Code Editor panel (when *open is true).
         */
        void Draw(bool* open);

        /**
         * @brief Sets the optional monospace font used inside the code canvas.
         */
        void SetCodeFont(ImFont* font) { m_codeFont = font; }

        /**
         * @brief Opens a file in a tab (or focuses an existing tab) and optionally jumps to a 1-based line.
         */
        bool OpenFile(const std::filesystem::path& filePath, int line = 1);

        /**
         * @brief Closes all open script tabs (e.g. when closing a project).
         */
        void CloseAll();

        /**
         * @brief Handles an external file modification detected by ScriptWatcher.
         *        Clean tabs reload silently; dirty tabs queue a conflict modal asking which version to keep.
         * @return True if the file had unsaved edits and triggered a conflict prompt.
         */
        bool OnExternalFileChanged(const std::filesystem::path& filePath);

        /**
         * @brief Returns true if any open tab has unsaved edits.
         */
        bool HasUnsavedChanges() const;

        /**
         * @brief Callback invoked after a file is saved to disk from the panel.
         */
        std::function<void(const std::filesystem::path& savedPath)> onFileSaved;

    private:
        struct CursorPos
        {
            int line = 0;
            int col  = 0;

            bool operator==(const CursorPos& o) const { return line == o.line && col == o.col; }
            bool operator!=(const CursorPos& o) const { return !(*this == o); }
            bool operator<(const CursorPos& o) const
            {
                return (line != o.line) ? (line < o.line) : (col < o.col);
            }
        };

        struct UndoSnapshot
        {
            std::vector<std::string> lines;
            CursorPos cursor;
            CursorPos selAnchor;
            bool hasSelection = false;
        };

        struct Document
        {
            std::filesystem::path path;
            std::string normalizedKey;
            std::string displayName;
            std::vector<std::string> lines;
            bool dirty = false;

            CursorPos cursor{ 0, 0 };
            CursorPos selAnchor{ 0, 0 };
            bool hasSelection = false;

            std::vector<UndoSnapshot> undoStack;
            std::vector<UndoSnapshot> redoStack;

            int scrollToLine = -1;
            bool ensureCursorVisible = false;
        };

        struct ConflictPrompt
        {
            std::string normalizedKey;
            std::filesystem::path path;
        };

        static std::string normalizePathKey(const std::filesystem::path& p);
        static bool loadLinesFromDisk(const std::filesystem::path& p, std::vector<std::string>& outLines);
        static bool saveLinesToDisk(const std::filesystem::path& p, const std::vector<std::string>& lines);

        int  findDocumentByKey(const std::string& key) const;
        bool saveDocument(Document& doc);
        bool reloadDocumentFromDisk(Document& doc);

        void pushUndo(Document& doc);
        void undo(Document& doc);
        void redo(Document& doc);

        bool hasSelection(const Document& doc) const;
        void getOrderedSelection(const Document& doc, CursorPos& outStart, CursorPos& outEnd) const;
        void clearSelection(Document& doc);
        void deleteSelection(Document& doc);
        std::string getSelectedText(const Document& doc) const;
        void insertText(Document& doc, const std::string& text);
        void clampCursor(Document& doc);

        void drawToolbar(Document* activeDoc);
        void drawEditorCanvas(Document& doc);
        void handleKeyboard(Document& doc);
        void drawDiagnosticsBar();
        void drawStatusBar(const Document* activeDoc);
        void drawConflictModal();
        void drawCloseConfirmModal();

        Context* m_ctx = nullptr;
        ImFont*  m_codeFont = nullptr;

        std::vector<Document> m_docs;
        int  m_activeDoc = -1;
        int  m_tabToSelect = -1;
        bool m_focusWindowOnce = false;

        int  m_pendingCloseIdx = -1;
        bool m_openCloseModal = false;

        std::vector<ConflictPrompt> m_conflicts;
        bool m_openConflictModal = false;

        bool m_draggingSelection = false;
        double m_cursorBlinkTimer = 0.0;
    };
}
