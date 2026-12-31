# Nova Engine

Nova is a custom C++ game engine for Windows (Linux development planned). It has a working 2D toolset (ECS, instanced OpenGL rendering, Box2D physics, tilemaps, Play-in-Editor, and C++ hot reload). 3D rendering and audio are planned.

> Work in progress.

## What's Inside

### Engine Runtime
- **Sparse-set ECS**: Component storage with parent-child 2D transform hierarchies (`Transform2D`, `WorldTransform2D`, `Parent`, `Sprite2D`, `Camera2D`, `RigidBody2D`, `Tilemap2D`, `BehaviorScript`).
- **2D OpenGL renderer**: Instanced quad batching, sprite sheet frame slicing and animation, z-index layering, and optional Y-sorting.
- **Physics**: Box2D integration supporting static, dynamic, and kinematic bodies, box and circle shapes, sensors, and collision layers/masks. Jolt Physics is linked and initialized for upcoming 3D work.
- **Tilemaps**: Loads Tiled JSON maps, bakes tile layers to textures, and generates rectangular collision bodies from configured tile GIDs.
- **Input and scenes**: Action-based input mapping (`InputMap`), JSON `.nvsn` scene files, and runtime scene switching (`SceneManager`).

### Editor
- **Docking workspace**: Built with Dear ImGui and ImGuizmo, with Scene, Hierarchy, Inspector, Asset Browser, Code Editor, Console, Build Output, and Project Settings (input bindings, physics, window/aspect ratio) panels.
- **Viewport interaction**: Click and marquee box selection against full rotated and scaled entity bounds, click-again overlap cycling, constant-width selection outlines, clickable icons for cameras and empties, and single- or multi-entity transform gizmos with undo/redo.
- **Play-in-Editor**: Run the game inside the Scene panel with Play, Pause, Step, and Stop. Pressing Play snapshots the scene in memory; pressing Stop restores the exact pre-Play state.
- **Built-in C++ editor and Visual Studio workflow**: Edit `.hpp` and `.cpp` script pairs directly in the editor with C++ syntax highlighting and clickable compile errors, or open them in Visual Studio. A background file watcher detects external saves and prompts if a file has unsaved edits in the built-in editor.
- **Standalone builds**: Package and launch a standalone `Game.exe` separately from in-editor script compilation.

## How C++ Hot Reload Works

Game scripts live in a project's `scripts/` directory and compile into a separate `GameScripts.dll` target, independent of the engine libraries and standalone `Game.exe`.

1. On load, the editor copies `GameScripts.dll` to a shadow file and binds a shared `HostContext` into the DLL so both sides share one instance of `Services`, `BehaviorRegistry`, `Debug`, the ImGui context, and GLAD function pointers.
2. Each script rebuild uses a unique PDB suffix so Visual Studio and Windows file locks do not block recompilation while the previous DLL is loaded.
3. Saving a script in Edit or Play mode triggers a background build of `GameScripts` only. If compilation fails, file/line errors appear in the Console and Code Editor while the last working DLL stays loaded.
4. When a rebuild succeeds, the editor serializes exposed fields from live behavior instances, destroys them, unloads the old DLL, loads the new DLL, and re-instantiates behaviors with their preserved field values.

## Writing a Script

Gameplay scripts inherit from `Nova::Behavior`. Use `NOVA_FIELDS(...)` to expose fields to the Inspector and `.nvsn` scene serializer (`bool`, `int`, `float`, `std::string`, `Nova::Vector2`, `Nova::Color`, `Nova::AssetPath`), and `REGISTER_BEHAVIOR` in the `.cpp` file to register the class.

```cpp
// scripts/PlayerController.hpp
#pragma once
#include <Core/Behavior/Behavior.h>
#include <Core/Components/Transform2D.h>
#include <Platform/InputMap.h>

class PlayerController : public Nova::Behavior
{
public:
    float moveSpeed = 180.0f;
    bool canMove = true;

    const char* GetName() const override { return "PlayerController"; }

    NOVA_FIELDS(
        NOVA_FIELD_RANGE(moveSpeed, 0.0f, 600.0f, 1.0f),
        NOVA_FIELD(canMove)
    )

    void OnUpdate(float dt) override
    {
        if (!canMove) return;

        auto* input = Nova::Services::Fetch<Nova::InputMap>();
        auto* transform = GetComponent<Nova::Transform2D>();
        if (!input || !transform) return;

        if (input->IsActionDown("move_right")) transform->position.x += moveSpeed * dt;
        if (input->IsActionDown("move_left"))  transform->position.x -= moveSpeed * dt;
    }
};
```

