#pragma once
#include <filesystem>
#include <string>

namespace Nova::Editor
{
    /**
     * @brief Drag-and-drop payload identifier for asset paths.
     */
    inline constexpr const char* kAssetPayload = "NOVA_ASSET";

    /**
     * @brief Converts a filesystem path to a project-relative generic string.
     * @param p Path to convert.
     * @param root Project root directory used as the relative base.
     * @return Project-relative path when possible; otherwise a generic absolute path.
     */
    inline std::string ToProjectRelative(const std::filesystem::path& p, const std::filesystem::path& root)
    {
        if (p.empty()) return {};
        if (root.empty()) return p.generic_string();
        auto rel = p.lexically_normal().lexically_relative(root.lexically_normal());
        if (rel.empty() || *rel.begin() == "..") return p.generic_string();
        return rel.generic_string();
    }

    /**
     * @brief Resolves a stored path against the project root.
     * @param s Path string to resolve.
     * @param root Project root directory.
     * @return Absolute path when the input is absolute; otherwise the path relative to the project root.
     */
    inline std::filesystem::path ResolveProjectPath(const std::string& s, const std::filesystem::path& root)
    {
        /**
         * @brief P.
         * @param s Parameter.
         * @return Result.
         */
        std::filesystem::path p(s);
        return p.is_absolute() ? p : root / p;
    }
}