#define _CRT_SECURE_NO_WARNINGS

#include <Editor/Project/ProjectManager.h>

#include <Windows.h>
#include <algorithm>
#include <chrono>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <sstream>

namespace fs = std::filesystem;
using namespace Nova::Editor;

static const char* kCMakeTemplate = R"CMAKE(cmake_minimum_required(VERSION 3.20)
cmake_policy(SET CMP0091 NEW)

project("@NAME@" LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")

# Supplied by the Nova Editor when the project is configured
set(NOVA_SDK_DIR "" CACHE PATH "Nova SDK location")

if(NOT NOVA_SDK_DIR)
    message(FATAL_ERROR "NOVA_SDK_DIR was not provided.")
endif()

if(NOT EXISTS "${NOVA_SDK_DIR}")
    message(FATAL_ERROR
        "Nova SDK does not exist: ${NOVA_SDK_DIR}")
endif()

list(APPEND CMAKE_PREFIX_PATH "${NOVA_SDK_DIR}")

find_package(Nova CONFIG REQUIRED)

# Project source files (glob both source and header files so all show up in IDE solution)
file(GLOB_RECURSE GAME_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cxx"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cc"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.hxx"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.inl"
)

# Never compile generated files inside build/
list(FILTER GAME_SOURCES EXCLUDE REGEX ".*/build/.*")

if(NOT GAME_SOURCES)
    message(FATAL_ERROR "No C++ source files found.")
endif()

# Group files in Visual Studio Solution Explorer to match physical folders
source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" FILES ${GAME_SOURCES})

# Standalone game executable
add_executable(Game
    ${GAME_SOURCES}
)

set_target_properties(Game PROPERTIES
    PROJECT_LABEL "@NAME@"
    OUTPUT_NAME "Game"
    RUNTIME_OUTPUT_DIRECTORY
        "${CMAKE_BINARY_DIR}/bin/$<CONFIG>"
)

target_include_directories(Game PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/scripts"
)

target_link_libraries(Game PRIVATE
    Nova::Engine
)

# Lets main.cpp know where the project is located
target_compile_definitions(Game PRIVATE
    PROJECT_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
)

# GameCode / Script DLL for Play-in-Editor and hot-reloading
file(GLOB_RECURSE SCRIPT_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/scripts/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/scripts/*.cxx"
    "${CMAKE_CURRENT_SOURCE_DIR}/scripts/*.cc"
    "${CMAKE_CURRENT_SOURCE_DIR}/scripts/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/scripts/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/scripts/*.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/scripts/*.hxx"
    "${CMAKE_CURRENT_SOURCE_DIR}/scripts/*.inl"
)

list(FILTER SCRIPT_SOURCES EXCLUDE REGEX ".*/build/.*")

set(GAMECODE_ALL_SOURCES ${SCRIPT_SOURCES})
if(DEFINED NOVA_GAMECODE_BRIDGE_SRC AND EXISTS "${NOVA_GAMECODE_BRIDGE_SRC}")
    list(APPEND GAMECODE_ALL_SOURCES "${NOVA_GAMECODE_BRIDGE_SRC}")
endif()

add_library(GameScripts SHARED
    ${GAMECODE_ALL_SOURCES}
)

if(SCRIPT_SOURCES)
    source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" FILES ${SCRIPT_SOURCES})
endif()

set_target_properties(GameScripts PROPERTIES
    OUTPUT_NAME "GameScripts"
    RUNTIME_OUTPUT_DIRECTORY
        "${CMAKE_BINARY_DIR}/bin/$<CONFIG>"
)

target_include_directories(GameScripts PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/scripts"
)

target_link_libraries(GameScripts PRIVATE
    Nova::Engine
)

target_compile_definitions(GameScripts PRIVATE
    PROJECT_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
    NOVA_GAMECODE_DLL=1
)

if(MSVC)
    target_compile_options(GameScripts PRIVATE /Zi)
    target_link_options(GameScripts PRIVATE
        /DEBUG
        "/PDB:$<TARGET_FILE_DIR:GameScripts>/GameScripts$(NOVA_PDB_SUFFIX).pdb"
    )
endif()
)CMAKE";

static const char* kMainTemplate = R"CPP(
#include <Runtime/Engine.h>
#include <Runtime/ContentLoader.h>
#include <Core/Services.h>
#include <Core/ECS/ECS.h>
#include <Physics/Systems/RigidBodySystem2D.h>
#include <Platform/InputMap.h>

#include <algorithm>
#include <filesystem>

using namespace Nova;

// Applies settings.json to engine
static void LoadProjectSettings(Engine& runtime, const std::filesystem::path& file)
{
    if (!std::filesystem::exists(file))
        return;

    ContentLoader* loader = Services::Fetch<ContentLoader>();
    const Json* rootPtr = loader ? loader->LoadJson(file.string(), true) : nullptr;
    if (!rootPtr || !rootPtr->IsObject())
        return;

    const Json& root = *rootPtr;

    if (root.Contains("input") && root["input"].IsObject() && root["input"].Contains("bindings"))
    {
        if (InputMap* input = Services::Fetch<InputMap>())
        {
            input->ClearBindings();
            for (const auto& e : root["input"]["bindings"])
            {
                if (e.IsObject() &&
                    e.Contains("action") && e["action"].IsString() &&
                    e.Contains("key")    && e["key"].IsInt())
                {
                    input->Bind(e["action"].AsString(), e["key"].AsInt());
                }
            }
        }
    }

    if (root.Contains("physics") && root["physics"].IsObject())
    {
        if (ECS* ecs = Services::Fetch<ECS>())
        {
            if (auto phys = ecs->GetSystem<RigidBodySystem2D>())
            {
                const Json& p = root["physics"];
                float gx = p.Value("gravityX", 0.0f);
                float gy = p.Value("gravityY", 9.81f);
                phys->SetGravity(Vector2(gx, gy));
                phys->SetSubStepCount(p.Value("subStepCount", 4));
                phys->SetEnableSleeping(p.Value("enableSleeping", true));
                phys->SetEnableContinuous(p.Value("enableContinuous", true));
            }
        }
    }

    if (root.Contains("window") && root["window"].IsObject())
    {
        const Json& w = root["window"];
        int width = std::max(1, w.Value("width", 1280));
        int height = std::max(1, w.Value("height", 720));
        int windowMode = std::clamp(w.Value("windowMode", 0), 0, 2);
        bool resizable = w.Value("resizable", true);
        int stretchMode = std::clamp(w.Value("stretchMode", 0), 0, 2);
        runtime.ConfigureWindow(width, height, windowMode, resizable, stretchMode);
    }
}

int main()
{
    Engine runtime;

    runtime.Init();

    LoadProjectSettings(runtime, std::filesystem::path(PROJECT_DIR) / "settings.json");

    SceneManager* sceneManager =
        Services::Fetch<SceneManager>();

    const std::filesystem::path projectDir =
        PROJECT_DIR;

    const std::filesystem::path scenesDir =
        projectDir / "scenes";

    // Prefer @MAIN_SCENE@.nvsn.
    const std::filesystem::path mainScene =
        scenesDir / "@MAIN_SCENE@.nvsn";

    if (std::filesystem::exists(mainScene))
    {
        sceneManager->ChangeScene(
            mainScene.string());
    }
    else if (std::filesystem::exists(scenesDir))
    {
        // Otherwise use the first scene found.
        for (const auto& entry :
             std::filesystem::directory_iterator(scenesDir))
        {
            if (entry.path().extension() == ".nvsn")
            {
                sceneManager->ChangeScene(
                    entry.path().string());
                break;
            }
        }
    }

    runtime.Update();
    runtime.Close();

    return 0;
}
)CPP";

