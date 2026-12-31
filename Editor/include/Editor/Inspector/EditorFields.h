#pragma once

#include <Core/Behavior/Inspectables.h>
#include <imgui.h>

namespace Nova::Editor
{
    /**
     * @brief ImGui-backed implementation of Inspectables used by the editor inspector.
     */
    class EditorFields : public Inspectables
    {
    public:
        /**
         * @brief Draws a section header.
         * @param label Header text to display.
         */
        void Header(const char* label) override;

        /**
         * @brief Draws a read-only text field.
         * @param name Field label.
         * @param value Value to display.
         */
        void ReadOnly(const char* name, const char* value) override;

        /**
         * @brief Draws an editable float field.
         * @param name Field label.
         * @param value Float value to edit.
         * @param speed Drag speed.
         * @param vmin Minimum value.
         * @param vmax Maximum value.
         * @param allowInfinity Whether infinity is allowed.
         * @param infinitySign Sign used when applying infinity.
         */
        void Float(const char* name, float* value,
            float speed = 0.01f, float vmin = 0.0f, float vmax = 0.0f,
            bool allowInfinity = false, float infinitySign = 1.0f) override;

        /**
         * @brief Draws an editable float field backed by getter/setter callbacks.
         * @param name Field label.
         * @param get Getter callback.
         * @param set Setter callback.
         * @param speed Drag speed.
         * @param vmin Minimum value.
         * @param vmax Maximum value.
         * @param allowInfinity Whether infinity is allowed.
         * @param infinitySign Sign used when applying infinity.
         */
        void Float(const char* name, std::function<float()> get, std::function<void(float)> set,
            float speed = 0.01f, float vmin = 0.0f, float vmax = 0.0f,
            bool allowInfinity = false, float infinitySign = 1.0f) override;

        /**
         * @brief Draws an editable integer field.
         * @param name Field label.
         * @param value Integer value to edit.
         * @param speed Drag speed.
         * @param vmin Minimum value.
         * @param vmax Maximum value.
         */
        void Int(const char* name, int* value, float speed = 1.0f, int vmin = 0, int vmax = 0) override;

        /**
         * @brief Draws an editable integer field backed by getter/setter callbacks.
         * @param name Field label.
         * @param get Getter callback.
         * @param set Setter callback.
         * @param speed Drag speed.
         * @param vmin Minimum value.
         * @param vmax Maximum value.
         */
        void Int(const char* name, std::function<int()> get, std::function<void(int)> set,
            float speed = 1.0f, int vmin = 0, int vmax = 0) override;

        /**
         * @brief Draws an editable 2D vector field.
         * @param name Field label.
         * @param value Vector value to edit.
         * @param speed Drag speed.
         */
        void Vec2(const char* name, Vector2* value, float speed = 0.1f) override;

        /**
         * @brief Draws an editable 2D vector field backed by getter/setter callbacks.
         * @param name Field label.
         * @param get Getter callback.
         * @param set Setter callback.
         * @param speed Drag speed.
         */
        void Vec2(const char* name, std::function<Vector2()> get, std::function<void(Vector2)> set,
            float speed = 0.1f) override;

        /**
         * @brief Draws an editable boolean field.
         * @param name Field label.
         * @param value Boolean value to edit.
         */
        void Bool(const char* name, bool* value) override;

        /**
         * @brief Draws an editable boolean field backed by getter/setter callbacks.
         * @param name Field label.
         * @param get Getter callback.
         * @param set Setter callback.
         */
        void Bool(const char* name, std::function<bool()> get, std::function<void(bool)> set) override;

        /**
         * @brief Draws an editable string field.
         * @param name Field label.
         * @param value String value to edit.
         */
        void String(const char* name, std::string* value) override;

        /**
         * @brief Draws an editable string field backed by getter/setter callbacks.
         * @param name Field label.
         * @param get Getter callback.
         * @param set Setter callback.
         */
        void String(const char* name, std::function<std::string()> get, std::function<void(std::string)> set) override;

        void Color(const char* name, struct Color* value) override;
        void Color(const char* name, std::function<struct Color()> get, std::function<void(struct Color)> set) override;

        /** @brief Callback type used to request a file picker popup. */
        using PickerFn = std::function<void(const char* popupId, const char* ext,
            std::function<void(const std::string&)> onConfirm)>;

        /** @brief Optional picker request callback supplied by the inspector panel. */
        PickerFn requestPicker;

        /** @brief Set to true if any field widget was modified during this ReflectFields pass. */
        bool anyChanged = false;

