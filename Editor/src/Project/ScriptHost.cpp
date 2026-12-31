#include <Editor/Project/ScriptHost.h>
#include <Core/Behavior/BehaviorRegistry.h>
#include <Core/Debug.h>
#include <Core/Services.h>

#include <imgui.h>
#include <GLFW/glfw3.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <future>
#include <sstream>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

static void* LoadLib(const std::string& p)
{
    return (void*)LoadLibraryExA(p.c_str(), nullptr,
        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR |
        LOAD_LIBRARY_SEARCH_DEFAULT_DIRS |
        LOAD_LIBRARY_SEARCH_USER_DIRS);
}

static void FreeLib(void* h)
{
    FreeLibrary((HMODULE)h);
}

static void* GetSymbol(void* h, const char* name)
{
    return reinterpret_cast<void*>(GetProcAddress((HMODULE)h, name));
}

static const char* kPrefix = "";
static const char* kExt = ".dll";
#else
#error "Nova ScriptHost currently targets Windows"
#endif

namespace fs = std::filesystem;
using namespace Nova::Editor;

#ifdef NDEBUG
static const char* kConfig = "Release";
#else
static const char* kConfig = "Debug";
#endif

static std::string quotePath(const fs::path& p)
{
    return "\"" + p.generic_string() + "\"";
}

std::string ScriptHost::NextPdbSuffix()
{
    static std::atomic<uint64_t> s_counter{ 0 };
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    return "_" + std::to_string(ms) + "_" + std::to_string(++s_counter);
}

void ScriptHost::CleanupStaleArtifacts(const ProjectInfo& p)
{
    std::error_code ec;

    const fs::path loadedDir = p.build / "loaded";
    if (fs::is_directory(loadedDir, ec))
    {
        for (const auto& entry : fs::directory_iterator(loadedDir, ec))
        {
            if (ec) break;
            if (!entry.is_regular_file(ec)) continue;
            const std::string ext = entry.path().extension().string();
            if (ext == ".dll" || ext == ".pdb")
            {
                std::error_code remEc;
                fs::remove(entry.path(), remEc); // Ignore locked files
            }
        }
    }

    const fs::path binDir = p.build / "bin" / kConfig;
    if (fs::is_directory(binDir, ec))
    {
        for (const auto& entry : fs::directory_iterator(binDir, ec))
        {
            if (ec) break;
            if (!entry.is_regular_file(ec)) continue;
            const std::string name = entry.path().filename().string();
            if (name.rfind("GameScripts_", 0) == 0 && entry.path().extension() == ".pdb")
            {
                std::error_code remEc;
                fs::remove(entry.path(), remEc); // Ignore locked PDBs
            }
        }
    }
}

std::vector<CompileDiagnostic> ScriptHost::ParseBuildDiagnostics(const std::string& buildLog)
{
    std::vector<CompileDiagnostic> result;
    std::istringstream ss(buildLog);
    std::string line;

    auto trimStr = [](std::string s) -> std::string
    {
        const size_t start = s.find_first_not_of(" \t\r\n");
        if (start == std::string::npos) return {};
        const size_t end = s.find_last_not_of(" \t\r\n");
        return s.substr(start, end - start + 1);
    };

    while (std::getline(ss, line))
    {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();

        // Check for MSVC compiler format: <file>(<line>[,<col>]): (error|fatal error|warning) <code...>: <msg>
        size_t markerPos = line.find("): error ");
        bool isError = true;
        if (markerPos == std::string::npos)
            markerPos = line.find("): fatal error ");
        if (markerPos == std::string::npos)
        {
            markerPos = line.find("): warning ");
            isError = false;
        }

        if (markerPos != std::string::npos)
        {
            const size_t openParen = line.rfind('(', markerPos);
            if (openParen != std::string::npos && openParen > 0)
            {
                CompileDiagnostic diag;
                diag.file = trimStr(line.substr(0, openParen));
                diag.isError = isError;

                const std::string loc = line.substr(openParen + 1, markerPos - openParen - 1);
                const size_t comma = loc.find(',');
                try
                {
                    if (comma != std::string::npos)
                    {
                        diag.line = std::stoi(loc.substr(0, comma));
                        diag.column = std::stoi(loc.substr(comma + 1));
                    }
                    else
                    {
                        diag.line = std::stoi(loc);
                    }
                }
                catch (...)
                {
                    diag.line = 0;
                    diag.column = 0;
                }

                // Message starts after "): "
                diag.message = trimStr(line.substr(markerPos + 3));

                // Strip trailing MSBuild project suffix " [C:\...\GameScripts.vcxproj]"
                const size_t projBracket = diag.message.rfind(" [");
                if (projBracket != std::string::npos &&
                    diag.message.find(".vcxproj]", projBracket) != std::string::npos)
                {
                    diag.message = trimStr(diag.message.substr(0, projBracket));
                }

                if (diag.line > 0 || !diag.message.empty())
                {
                    result.push_back(std::move(diag));
                    continue;
                }
            }
        }

        // Linker errors: "... : error LNK2019: ..." or "LINK : fatal error LNK..."
        const size_t lnkPos = line.find("error LNK");
        if (lnkPos != std::string::npos)
        {
            CompileDiagnostic diag;
            diag.isError = true;
            diag.message = trimStr(line.substr(lnkPos));
            const size_t projBracket = diag.message.rfind(" [");
            if (projBracket != std::string::npos &&
                diag.message.find(".vcxproj]", projBracket) != std::string::npos)
            {
                diag.message = trimStr(diag.message.substr(0, projBracket));
            }
            result.push_back(std::move(diag));
        }
    }

    return result;
}

