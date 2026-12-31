#include <Editor/Project/ScriptWatcher.h>
#include <algorithm>
#include <cctype>
#include <unordered_set>

namespace fs = std::filesystem;
using namespace Nova::Editor;

bool ScriptWatcher::IsScriptFile(const fs::path& path)
{
    std::string ext = path.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    return ext == ".cpp" || ext == ".cxx" || ext == ".cc" || ext == ".c" ||
           ext == ".h"   || ext == ".hpp" || ext == ".hxx" || ext == ".inl";
}

std::string ScriptWatcher::normalizeKey(const fs::path& path)
{
    std::error_code ec;
    fs::path p = fs::weakly_canonical(path, ec);
    if (ec)
        p = path.lexically_normal();

    std::string s = p.generic_string();
#ifdef _WIN32
    std::transform(s.begin(), s.end(), s.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
#endif
    return s;
}

void ScriptWatcher::SetRoot(const fs::path& scriptsDir)
{
    m_root = scriptsDir;
    m_timestamps.clear();
    m_lastPollTime = 0.0;
    snapshotCurrent();
}

void ScriptWatcher::Clear()
{
    m_root.clear();
    m_timestamps.clear();
    m_lastPollTime = 0.0;
}

void ScriptWatcher::snapshotCurrent()
{
    std::error_code ec;
    if (m_root.empty() || !fs::is_directory(m_root, ec))
        return;

    fs::recursive_directory_iterator it(m_root, ec), end;
    for (; !ec && it != end; it.increment(ec))
    {
        if (!it->is_regular_file(ec)) continue;
        if (!IsScriptFile(it->path())) continue;

        auto mtime = it->last_write_time(ec);
        if (!ec)
            m_timestamps[normalizeKey(it->path())] = mtime;
    }
}

void ScriptWatcher::NotifyInternalSave(const fs::path& filePath)
{
    std::error_code ec;
    if (!fs::is_regular_file(filePath, ec))
        return;

    auto mtime = fs::last_write_time(filePath, ec);
    if (!ec)
        m_timestamps[normalizeKey(filePath)] = mtime;
}

ScriptWatcher::PollResult ScriptWatcher::Poll(double nowSeconds)
{
    PollResult res;
    if (m_root.empty())
        return res;

    if (m_lastPollTime > 0.0 && (nowSeconds - m_lastPollTime) < kPollIntervalSeconds)
        return res;
    m_lastPollTime = nowSeconds;

    std::error_code ec;
    if (!fs::is_directory(m_root, ec))
        return res;

    std::unordered_set<std::string> seen;
    fs::recursive_directory_iterator it(m_root, ec), end;
    for (; !ec && it != end; it.increment(ec))
    {
        if (!it->is_regular_file(ec)) continue;
        const fs::path p = it->path();
        if (!IsScriptFile(p)) continue;

        auto mtime = it->last_write_time(ec);
        if (ec) { ec.clear(); continue; }

        const std::string key = normalizeKey(p);
        seen.insert(key);

        auto prev = m_timestamps.find(key);
        if (prev == m_timestamps.end())
        {
            m_timestamps[key] = mtime;
            res.structureChanged = true;
            res.modified.push_back(p);
        }
        else if (prev->second != mtime)
        {
            prev->second = mtime;
            res.modified.push_back(p);
        }
    }

    // Detect deleted script files
    for (auto mapIt = m_timestamps.begin(); mapIt != m_timestamps.end(); )
    {
        if (seen.find(mapIt->first) == seen.end())
        {
            mapIt = m_timestamps.erase(mapIt);
            res.structureChanged = true;
        }
        else
        {
            ++mapIt;
        }
    }

    return res;
}