static bool writeText(const fs::path& p, const std::string& text)
{
    std::ofstream f(p, std::ios::binary);
    if (!f)
        return false;

    f << text;
    return true;
}

static std::string trim(const std::string& str)
{
    const auto start = str.find_first_not_of(" \t\r\n");
    if (start == std::string::npos)
        return "";
    const auto end = str.find_last_not_of(" \t\r\n");
    return str.substr(start, end - start + 1);
}

static bool validName(const std::string& n)
{
    if (n.empty())
        return false;

    // Rejects invalid characters
    for (unsigned char c : n)
    {
        if (std::isalnum(c) ||
            c == ' ' ||
            c == '_' ||
            c == '-')
        {
            continue;
        }

        return false;
    }

    // Prevent names consisting only of whitespace
    return std::any_of(
        n.begin(),
        n.end(),
        [](unsigned char c)
        {
            return !std::isspace(c);
        });
}

static void replaceAll(
    std::string& s,
    const std::string& from,
    const std::string& to)
{
    if (from.empty())
        return;

    for (size_t pos = 0;
        (pos = s.find(from, pos)) != std::string::npos;
        pos += to.size())
    {
        s.replace(pos, from.size(), to);
    }
}

fs::path ProjectManager::ConfigDir()
{
#ifdef _WIN32
    const char* base = std::getenv("APPDATA");

    fs::path dir =
        fs::path(base ? base : ".") /
        "NovaEditor";
#else
    const char* xdg = std::getenv("XDG_CONFIG_HOME");
    const char* home = std::getenv("HOME");

    fs::path dir =
        xdg
        ? fs::path(xdg) / "NovaEditor"
        : fs::path(home ? home : ".") /
        ".config" /
        "NovaEditor";
#endif

    std::error_code ec;
    fs::create_directories(dir, ec);

    return dir;
}

