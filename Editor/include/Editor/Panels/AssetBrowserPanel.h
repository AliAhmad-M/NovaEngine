#pragma once

#include <string>
#include <vector>
#include <filesystem>
#include <Editor/Context.h>
#include <Graphics/Texture.h>
#include <Runtime/ContentLoader.h>
#include <imgui.h>

namespace Nova::Editor 
{
    /**
     * @brief Types of assets recognized by the asset browser.
     */
    enum class AssetType { Unknown, Texture, Scene, Font, Audio, Script };

    /**
     * @brief Metadata describing a single asset browser entry.
     */
    struct AssetEntry
    {
        std::string path;
        std::string filename;
        uintmax_t   fileSize = 0;

        AssetType type = AssetType::Unknown;
        bool isDirectory = false;
    };

    /**
     * @brief Editor panel for browsing and managing project assets.
     */
    class AssetBrowserPanel
    {
    public:
        /**
         * @brief Constructs the asset browser panel.
         * @param ctx Editor context shared across panels.
         */
        explicit AssetBrowserPanel(Context* ctx);

        /**
         * @brief Draws the asset browser panel.
         */
        void Draw();
        /**
         * @brief Sets ImGui window flags used when drawing the panel.
         * @param flags ImGui window flags.
         */
        void SetWindowFlags(ImGuiWindowFlags flags) { m_windowFlags = flags; }
        /**
         * @brief Sets the root directory displayed by the browser.
         * @param root Root filesystem path.
         */
        void SetRoot(const std::filesystem::path& root);

        /**
         * @brief Refreshes the currently displayed directory listing.
         */
        void Refresh() { refresh(); }

        /**
         * @brief Gets the most recently selected asset path.
         * @return Last selected asset path.
         */
        const std::string& GetLastSelectedPath() const { return m_lastSelectedPath; }

    private:
        /**
         * @brief Refreshes the current directory listing.
         */
        void refresh();
        /**
         * @brief Draws the browser toolbar.
         */
        void drawToolbar();
        /**
         * @brief Draws the current path breadcrumb bar.
         */
        void drawBreadcrumbs();
        /**
         * @brief Draws the directory tree rooted at the given path.
         * @param root Root directory to display.
         */
        void drawDirectoryTree(const std::filesystem::path& root);
        /**
         * @brief Draws the asset grid for the current directory.
         */
        void drawContentGrid();
        /**
         * @brief Draws the status bar.
         */
        void drawStatusBar();
        /**
         * @brief Draws modal dialogs used by the panel.
         */
        void drawModals();

        /**
         * @brief Imports an asset into the current project directory.
         */
        void importAsset();
        /**
         * @brief Creates a new folder in the current directory.
         * @param name Name of the folder to create.
         */
        void createNewFolder(const std::string& name);
        /**
         * @brief Creates a new scene asset in the current directory.
         * @param name Name of the scene to create.
         */
        void createNewScene(const std::string& name);

        /**
         * @brief Classifies an asset type from a file extension.
         * @param ext File extension to classify.
         * @return Detected asset type.
         */
        AssetType   classifyExtension(const std::string& ext) const;
        /**
         * @brief Gets a display label for an asset type.
         * @param t Asset type.
         * @param isDir Whether the entry is a directory.
         * @return Human-readable label.
         */
        const char* assetTypeLabel(AssetType t, bool isDir) const;
        /**
         * @brief Gets a display color for an asset type.
         * @param t Asset type.
         * @param isDir Whether the entry is a directory.
         * @return Color used for the asset entry.
         */
        ImVec4      assetTypeColor(AssetType t, bool isDir) const;
        /**
         * @brief Gets the icon texture for an asset entry.
         * @param entry Asset entry to inspect.
         * @return OpenGL texture handle for the icon.
         */
        GLuint      getEntryIcon(const AssetEntry& entry) const;

        Context* m_ctxRef = nullptr;
        ImGuiWindowFlags         m_windowFlags = 0;
        std::filesystem::path    m_rootPath;
        std::filesystem::path    m_currentPath;
        std::vector<AssetEntry>  m_entries;
        std::string              m_lastSelectedPath;
        std::string              m_selectedFile;

        // Modals & Action States
        bool        m_showDeleteModal = false;
        std::string m_itemToDelete;

        bool        m_showRenameModal = false;
        std::string m_itemToRename;
        char        m_renameBuf[256] = {};

        bool        m_showNewFolderModal = false;
        char        m_newFolderBuf[256] = "NewFolder";

        bool        m_showNewSceneModal = false;
        char        m_newSceneBuf[256] = "NewScene";

        // Icons
        Texture* m_iconFolder;
        Texture* m_iconTexture;
        Texture* m_iconScene;
        Texture* m_iconAudio;
        Texture* m_iconScript;
        Texture* m_iconFont;
        Texture* m_iconFolderNew = nullptr; 

        float  m_iconSize = 64.0f;
        char   m_filter[128] = {};

        ContentLoader* m_contentLoaderRef;
    };
}
