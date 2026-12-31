#pragma once

#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

namespace Nova::Editor
{
    /**
     * @brief Watches a project's scripts directory for external saves, additions, and deletions.
     */
    class ScriptWatcher
    {
    public:
        struct PollResult
        {
            std::vector<std::filesystem::path> modified;
            bool structureChanged = false;
        };

        /**
         * @brief Starts watching the given scripts directory and takes an initial snapshot.
         */
        void SetRoot(const std::filesystem::path& scriptsDir);

        /**
         * @brief Stops watching and clears tracked timestamps.
         */
        void Clear();

        /**
         * @brief Records an editor-initiated save so the watcher does not report it as an external edit.
         */
        void NotifyInternalSave(const std::filesystem::path& filePath);

        /**
         * @brief Polls the scripts directory (throttled internally) and reports external modifications.
         * @param nowSeconds Monotonic timestamp in seconds (e.g., glfwGetTime()).
         */
        PollResult Poll(double nowSeconds);

        static bool IsScriptFile(const std::filesystem::path& path);

    private:
        static std::string normalizeKey(const std::filesystem::path& path);
        void snapshotCurrent();

        std::filesystem::path m_root;
        std::unordered_map<std::string, std::filesystem::file_time_type> m_timestamps;
        double m_lastPollTime = 0.0;
        static constexpr double kPollIntervalSeconds = 0.25;
    };
}
