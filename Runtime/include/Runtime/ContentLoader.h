#pragma once
#include <Graphics/Texture.h>
#include <Graphics/Font.h>
#include <Core/Utilities/Json.h>
#include <unordered_map>
#include <string>

namespace Nova 
{
    /**
	 * @brief Loads and manages asset files (textures, fonts, etc.)
     */
    class ContentLoader
    {
    public:

        /**
         * @brief Loads or retrieves a texture by path.
         * @param path File path to the texture.
         * @return Pointer to Texture, nullptr if loading fails.
         */
        Texture* LoadTexture(const std::string& path);

        /**
         * @brief Gets the file path of a loaded texture.
         * @param texture Pointer to the texture.
         * @return File path of the texture, or empty string if not found.
         */
        std::string GetTexturePath(const Texture* texture);

        /**
         * @brief Loads or retrieves a font by path.
         * @param path File path to the font.
         * @param fontSize Size of the font.
         * @return Pointer to Texture, nullptr if loading fails.
         */
        Font* LoadFont(const std::string& path, float fontSize);

        /**
         * @brief Gets the file path of a loaded font.
         * @param font Pointer to the font.
         * @return File path of the font, or empty string if not found.
         */
        std::string GetFontPath(const Font* font);

        /**
         * @brief Loads or retrieves a JSON document by path.
         * @param path File path to the JSON file.
         * @param forceReload When true, reloads the file from disk even if cached.
         * @return Pointer to Json, nullptr if loading fails.
         */
        Json* LoadJson(const std::string& path, bool forceReload = false);

        /**
         * @brief Gets the file path of a loaded JSON document.
         * @param json Pointer to the JSON document.
         * @return File path of the JSON document, or empty string if not found.
         */
        std::string GetJsonPath(const Json* json);

        /**
         * @brief Cleans up all loaded assets.
         */
        void Cleanup();

    private:
        // Map from paths to loaded textures.
        std::unordered_map<std::string, Texture> m_textures;

        // Map from paths to loaded fonts.
        std::unordered_map<std::string, Font> m_fonts;

        // Map from paths to loaded JSON documents.
        std::unordered_map<std::string, Json> m_jsons;
    };

}