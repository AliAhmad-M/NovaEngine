#include <Editor/EditorApp.h>

using namespace Nova::Editor;

/**
 * @brief Entry point for the Nova editor application.
 * @return Process exit code.
 */
int main()
{
    EditorApp editor;
    if (!editor.Init())
        return -1;

    editor.Run();
    editor.Shutdown();
    return 0;
}