        /** @brief Number of fields/rows rendered during this ReflectFields pass. */
        int fieldCount = 0;

        /**
         * @brief Draws a path field with a picker button.
         * @param label Field label.
         * @param path Path string to edit.
         * @param filterExt File extension filter.
         */
        void Path(const char* label, std::string* path, const char* filterExt = "") override;
        void Path(const char* label, std::function<std::string()> get, std::function<void(std::string)> set,
            const char* filterExt = "") override;

        /**
         * @brief Draws a collapsible group of fields.
         * @param label Group label.
         * @param body Callback that draws the group contents.
         */
        void Group(const char* label, std::function<void()> body) override;

        /**
         * @brief Draws an enum selection field.
         * @param name Field label.
         * @param value Enum index to edit.
         * @param items Display names for enum values.
         * @param itemCount Number of enum entries.
         */
        void Enum(const char* name, int* value, const char* const* items, int itemCount) override;

        /**
         * @brief Draws an enum selection field backed by getter/setter callbacks.
         * @param name Field label.
         * @param get Getter callback.
         * @param set Setter callback.
         * @param items Display names for enum values.
         * @param itemCount Number of enum entries.
         */
        void Enum(const char* name, std::function<int()> get, std::function<void(int)> set,
            const char* const* items, int itemCount) override;

        /**
         * @brief Draws a block of fields in a disabled state.
         * @param disabled Whether the block should be disabled.
         * @param body Callback that draws the disabled contents.
         */
        void Disabled(bool disabled, std::function<void()> body) override;

        /**
         * @brief Draws a button field.
         * @param label Button label.
         * @param onClick Callback invoked when the button is clicked.
         */
        void Button(const char* label, std::function<void()> onClick) override;

    private:
        /**
         * @brief Begins a labeled inspector row.
         * @param name Row label.
         */
        void beginRow(const char* name);

        /**
         * @brief Ends the current inspector row.
         */
        static void endRow();

        /**
         * @brief Pushes the common inspector field style.
         */
        static void pushFieldStyle();

        /**
         * @brief Pops the common inspector field style.
         */
        static void popFieldStyle();

        /**
         * @brief Draws a toggle switch widget.
         * @param id ImGui widget identifier.
         * @param v Boolean value to edit.
         * @return True when the value changed.
         */
        static bool drawToggleSwitch(const char* id, bool& v);

        /**
         * @brief Draws a colored axis float drag widget.
         * @param axisLabel Axis label displayed on the button.
         * @param dragId ImGui drag identifier.
         * @param val Float value to edit.
         * @param speed Drag speed.
         * @param width Widget width.
         * @param baseCol Base button color.
         * @param hoverCol Hover button color.
         * @return True when the value changed.
         */
        static bool drawAxisFloat(const char* axisLabel, const char* dragId, float& val,
            float speed, float width, const ImVec4& baseCol, const ImVec4& hoverCol);

        /**
         * @brief Draws a float editor widget.
         * @param v Float value to edit.
         * @param speed Drag speed.
         * @param vmin Minimum value.
         * @param vmax Maximum value.
         * @param allowInfinity Whether infinity is allowed.
         * @param infinitySign Sign used when applying infinity.
         * @return True when the value changed.
         */
        static bool drawFloatWidget(float& v, float speed, float vmin, float vmax,
            bool allowInfinity, float infinitySign);

        /**
         * @brief Draws an integer editor widget.
         * @param v Integer value to edit.
         * @param speed Drag speed.
         * @param vmin Minimum value.
         * @param vmax Maximum value.
         * @return True when the value changed.
         */
        static bool drawIntWidget(int& v, float speed, int vmin, int vmax);

        /**
         * @brief Draws a 2D vector editor widget.
         * @param v Vector value to edit.
         * @param speed Drag speed.
         * @return True when the value changed.
         */
        static bool drawVec2Widget(Vector2& v, float speed);

        /**
         * @brief Draws a boolean editor widget.
         * @param v Boolean value to edit.
         * @return True when the value changed.
         */
        static bool drawBoolWidget(bool& v);

        /**
         * @brief Draws a string editor widget.
         * @param v String value to edit.
         * @return True when the value changed.
         */
        static bool drawStringWidget(std::string& v);
        static bool drawColorWidget(struct Color& v);

        /**
         * @brief Draws an enum combo widget.
         * @param v Selected enum index.
         * @param items Display names for enum values.
         * @param itemCount Number of enum entries.
         * @return True when the value changed.
         */
        static bool drawEnumWidget(int& v, const char* const* items, int itemCount);
    };
}