fs::path ProjectManager::SdkDir()
{
    wchar_t buf[MAX_PATH];
    DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    return fs::path(std::wstring(buf, n)).parent_path() / "sdk";
}

// recent_projects.txt format (tab separated, one project per line):
//   name <TAB> path <TAB> lastOpened [<TAB> pinned]
// The pinned column is optional, so files written before pinning existed
// still load (as unpinned).
void ProjectManager::LoadRecent()
{
    m_recent.clear();

    std::ifstream f(
        ConfigDir() / "recent_projects.txt");

    std::string line;

    while (std::getline(f, line))
    {
        std::istringstream ss(line);

        ProjectEntry e;
        std::string t;

        if (std::getline(ss, e.name, '\t') &&
            std::getline(ss, e.path, '\t') &&
            std::getline(ss, t, '\t'))
        {
            e.name = trim(e.name);
            e.path = trim(e.path);
            t = trim(t);

            e.lastOpened =
                std::atoll(t.c_str());

            std::string pinnedField;
            if (std::getline(ss, pinnedField, '\t'))
                e.pinned = trim(pinnedField) == "1";

            m_recent.push_back(std::move(e));
        }
    }

    std::sort(
        m_recent.begin(),
        m_recent.end(),
        [](const ProjectEntry& a,
            const ProjectEntry& b)
        {
            return a.lastOpened > b.lastOpened;
        });
}

void ProjectManager::SaveRecent() const
{
    std::ofstream f(
        ConfigDir() / "recent_projects.txt",
        std::ios::trunc);

    for (const auto& e : m_recent)
    {
        f << e.name << '\t'
            << e.path << '\t'
            << e.lastOpened << '\t'
            << (e.pinned ? 1 : 0) << '\n';
    }
}

void ProjectManager::Forget(const std::string& path)
{
    m_recent.erase(
        std::remove_if(
            m_recent.begin(),
            m_recent.end(),
            [&](const ProjectEntry& e)
            {
                return e.path == path;
            }),
        m_recent.end());

    SaveRecent();
}

void ProjectManager::SetPinned(const std::string& path, bool pinned)
{
    const auto target = fs::path(path).lexically_normal();

    for (auto& e : m_recent)
    {
        if (fs::path(e.path).lexically_normal() == target)
            e.pinned = pinned;
    }

    SaveRecent();
}

