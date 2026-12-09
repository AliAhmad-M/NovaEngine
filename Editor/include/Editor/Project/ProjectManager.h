#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace Nova::Editor
{
    /**
     * @brief Stores metadata for a recently opened project.
     */
    struct ProjectEntry
    {
        std::string  name;
        std::string  path;          // project root
        std::int64_t lastOpened = 0;
        bool pinned = false;
    };

    /**
     * @brief Describes the active project and its important directories.
     */
    struct ProjectInfo
    {
        std::string           name;
        std::string           mainScene = "Main";   // Default scene name (without extension)
        std::filesystem::path root;
        std::filesystem::path assets;   // root/assets
        std::filesystem::path scenes;   // root/scenes
        std::filesystem::path scripts;  // root/scripts
        std::filesystem::path build;    // root/build
    };

    /**
     * @brief Manages project creation, opening, and recent-project history.
     */
    class ProjectManager
    {
    public:
        static constexpr const char* kDescriptor = "project.nova";

        /**
         * @brief Loads the recent project list from disk.
         */
        void LoadRecent();
        /**
         * @brief Saves the recent project list to disk.
         */
        void SaveRecent() const;
        /**
         * @brief Gets the recent project list.
         * @return Collection of recent project entries.
         */
        const std::vector<ProjectEntry>& Recent() const { return m_recent; }
        /**
         * @brief Removes a project from the recent list.
         * @param path Project path to remove.
         */
        void Forget(const std::string& path);
        /**
         * @brief Sets the pinned state of a recent project.
         * @param path Project path to update.
         * @param pinned Whether the project should be pinned.
         */
        void SetPinned(const std::string& path, bool pinned);

        // Creates the folder
        /**
         * @brief Creates a new project on disk.
         * @param parentDir Directory in which the project folder is created.
         * @param name Project name.
         * @param outRoot Receives the created project root path.
         * @param err Receives an error message on failure.
         * @return True when the project was created successfully.
         */
        bool Create(const std::string& parentDir, const std::string& name,
            std::string& outRoot, std::string& err);
        /**
         * @brief Opens an existing project from disk.
         * @param rootDir Project root directory.
         * @param err Receives an error message on failure.
         * @return True when the project was opened successfully.
         */
        bool Open(const std::string& rootDir, std::string& err);
        /**
         * @brief Closes the currently active project.
         */
        void Close() { m_hasProject = false; }


        /**
         * @brief Checks whether a project is currently open.
         * @return True when a project is active.
         */
        bool HasProject() const { return m_hasProject; }
        /**
         * @brief Gets the currently active project.
         * @return Active project information.
         */
        const ProjectInfo& Current() const { return m_current; }


        /**
         * @brief Gets the SDK directory path.
         * @return SDK directory path.
         */
        static std::filesystem::path SdkDir();
        /**
         * @brief Gets the editor configuration directory path.
         * @return Configuration directory path.
         */
        static std::filesystem::path ConfigDir();

    private:
        /**
         * @brief Updates or inserts a recent-project entry for the given project.
         * @param p Project to record as recently opened.
         */
        void touchRecent(const ProjectInfo& p);

        std::vector<ProjectEntry> m_recent;
        ProjectInfo m_current;
        bool m_hasProject = false;
    };
}