void ScriptHost::ensureDllSearchPaths()
{
    if (m_dllPathsConfigured)
        return;

    m_dllPathsConfigured = true;
#ifdef _WIN32
    std::error_code ec;
    const fs::path sdkVcpkg = ProjectManager::SdkDir() / "vcpkg_installed";
    if (fs::is_directory(sdkVcpkg, ec))
    {
        for (const auto& entry : fs::directory_iterator(sdkVcpkg, ec))
        {
            if (ec) break;
            const fs::path binDir = entry.path() / "bin";
            if (fs::is_directory(binDir, ec))
            {
                const std::wstring wideBin = fs::absolute(binDir, ec).wstring();
                if (!ec)
                    AddDllDirectory(wideBin.c_str());
            }
        }
    }
#endif
}

void ScriptHost::BuildAsync(const ProjectInfo& p)
{
    if (IsBuilding())
        return;

    if (m_build.valid())
        m_build.get();

    std::error_code ec;
    fs::create_directories(p.build, ec);
    if (ec)
        return;

    m_logPath = (p.build / "build.log").string();

    const fs::path root = fs::absolute(p.root);
    const fs::path build = fs::absolute(p.build);
    const fs::path sdk = fs::absolute(ProjectManager::SdkDir());
    const std::string log = quotePath(fs::absolute(p.build / "build.log"));
    const std::string pdbSuffix = NextPdbSuffix();

    std::string cmd;
    if (!fs::exists(build / "CMakeCache.txt", ec))
    {
        cmd =
            "cmake -S " + quotePath(root) +
            " -B " + quotePath(build) +
            " -DNOVA_SDK_DIR=" + quotePath(sdk) +
            " -DCMAKE_BUILD_TYPE=" + kConfig +
            " > " + log + " 2>&1 && ";
    }

    cmd +=
        "cmake --build " + quotePath(build) +
        " --config " + kConfig +
        " --target GameScripts -- /p:NOVA_PDB_SUFFIX=" + pdbSuffix +
        (cmd.empty() ? " > " : " >> ") + log + " 2>&1";

    m_build = std::async(std::launch::async, [cmd]()
    {
        return std::system(cmd.c_str());
    });
}

bool ScriptHost::PollBuild(std::string& log, bool& ok)
{
    if (!m_build.valid())
        return false;

    if (m_build.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready)
        return false;

    const int result = m_build.get();
    ok = (result == 0);

    std::ifstream f(m_logPath);
    if (f)
    {
        std::stringstream ss;
        ss << f.rdbuf();
        log = ss.str();
    }
    else
    {
        log.clear();
    }

    return true;
}

