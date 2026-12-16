#include <Editor/Project/ProjectSettings.h>
#include <Core/Services.h>
#include <Runtime/ContentLoader.h>
#include <algorithm>

namespace fs = std::filesystem;
using namespace Nova;
using namespace Nova::Editor;

void ProjectSettings::Clear()
{
    m_path.clear();
    m_extra = Json::Object();
    m_input.clear();
    m_physics = PhysicsSettings{};
    m_window = WindowSettings{};
}

void ProjectSettings::Load(const fs::path& projectRoot)
{
    Clear();
    m_path = projectRoot / kFileName;

    if (!fs::exists(m_path))
        return;   // no file yet, first Save() creates it

    Json root;
    if (Services::Has<ContentLoader>())
    {
        const Json* loaded = Services::Fetch<ContentLoader>()->LoadJson(m_path.string(), true);
        if (!loaded || !loaded->IsObject())
            return;
        root = *loaded;
    }
    else
    {
        if (!root.LoadFromFile(m_path.string()) || !root.IsObject())
            return;
    }

    if (root.Contains("input") && root["input"].IsObject())
    {
        const Json& inp = root["input"];
        if (inp.Contains("bindings") && inp["bindings"].IsArray())
        {
            for (const auto& e : inp["bindings"])
            {
                if (e.IsObject() &&
                    e.Contains("action") && e["action"].IsString() &&
                    e.Contains("key") && e["key"].IsInt())
                {
                    m_input.push_back({ e["action"].AsString(),
                                        e["key"].AsInt() });
                }
            }
        }
        root.Erase("input");
    }

    if (root.Contains("physics") && root["physics"].IsObject())
    {
        const Json& p = root["physics"];
        if (p.Contains("gravityX") && p["gravityX"].IsNumber())
            m_physics.gravityX = p["gravityX"].AsFloat();
        if (p.Contains("gravityY") && p["gravityY"].IsNumber())
            m_physics.gravityY = p["gravityY"].AsFloat();
        if (p.Contains("subStepCount") && p["subStepCount"].IsInt())
            m_physics.subStepCount = std::max(1, p["subStepCount"].AsInt());
        if (p.Contains("enableSleeping") && p["enableSleeping"].IsBool())
            m_physics.enableSleeping = p["enableSleeping"].AsBool();
        if (p.Contains("enableContinuous") && p["enableContinuous"].IsBool())
            m_physics.enableContinuous = p["enableContinuous"].AsBool();
        root.Erase("physics");
    }

    if (root.Contains("window") && root["window"].IsObject())
    {
        const Json& w = root["window"];
        if (w.Contains("width") && w["width"].IsInt())
            m_window.width = std::max(1, w["width"].AsInt());
        if (w.Contains("height") && w["height"].IsInt())
            m_window.height = std::max(1, w["height"].AsInt());
        if (w.Contains("windowMode") && w["windowMode"].IsInt())
            m_window.windowMode = std::clamp(w["windowMode"].AsInt(), 0, 2);
        if (w.Contains("resizable") && w["resizable"].IsBool())
            m_window.resizable = w["resizable"].AsBool();
        if (w.Contains("stretchMode") && w["stretchMode"].IsInt())
            m_window.stretchMode = std::clamp(w["stretchMode"].AsInt(), 0, 2);
        root.Erase("window");
    }

    m_extra = std::move(root);
}

bool ProjectSettings::Save() const
{
    if (m_path.empty())
        return false;

    Json root = m_extra;
    root["version"] = 1;

    Json arr = Json::Array();
    for (const auto& b : m_input)
        arr.PushBack(Json::Object({ {"action", b.action}, {"key", b.key} }));
    root["input"]["bindings"] = std::move(arr);

    root["physics"] = Json::Object({
        { "gravityX", m_physics.gravityX },
        { "gravityY", m_physics.gravityY },
        { "subStepCount", m_physics.subStepCount },
        { "enableSleeping", m_physics.enableSleeping },
        { "enableContinuous", m_physics.enableContinuous }
    });

    root["window"] = Json::Object({
        { "width", m_window.width },
        { "height", m_window.height },
        { "windowMode", m_window.windowMode },
        { "resizable", m_window.resizable },
        { "stretchMode", m_window.stretchMode }
    });

    const fs::path tmp = m_path.string() + ".tmp";
    if (!root.SaveToFile(tmp.string(), 4))
        return false;

    std::error_code ec;
    fs::rename(tmp, m_path, ec);
    return !ec;
}