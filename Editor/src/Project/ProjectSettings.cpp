#include <Editor/Project/ProjectSettings.h>
#include <algorithm>
#include <fstream>

namespace fs = std::filesystem;
using json = nlohmann::json;
using namespace Nova::Editor;

void ProjectSettings::Clear()
{
    m_path.clear();
    m_extra = json::object();
    m_input.clear();
    m_physics = PhysicsSettings{};
    m_window = WindowSettings{};
}

void ProjectSettings::Load(const fs::path& projectRoot)
{
    Clear();
    m_path = projectRoot / kFileName;

    std::ifstream f(m_path);
    if (!f)
        return;   // no file yet, first Save() creates it

    json root = json::parse(f, nullptr, false);
    if (root.is_discarded() || !root.is_object())
        return;

    if (auto it = root.find("input"); it != root.end() && it->is_object())
    {
        if (auto b = it->find("bindings"); b != it->end() && b->is_array())
        {
            for (const auto& e : *b)
            {
                if (e.is_object() &&
                    e.contains("action") && e["action"].is_string() &&
                    e.contains("key") && e["key"].is_number_integer())
                {
                    m_input.push_back({ e["action"].get<std::string>(),
                                        e["key"].get<int>() });
                }
            }
        }
        root.erase("input");
    }

    if (auto it = root.find("physics"); it != root.end() && it->is_object())
    {
        const auto& p = *it;
        if (p.contains("gravityX") && p["gravityX"].is_number())
            m_physics.gravityX = p["gravityX"].get<float>();
        if (p.contains("gravityY") && p["gravityY"].is_number())
            m_physics.gravityY = p["gravityY"].get<float>();
        if (p.contains("subStepCount") && p["subStepCount"].is_number_integer())
            m_physics.subStepCount = std::max(1, p["subStepCount"].get<int>());
        if (p.contains("enableSleeping") && p["enableSleeping"].is_boolean())
            m_physics.enableSleeping = p["enableSleeping"].get<bool>();
        if (p.contains("enableContinuous") && p["enableContinuous"].is_boolean())
            m_physics.enableContinuous = p["enableContinuous"].get<bool>();
        root.erase("physics");
    }

    if (auto it = root.find("window"); it != root.end() && it->is_object())
    {
        const auto& w = *it;
        if (w.contains("width") && w["width"].is_number_integer())
            m_window.width = std::max(1, w["width"].get<int>());
        if (w.contains("height") && w["height"].is_number_integer())
            m_window.height = std::max(1, w["height"].get<int>());
        if (w.contains("windowMode") && w["windowMode"].is_number_integer())
            m_window.windowMode = std::clamp(w["windowMode"].get<int>(), 0, 2);
        if (w.contains("resizable") && w["resizable"].is_boolean())
            m_window.resizable = w["resizable"].get<bool>();
        if (w.contains("stretchMode") && w["stretchMode"].is_number_integer())
            m_window.stretchMode = std::clamp(w["stretchMode"].get<int>(), 0, 2);
        root.erase("window");
    }

    m_extra = std::move(root);
}

bool ProjectSettings::Save() const
{
    if (m_path.empty())
        return false;

    json root = m_extra;
    root["version"] = 1;

    json arr = json::array();
    for (const auto& b : m_input)
        arr.push_back({ {"action", b.action}, {"key", b.key} });
    root["input"]["bindings"] = std::move(arr);

    root["physics"] = {
        { "gravityX", m_physics.gravityX },
        { "gravityY", m_physics.gravityY },
        { "subStepCount", m_physics.subStepCount },
        { "enableSleeping", m_physics.enableSleeping },
        { "enableContinuous", m_physics.enableContinuous }
    };

    root["window"] = {
        { "width", m_window.width },
        { "height", m_window.height },
        { "windowMode", m_window.windowMode },
        { "resizable", m_window.resizable },
        { "stretchMode", m_window.stretchMode }
    };

    const fs::path tmp = m_path.string() + ".tmp";
    {
        std::ofstream out(tmp, std::ios::trunc);
        if (!out)
            return false;
        out << root.dump(4);
    }

    std::error_code ec;
    fs::rename(tmp, m_path, ec);
    return !ec;
}