bool ScriptHost::Load(const ProjectInfo& p)
{
    // If a module is already loaded, callers should Unload() first; guard defensively.
    if (m_handle)
        Unload();

    ensureDllSearchPaths();

    const fs::path src =
        p.build / "bin" / kConfig / (std::string(kPrefix) + "GameScripts" + kExt);

    if (!fs::exists(src))
    {
        Debug::LogWarn("[ScriptHost] GameScripts DLL not found at: %s", src.string().c_str());
        return false;
    }

    // Shadow-copy the DLL so the original build output is never locked by Windows
    const fs::path loadedDir = p.build / "loaded";
    std::error_code ec;
    fs::create_directories(loadedDir, ec);
    if (ec)
    {
        Debug::LogError("[ScriptHost] Could not create loaded dir: %s", ec.message().c_str());
        return false;
    }

    // Best-effort cleanup of previously unloaded shadow copies
    CleanupStaleArtifacts(p);

    const auto stamp = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    const fs::path dst =
        loadedDir / (std::string(kPrefix) + "GameScripts_" +
            std::to_string(++m_loadCounter) + "_" + std::to_string(stamp) + kExt);

    fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);
    if (ec)
    {
        Debug::LogError("[ScriptHost] Failed to shadow-copy GameScripts DLL: %s", ec.message().c_str());
        return false;
    }

    void* handle = LoadLib(dst.string());
    if (!handle)
    {
        const DWORD err = GetLastError();
        Debug::LogError("[ScriptHost] LoadLibrary failed for '%s' (Win32 error %lu)",
            dst.string().c_str(), static_cast<unsigned long>(err));
        return false;
    }

    auto bindFn = reinterpret_cast<Nova::GameCodeBindHostFn>(GetSymbol(handle, "NovaGameCode_BindHost"));
    auto unbindFn = reinterpret_cast<Nova::GameCodeUnbindHostFn>(GetSymbol(handle, "NovaGameCode_UnbindHost"));

    if (!bindFn || !unbindFn)
    {
        Debug::LogError("[ScriptHost] GameScripts DLL is missing NovaGameCode_BindHost/UnbindHost exports. Rebuild the project.");
        FreeLib(handle);
        return false;
    }

    Nova::HostContext ctx{};
    ctx.abiVersion = Nova::NOVA_HOST_ABI_VERSION;
    ctx.structSize = sizeof(Nova::HostContext);
    ctx.services = Nova::Services::GetInstance();
    ctx.behaviorRegistry = &Nova::BehaviorRegistry::Get();
    ctx.logSink = &Nova::Debug::PushRaw;
    ctx.imguiContext = ImGui::GetCurrentContext();

    ImGuiMemAllocFunc allocFn = nullptr;
    ImGuiMemFreeFunc freeFn = nullptr;
    void* allocUserData = nullptr;
    ImGui::GetAllocatorFunctions(&allocFn, &freeFn, &allocUserData);
    ctx.imguiAllocFn = reinterpret_cast<void*>(allocFn);
    ctx.imguiFreeFn = reinterpret_cast<void*>(freeFn);
    ctx.imguiAllocUserData = allocUserData;
    ctx.glGetProcAddress = reinterpret_cast<void*>(&glfwGetProcAddress);

    std::vector<std::string> registered;
    auto onReg = [](const char* name, void* userData)
    {
        if (!name || !userData) return;
        static_cast<std::vector<std::string>*>(userData)->emplace_back(name);
    };

    if (!bindFn(&ctx, onReg, &registered))
    {
        Debug::LogError("[ScriptHost] NovaGameCode_BindHost failed (ABI mismatch?).");
        FreeLib(handle);
        return false;
    }

    m_handle = handle;
    m_unbindFn = unbindFn;
    m_loadedPath = dst;
    m_registered = std::move(registered);

    Debug::LogInfo("[Scripts] Loaded GameScripts DLL (%zu behavior%s)",
        m_registered.size(), m_registered.size() == 1 ? "" : "s");
    return true;
}

void ScriptHost::Unload()
{
    if (!m_handle)
        return;

    // 1. Destroy every live behavior instance before touching registry or unloading code
    if (onBeforeUnload)
        onBeforeUnload();

    // 2. Remove all behavior factory entries belonging to this DLL
    for (const auto& name : m_registered)
        Nova::BehaviorRegistry::Get().Unregister(name);
    m_registered.clear();

    // 3. Unbind host pointers inside the DLL before DllMain detach
    if (m_unbindFn)
    {
        m_unbindFn();
        m_unbindFn = nullptr;
    }

    // 4. Free the DLL
    FreeLib(m_handle);
    m_handle = nullptr;

    // 5. Best-effort cleanup of the shadow-copied DLL
    if (!m_loadedPath.empty())
    {
        std::error_code ec;
        fs::remove(m_loadedPath, ec);
        m_loadedPath.clear();
    }
}
