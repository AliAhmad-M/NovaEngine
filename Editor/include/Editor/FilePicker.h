#pragma once
#include <string>
#include <functional>

namespace Nova::Editor 
{
    /**
     * @brief Opens a native OS file selection dialog.
     * @param title Dialog window title.
     * @param filterName Human-readable file filter label.
     * @param filterSpec File filter pattern string.
     * @param defaultPath Optional initial directory or file path.
     * @return Selected file path, or an empty string if cancelled.
     */
    std::string OpenNativeFileDialog(
        const char* title,
        const char* filterName,
        const char* filterSpec,
        const std::string& defaultPath = ""
    );

    /**
     * @brief Opens a native OS save-file dialog.
     * @param title Dialog window title.
     * @param filterName Human-readable file filter label.
     * @param filterSpec File filter pattern string.
     * @param defaultPath Optional initial directory.
     * @param defaultName Optional suggested file name.
     * @return Selected output path, or an empty string if cancelled.
     */
    std::string SaveNativeFileDialog(
        const char* title,
        const char* filterName,
        const char* filterSpec,
        const std::string& defaultPath = "",
        const std::string& defaultName = ""
    );

    /**
     * @brief Opens a native OS folder selection dialog.
     * @param title Dialog window title.
     * @param defaultPath Optional initial folder path.
     * @return Selected folder path, or an empty string if cancelled.
     */
    std::string OpenNativeFolderDialog(
        const char* title,
        const std::string& defaultPath = ""
    );

    /**
     * @brief Draws an in-engine ImGui file picker modal.
     * @param id ImGui popup identifier.
     * @param currentPath Path buffer used as the picker working location and selection.
     * @param filterExt Optional extension filter, such as ".png".
     * @param onConfirm Optional callback invoked when the user confirms a selection.
     * @return True when the picker consumed a frame draw call.
     */
    bool DrawFilePicker(
        const char* id,
        std::string& currentPath,
        const char* filterExt = nullptr,
        std::function<void(const std::string&)> onConfirm = nullptr
    );
}