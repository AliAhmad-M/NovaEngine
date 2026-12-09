#pragma once
#include <filesystem>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace Nova::Editor
{
    /**
     * @brief Serializable input binding entry stored in project settings.
     */
    struct InputBindingSetting
    {
        std::string action;
        int key = -1;
    };

    /**
     * @brief Serializable physics configuration for a project.
     */
    struct PhysicsSettings
    {
        float gravityX = 0.0f;
        float gravityY = 9.81f;
        int   subStepCount = 4;
        bool  enableSleeping = true;
        bool  enableContinuous = true;
    };

    /**
     * @brief Serializable window and presentation configuration for a project.
     */
    struct WindowSettings
    {
        int  width = 1280;
        int  height = 720;
        int  windowMode = 0;   // 0 = Windowed, 1 = Fullscreen, 2 = Borderless
        bool resizable = true;
        int  stretchMode = 0;  // 0 = Disabled, 1 = Stretch, 2 = Keep Aspect
    };

    /**
     * @brief Loads, stores, and saves project-specific editor/runtime settings.
     */
    class ProjectSettings
    {
    public:
        static constexpr const char* kFileName = "settings.json";

        /**
         * @brief Loads settings from a project root directory.
         * @param projectRoot Project root directory.
         */
        void Load(const std::filesystem::path& projectRoot);
        /**
         * @brief Saves the current settings to disk.
         * @return True when the settings were saved successfully.
         */
        bool Save() const;
        /**
         * @brief Clears the loaded settings state.
         */
        void Clear();

        /**
         * @brief Checks whether settings are currently loaded.
         * @return True when a settings file path is active.
         */
        bool IsLoaded() const { return !m_path.empty(); }
        /**
         * @brief Gets the mutable input binding list.
         * @return Input binding settings.
         */
        std::vector<InputBindingSetting>& Input() { return m_input; }
        /**
         * @brief Gets the mutable physics settings.
         * @return Physics settings.
         */
        PhysicsSettings& Physics() { return m_physics; }
        /**
         * @brief Gets the read-only physics settings.
         * @return Physics settings.
         */
        const PhysicsSettings& Physics() const { return m_physics; }
        /**
         * @brief Gets the mutable window settings.
         * @return Window settings.
         */
        WindowSettings& Window() { return m_window; }
        /**
         * @brief Gets the read-only window settings.
         * @return Window settings.
         */
        const WindowSettings& Window() const { return m_window; }

    private:
        std::filesystem::path m_path;
        nlohmann::json m_extra = nlohmann::json::object();
        std::vector<InputBindingSetting> m_input;
        PhysicsSettings m_physics;
        WindowSettings  m_window;
    };
}