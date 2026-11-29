#pragma once
#include <filesystem>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace Nova::Editor
{
    struct InputBindingSetting
    {
        std::string action;
        int key = -1;
    };

    struct PhysicsSettings
    {
        float gravityX = 0.0f;
        float gravityY = 9.81f;
        int   subStepCount = 4;
        bool  enableSleeping = true;
        bool  enableContinuous = true;
    };

    struct WindowSettings
    {
        int  width = 1280;
        int  height = 720;
        int  windowMode = 0;   // 0 = Windowed, 1 = Fullscreen, 2 = Borderless
        bool resizable = true;
        int  stretchMode = 0;  // 0 = Disabled, 1 = Stretch, 2 = Keep Aspect
    };

    class ProjectSettings
    {
    public:
        static constexpr const char* kFileName = "settings.json";

        void Load(const std::filesystem::path& projectRoot);
        bool Save() const;
        void Clear();

        bool IsLoaded() const { return !m_path.empty(); }
        std::vector<InputBindingSetting>& Input() { return m_input; }
        PhysicsSettings& Physics() { return m_physics; }
        const PhysicsSettings& Physics() const { return m_physics; }
        WindowSettings& Window() { return m_window; }
        const WindowSettings& Window() const { return m_window; }

    private:
        std::filesystem::path m_path;
        nlohmann::json m_extra = nlohmann::json::object();
        std::vector<InputBindingSetting> m_input;
        PhysicsSettings m_physics;
        WindowSettings  m_window;
    };
}