void ProjectManager::touchRecent(const ProjectInfo& p)
{
    const std::string path =
        p.root.lexically_normal().string();

    // Carry the pin over from the entry being replaced
    bool wasPinned = false;
    for (const auto& e : m_recent)
    {
        if (e.path == path)
        {
            wasPinned = e.pinned;
            break;
        }
    }

    m_recent.erase(
        std::remove_if(
            m_recent.begin(),
            m_recent.end(),
            [&](const ProjectEntry& e)
            {
                return e.path == path;
            }),
        m_recent.end());

    ProjectEntry e;
    e.name = trim(p.name);
    e.path = path;
    e.pinned = wasPinned;

    e.lastOpened =
        static_cast<std::int64_t>(
            std::chrono::system_clock::to_time_t(
                std::chrono::system_clock::now()));

    m_recent.insert(
        m_recent.begin(),
        std::move(e));

    // Cap the list at 20, but never evict a pinned project
    constexpr size_t kMaxRecent = 20;

    while (m_recent.size() > kMaxRecent)
    {
        auto victim = std::find_if(
            m_recent.rbegin(),
            m_recent.rend(),
            [](const ProjectEntry& r) { return !r.pinned; });

        if (victim == m_recent.rend())
            break; // everything left is pinned

        m_recent.erase(std::next(victim).base());
    }

    SaveRecent();
}

bool ProjectManager::Create(
    const std::string& parentDir,
    const std::string& name,
    std::string& outRoot,
    std::string& err)
{
    const std::string cleanName = trim(name);

    if (!validName(cleanName))
    {
        err =
            "Project name may contain letters, digits, spaces, "
            "'_' and '-'.";
        return false;
    }

    std::error_code ec;

    fs::path parent =
        fs::absolute(parentDir, ec);

    if (ec)
    {
        err =
            "Invalid parent directory: " +
            ec.message();

        return false;
    }

    fs::path root =
        parent / cleanName;

    if (fs::exists(root, ec) &&
        !fs::is_empty(root, ec))
    {
        err =
            "That folder already exists and is not empty.";

        return false;
    }

    fs::create_directories(root / "scenes", ec);
    if (ec)
    {
        err =
            "Could not create scenes folder: " +
            ec.message();

        return false;
    }

    fs::create_directories(root / "scripts", ec);
    if (ec)
    {
        err =
            "Could not create scripts folder: " +
            ec.message();

        return false;
    }

    fs::create_directories(root / "assets", ec);
    if (ec)
    {
        err =
            "Could not create assets folder: " +
            ec.message();

        return false;
    }

    fs::create_directories(root / "src", ec);
    if (ec)
    {
        err =
            "Could not create src folder: " +
            ec.message();

        return false;
    }

    fs::create_directories(root / "build", ec);
    if (ec)
    {
        err =
            "Could not create build folder: " +
            ec.message();

        return false;
    }

    // CMake
    std::string cmake = kCMakeTemplate;

    replaceAll(
        cmake,
        "@NAME@",
        cleanName);

    // Project descriptor
    const std::string descriptor =
        "name=" + cleanName + "\n"
        "mainScene=Main\n"
        "engine=0.1\n";

    bool ok =
        writeText(
            root / kDescriptor,
            descriptor) &&

        writeText(
            root / "CMakeLists.txt",
            cmake) &&

        writeText(
            root / ".gitignore",
            "build/\n"
            ".vs/\n") &&

        writeText(
            root / "src" / "main.cpp",
            []() {
                std::string s = kMainTemplate;
                replaceAll(s, "@MAIN_SCENE@", "Main");
                return s;
            }());

    if (!ok)
    {
        err =
            "Could not write project files.";

        return false;
    }

    outRoot = root.string();

    return true;
}

