#pragma once
#include <imgui.h>
#include <Editor/Context.h>

namespace Nova::Editor
{
    /**
     * @brief Editor panel that displays engine log output.
     */
    class ConsolePanel
    {
    public:
        /**
         * @brief Constructs the console panel.
         * @param ctx Editor context shared across panels.
         */
        explicit ConsolePanel(Context* ctx);
        
        /**
         * @brief Draws the console panel.
         */
        void Draw();

        /**
         * @brief Sets ImGui window flags used when drawing the panel.
         * @param flags ImGui window flags.
         */
        void SetWindowFlags(ImGuiWindowFlags flags) { m_windowFlags = flags; }

        /**
         * @brief Clears all stored log entries and resets selection state.
         */
        void Clear();

        /**
         * @brief Controls whether logs are hidden during startup.
         * When transitioning from suppressed to unsuppressed, clears accumulated startup logs.
         * @param suppress True to suppress log display; false to clear startup logs and begin displaying new ones.
         */
        void SetSuppressLogs(bool suppress);

        /**
         * @brief Checks whether the console is currently suppressing startup logs.
         * @return True while startup log suppression is active.
         */
        bool IsSuppressingLogs() const { return m_suppressLogs; }

    private:
        Context* m_ctx = nullptr;
        ImGuiWindowFlags m_windowFlags = 0;

        bool m_suppressLogs = true;
        bool m_scrollToBottom = true;
        bool m_showLog = true;
        bool m_showInfo = true;
        bool m_showWarn = true;
        bool m_showError = true;

        bool   m_collapse = false;
        bool   m_autoScroll = true;
        int    m_selected = -1;
        size_t m_lastCount = 0;

        char m_filter[128] = {};
    };
}
