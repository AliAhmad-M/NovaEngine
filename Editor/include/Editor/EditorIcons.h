#pragma once
#include "Editor/IconsFontAwesome6.h"

// Window titles: visible label (with icon) + stable ID after "###".
// Use these everywhere a window is begun, docked, focused or compared by name.
#define NOVA_WIN_HIERARCHY     ICON_FA_LIST " Hierarchy###Hierarchy"
#define NOVA_WIN_SCENE         ICON_FA_GAMEPAD " Scene###Scene"
#define NOVA_WIN_INSPECTOR     ICON_FA_SLIDERS " Inspector###Inspector"
#define NOVA_WIN_ASSETS        ICON_FA_FOLDER_OPEN " Asset Browser###Asset Browser"
#define NOVA_WIN_BUILD_OUTPUT  ICON_FA_HAMMER " Build Output###Build Output"
#define NOVA_WIN_CONSOLE       ICON_FA_TERMINAL " Console###Console"
#define NOVA_WIN_CODE_EDITOR   ICON_FA_CODE " Code Editor###Code Editor"
