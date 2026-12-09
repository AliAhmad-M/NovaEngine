#pragma once
#include <string>
#include <functional>
#include <Core/Utilities/Vector2.h>

namespace Nova
{
    /**
     * @brief Interface for exposing editable fields to an inspector.
     */
    class Inspectables
    {
    public:
        /**
         * @brief Destroys the inspector interface.
         */
        virtual ~Inspectables() = default;

        /**
         * @brief Displays a section header.
         * @param label Header label to display.
         */
        virtual void Header(const char* label) = 0;
        /**
         * @brief Displays a read-only value.
         * @param name Field name to display.
         * @param value Value to display.
         */
        virtual void ReadOnly(const char* name, const char* value) = 0;

        /**
         * @brief Exposes an editable float field.
         * @param name Field name to display.
         * @param value Pointer to the float value.
         * @param speed Drag step size.
         * @param vmin Minimum allowed value.
         * @param vmax Maximum allowed value.
         * @param allowInfinity Whether infinity values are allowed.
         * @param infinitySign Sign used when applying infinity.
         */
        virtual void Float(const char* name, float* value,
            float speed = 0.01f, float vmin = 0.0f, float vmax = 0.0f,
            bool allowInfinity = false, float infinitySign = 1.0f) = 0;
        /**
         * @brief Exposes an editable float field through getter and setter callbacks.
         * @param name Field name to display.
         * @param get Callback that returns the current value.
         * @param set Callback that applies a new value.
         * @param speed Drag step size.
         * @param vmin Minimum allowed value.
         * @param vmax Maximum allowed value.
         * @param allowInfinity Whether infinity values are allowed.
         * @param infinitySign Sign used when applying infinity.
         */
        virtual void Float(const char* name, std::function<float()> get, std::function<void(float)> set,
            float speed = 0.01f, float vmin = 0.0f, float vmax = 0.0f,
            bool allowInfinity = false, float infinitySign = 1.0f) = 0;

        /**
         * @brief Exposes an editable integer field.
         * @param name Field name to display.
         * @param value Pointer to the integer value.
         * @param speed Drag step size.
         * @param vmin Minimum allowed value.
         * @param vmax Maximum allowed value.
         */
        virtual void Int(const char* name, int* value, float speed = 1.0f, int vmin = 0, int vmax = 0) = 0;
        /**
         * @brief Exposes an editable integer field through getter and setter callbacks.
         * @param name Field name to display.
         * @param get Callback that returns the current value.
         * @param set Callback that applies a new value.
         * @param speed Drag step size.
         * @param vmin Minimum allowed value.
         * @param vmax Maximum allowed value.
         */
        virtual void Int(const char* name, std::function<int()> get, std::function<void(int)> set,
            float speed = 1.0f, int vmin = 0, int vmax = 0) = 0;

        /**
         * @brief Exposes an editable 2D vector field.
         * @param name Field name to display.
         * @param value Pointer to the vector value.
         * @param speed Drag step size.
         */
        virtual void Vec2(const char* name, Vector2* value, float speed = 0.1f) = 0;
        /**
         * @brief Exposes an editable 2D vector field through getter and setter callbacks.
         * @param name Field name to display.
         * @param get Callback that returns the current value.
         * @param set Callback that applies a new value.
         * @param speed Drag step size.
         */
        virtual void Vec2(const char* name, std::function<Vector2()> get, std::function<void(Vector2)> set,
            float speed = 0.1f) = 0;

        /**
         * @brief Exposes an editable boolean field.
         * @param name Field name to display.
         * @param value Pointer to the boolean value.
         */
        virtual void Bool(const char* name, bool* value) = 0;
        /**
         * @brief Exposes an editable boolean field through getter and setter callbacks.
         * @param name Field name to display.
         * @param get Callback that returns the current value.
         * @param set Callback that applies a new value.
         */
        virtual void Bool(const char* name, std::function<bool()> get, std::function<void(bool)> set) = 0;

        /**
         * @brief Exposes an editable string field.
         * @param name Field name to display.
         * @param value Pointer to the string value.
         */
        virtual void String(const char* name, std::string* value) = 0;
        /**
         * @brief Exposes an editable string field through getter and setter callbacks.
         * @param name Field name to display.
         * @param get Callback that returns the current value.
         * @param set Callback that applies a new value.
         */
        virtual void String(const char* name, std::function<std::string()> get, std::function<void(std::string)> set) = 0;
        
        /**
         * @brief Exposes an editable file path field.
         * @param label Field label to display.
         * @param path Pointer to the path string.
         * @param filterExt File extension filter to apply.
         */
        virtual void Path(const char* label, std::string* path, const char* filterExt) = 0;

        /**
         * @brief Groups related inspector fields under a label.
         * @param label Group label to display.
         * @param body Callback that emits the grouped fields.
         */
        virtual void Group(const char* label, std::function<void()> body) { body(); }

        /**
         * @brief Exposes an editable enumeration field.
         * @param name Field name to display.
         * @param value Pointer to the selected enum index.
         * @param items Array of item labels.
         * @param itemCount Number of items in the array.
         */
        virtual void Enum(const char* name, int* value, const char* const* items, int itemCount) {}
        /**
         * @brief Exposes an editable enumeration field through getter and setter callbacks.
         * @param name Field name to display.
         * @param get Callback that returns the current selected index.
         * @param set Callback that applies a new selected index.
         * @param items Array of item labels.
         * @param itemCount Number of items in the array.
         */
        virtual void Enum(const char* name, std::function<int()> get, std::function<void(int)> set,
            const char* const* items, int itemCount) {}

        /**
         * @brief Displays a group of fields in a disabled state.
         * @param disabled Whether the grouped fields should be disabled.
         * @param body Callback that emits the grouped fields.
         */
        virtual void Disabled(bool disabled, std::function<void()> body) { body(); }

        /**
         * @brief Displays a button that triggers an action.
         * @param label Button label to display.
         * @param onClick Callback invoked when the button is pressed.
         */
        virtual void Button(const char* label, std::function<void()> onClick) {}
    };
}