```cpp
// scripts/PlayerController.cpp
#include "PlayerController.hpp"
#include <Core/Behavior/BehaviorRegistry.h>

REGISTER_BEHAVIOR(PlayerController)
```

## Game Project Layout

Projects created from the Nova launcher follow this directory structure:

```text
MyGame/
├── assets/          # Textures, tilemaps, and other content
├── scenes/          # .nvsn scene files
├── scripts/         # Behavior .hpp / .cpp files (built into GameScripts.dll)
├── src/             # Standalone entry point (main.cpp)
├── build/           # CMake build output (GameScripts.dll, Game.exe, VS solution)
├── CMakeLists.txt   # Generated project build file using Nova::Engine
├── project.json     # Project metadata and startup scene
└── settings.json    # Input bindings, physics config, and window resolution
```

## Repository Structure

| Module | Responsibility |
|---|---|
| `Core` | Sparse-set ECS, service locator, math types, JSON wrapper, logging, thread pool, behavior registry, and field reflection |
| `Platform` | GLFW window wrapper and action-based `InputMap` |
| `Graphics` | OpenGL 3.3 instanced sprite renderer, textures, `Sprite2D`, `Camera2D`, and `SpriteSystem2D` / `CameraSystem2D` |
| `Physics` | Box2D 2D rigid body component and system, Jolt Physics setup |
| `World` | Tiled JSON tilemap component, layer texture baking, and collider generation |
| `Runtime` | `Engine` loop, Play-in-Editor update loop, `SceneLoader`, `SceneManager`, `ContentLoader`, and `GameCodeBridge` |
| `Editor` | ImGui editor application, panels, viewport picking/outlines/gizmos, built-in code editor, `ScriptHost`, `ScriptWatcher`, and project management |

## Dependencies

Managed via `vcpkg.json`:

- **OpenGL + GLAD**: Rendering
- **GLFW**: Windowing and input
- **GLM**: Math helpers
- **Dear ImGui (docking) + ImGuizmo**: Editor UI and transform gizmos
- **Box2D**: 2D physics
- **Jolt Physics**: 3D physics
- **nlohmann/json**: JSON serialization
- **stb + FreeType**: Image and font loading
- **OpenAL Soft**: Audio (linked, engine integration pending)

## Building from Source

### Prerequisites
- Windows (x64)
- Visual Studio with C++ desktop workload (C++17)
- [vcpkg](https://github.com/microsoft/vcpkg) with Visual Studio integration enabled
- CMake 3.20+ (used by the editor to configure and build game projects)

### Build Steps

1. Clone the repository and open `NovaEngine.sln` in Visual Studio, or run from a Visual Studio Developer Command Prompt:

   ```powershell
   msbuild NovaEngine.sln /p:Configuration=Release /p:Platform=x64 /m
   ```

2. The `Editor` post-build event runs `stage_sdk.bat`, staging engine headers, `.lib` binaries, `GameCodeBridge.cpp`, and `NovaConfig.cmake` into `Editor/bin/x64/Release/Output/sdk/`.
3. Run `Editor/bin/x64/Release/Output/Editor.exe` to create or open a project.

## Editor Shortcuts

| Shortcut | Action |
|---|---|
| `F5` / `Shift+F5` | Play / Stop in Editor |
| `F6` | Pause / Resume Play mode |
| `F10` | Step one frame while paused |
| `W` / `E` / `R` | Translate / Rotate / Scale gizmo |
| `Right-drag` / `Middle-drag` | Pan Scene viewport |
| `Scroll wheel` | Zoom Scene viewport |
| `Ctrl+Click` / `Shift+Click` | Toggle or range-select entities |
| `Ctrl+B` | Recompile `GameScripts` DLL |
| `Ctrl+S` | Save active scene (or script in Code Editor) |
| `Ctrl+Z` / `Ctrl+Y` | Undo / Redo |
| `Ctrl+C` / `Ctrl+V` / `Ctrl+D` | Copy / Paste / Duplicate selection |
| `Del` / `F2` | Delete / Rename selected entity |

## Planned Work

- 3D rendering pipeline and Jolt Physics components
- Audio system backed by OpenAL Soft
- Prefabs and animation editor tooling

## License

MIT License. See [LICENSE](LICENSE).