bool ProjectManager::Open(
    const std::string& rootDir,
    std::string& err)
{
    std::error_code ec;

    fs::path root =
        fs::absolute(rootDir, ec);

    if (ec)
    {
        err =
            "Invalid project path: " +
            ec.message();

        return false;
    }

    if (!fs::is_directory(root, ec))
    {
        err =
            "Project path is not a directory.";

        return false;
    }

    std::ifstream f(
        root / kDescriptor);

    if (!f)
    {
        err =
            "Not a Nova project "
            "(missing project.nova).";

        return false;
    }

    ProjectInfo p;

    p.root = root;
    p.name = root.filename().string();

    std::string line;

    while (std::getline(f, line))
    {
        line = trim(line);
        if (line.rfind("name=", 0) == 0)
        {
            const std::string parsedName = trim(line.substr(5));
            if (!parsedName.empty())
                p.name = parsedName;
        }
        else if (line.rfind("mainScene=", 0) == 0)
        {
            const std::string parsed = trim(line.substr(10));
            if (!parsed.empty())
                p.mainScene = parsed;
        }
    }

    p.assets = root / "assets";
    p.scenes = root / "scenes";
    p.scripts = root / "scripts";
    p.build = root / "build";

    // Allow older projects to be opened and upgraded
    fs::create_directories(p.assets, ec);
    if (ec)
    {
        err =
            "Could not create assets folder: " +
            ec.message();

        return false;
    }

    fs::create_directories(p.scenes, ec);
    if (ec)
    {
        err =
            "Could not create scenes folder: " +
            ec.message();

        return false;
    }

    fs::create_directories(p.scripts, ec);
    if (ec)
    {
        err =
            "Could not create scripts folder: " +
            ec.message();

        return false;
    }

    fs::create_directories(p.build, ec);
    if (ec)
    {
        err =
            "Could not create build folder: " +
            ec.message();

        return false;
    }

    fs::create_directories(root / "src", ec);
    if (ec)
    {
        err = "Could not create src folder: " + ec.message();
        return false;
    }

    // Only create default main.cpp if it does not already exist
    if (!fs::exists(root / "src" / "main.cpp", ec))
    {
        std::string mainCpp = kMainTemplate;
        replaceAll(mainCpp, "@MAIN_SCENE@", p.mainScene.empty() ? "Main" : p.mainScene);
        if (!writeText(
            root / "src" / "main.cpp", mainCpp))
        {
            err = "Could not create main.cpp";
            return false;
        }
    }

    // Ensure CMakeLists.txt exists and is up to date
    const fs::path cmakePath = root / "CMakeLists.txt";
    if (!fs::exists(cmakePath, ec))
    {
        std::string cmake = kCMakeTemplate;
        replaceAll(cmake, "@NAME@", p.name);
        writeText(cmakePath, cmake);
    }
    else
    {
        std::ifstream cf(cmakePath, std::ios::binary);
        if (cf)
        {
            std::string content((std::istreambuf_iterator<char>(cf)),
                std::istreambuf_iterator<char>());
            cf.close();

            bool needsUpdate = false;
            if (content.find("@NAME@") != std::string::npos)
            {
                replaceAll(content, "@NAME@", p.name);
                needsUpdate = true;
            }

            // Upgrade older CMakeLists.txt missing GameCode bridge / unique PDB / header globbing
            if (content.find("*.h") == std::string::npos ||
                content.find("source_group") == std::string::npos ||
                content.find("PROJECT_LABEL") == std::string::npos ||
                content.find("NOVA_GAMECODE_BRIDGE_SRC") == std::string::npos ||
                content.find("NOVA_PDB_SUFFIX") == std::string::npos)
            {
                content = kCMakeTemplate;
                replaceAll(content, "@NAME@", p.name);
                needsUpdate = true;
            }

            if (needsUpdate)
            {
                writeText(cmakePath, content);
            }
        }
    }

    // Clean up stale @NAME@ build artifacts in CMake cache if any exist
    const fs::path cachePath = p.build / "CMakeCache.txt";
    if (fs::exists(cachePath, ec))
    {
        std::ifstream cacheFile(cachePath, std::ios::binary);
        if (cacheFile)
        {
            std::string cacheContent((std::istreambuf_iterator<char>(cacheFile)),
                std::istreambuf_iterator<char>());
            cacheFile.close();

            if (cacheContent.find("@NAME@") != std::string::npos)
            {
                fs::remove(cachePath, ec);
                fs::remove(p.build / "@NAME@.slnx", ec);
                fs::remove(p.build / "@NAME@.sln", ec);
            }
        }
    }

    m_current = std::move(p);
    m_hasProject = true;

    touchRecent(m_current);

    return true;
}