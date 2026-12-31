#pragma once

#include <Core/ECS/ECS.h>
#include <Core/Components.h>
#include <Graphics/Components.h>
#include <Graphics/Texture.h>
#include <Physics/Components.h>
#include <World/Components.h>
#include <Runtime/ContentLoader.h>
#include <Editor/Context.h>
#include <optional>
#include <variant>
#include <unordered_map>
#include <vector>
#include <string>
#include <cstdint>
#include <imgui.h>

namespace Nova::Editor
{
    /**
     * @brief Editor panel for inspecting and editing the selected entity.
     */
    class InspectorPanel
    {
    public:
        /**
         * @brief Constructs the inspector panel.
         * @param ctx Editor context shared across panels.
         */
        explicit InspectorPanel(Context* ctx);

        /**
         * @brief Draws the inspector panel.
         */
        void Draw();
        /**
         * @brief Sets ImGui window flags used when drawing the panel.
         * @param flags ImGui window flags.
         */
        void SetWindowFlags(ImGuiWindowFlags flags) { m_windowFlags = flags; }

    private:
        /**
         * @brief Describes a pending file picker request for a component field.
         */
        struct PickerRequest
        {
            const char* popupId = nullptr;
            const char* filterExt = "";
            std::string initialPath = "";
            std::function<void(const std::string&)> onConfirm;

            /**
             * @brief Constructs a PickerRequest instance.
             */
            PickerRequest() = default;
            PickerRequest(const char* id, const char* ext, std::function<void(const std::string&)> cb)
                : popupId(id), filterExt(ext), onConfirm(std::move(cb)) {}
            PickerRequest(const char* id, const char* ext, std::string initial, std::function<void(const std::string&)> cb)
                : popupId(id), filterExt(ext), initialPath(std::move(initial)), onConfirm(std::move(cb)) {}
        };
        bool m_pickerOpen = false;
        std::optional<PickerRequest> m_pendingPicker;

        enum class ComponentKind
        {
            Transform2D,
            Camera2D,
            Sprite2D,
            RigidBody2D,
            Tilemap2D,
            BehaviorScript
        };

        struct ComponentMenuState
        {
            bool canMoveUp = false;
            bool canMoveDown = false;
            bool canPaste = false;
            bool canRemove = true;

            bool resetRequested = false;
            bool moveUpRequested = false;
            bool moveDownRequested = false;
            bool removeRequested = false;
            bool copyRequested = false;
            bool pasteRequested = false;
        };

        struct RigidBody2DClipboard
        {
            Vector2 centerOffset = Vector2::ZERO;
            Shape2D shape = Shape2D::NONE;
            float radius = PHYSICS_PPM * 0.5f;
            float fullWidth = PHYSICS_PPM;
            float fullHeight = PHYSICS_PPM;
            float capsuleRadius = PHYSICS_PPM * 0.25f;
            float capsuleHeight = PHYSICS_PPM;
            RigidBodyType2D bodyType = RigidBodyType2D::Dynamic;
            bool isSensor = false;
            bool applyGravity = true;
            float density = 1.0f;
            float restitution = 0.2f;
            float friction = 0.5f;
            bool lockRotation = false;
            float linearDamping = 0.0f;
            float angularDamping = 0.0f;
            uint8_t collisionLayer = 1;
            uint8_t collisionMask = 1;
        };

        struct Tilemap2DClipboard
        {
            std::string sourceMapPath;
            std::vector<TilesetSource2D> tilesetSources;
            int tileW = 16;
            int tileH = 16;
            int collisionLayer = 0;
            std::string collisionGids;
            std::string pendingTexturePath;
            int pendingFirstgid = -1;
        };

        struct BehaviorScriptClipboard
        {
            std::string scriptPath;
            std::string behaviorName;
            Json serializedFields = Json::Object();
        };

        using ComponentClipboard = std::variant<
            std::monostate,
            Transform2D,
            Camera2D,
            Sprite2D,
            RigidBody2DClipboard,
            Tilemap2DClipboard,
            BehaviorScriptClipboard>;

        bool hasComponent(EntityID entity, ComponentKind kind) const;
        std::vector<ComponentKind>& getComponentOrder(const Scene* scene, EntityID entity);
        static bool beginComponentHeader(const char* name, ComponentMenuState& menu,
            const char* iconGlyph = nullptr, ImVec4 iconColor = ImVec4(1, 1, 1, 1));

        /**
         * @brief Draws the multi-selection summary and shared Transform2D editor.
         */
        void drawMultiSelection();

        /**
         * @brief Draws the menu for adding components to the selected entity.
         */
        void drawAddComponentMenu();
        /**
         * @brief Draws the inspector UI for a behavior script component.
         * @param sc Behavior script component to edit.
         * @param menu Context menu state for the component header.
         */
        void drawBehaviorScript(BehaviorScript& sc, ComponentMenuState& menu);
        /**
         * @brief Generates a behavior script stub file.
         * @param path Output script path.
         * @param className Script class name.
         */
        void generateBehaviorStub(const std::string& path, const std::string& className);

        Context* m_ctxRef;
        ImGuiWindowFlags m_windowFlags = 0;

        ECS* m_ecsRef;
        ContentLoader* m_contentLoaderRef;

        // Per-entity display order for Move Up / Move Down
        std::unordered_map<const Scene*, std::unordered_map<EntityID, std::vector<ComponentKind>>> m_componentOrder;

        // Component clipboard for Copy Component / Paste Component Values
        ComponentClipboard m_clipboard;
    };
}