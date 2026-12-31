#pragma once
#include <Core/Behavior/Inspectables.h>
#include <Core/Utilities/Json.h>
#include <algorithm>
#include <cmath>
#include <string>

namespace Nova
{
    /**
     * @brief Wrapper type for an exposed project asset path field with an optional extension filter.
     */
    struct AssetPath
    {
        std::string path;
        std::string filter;

        AssetPath() = default;
        AssetPath(const char* p, const char* ext = "") : path(p ? p : ""), filter(ext ? ext : "") {}
        AssetPath(std::string p, std::string ext = "") : path(std::move(p)), filter(std::move(ext)) {}

        operator const std::string&() const { return path; }
        bool empty() const { return path.empty(); }
        const char* c_str() const { return path.c_str(); }
        AssetPath& operator=(const std::string& s) { path = s; return *this; }
        AssetPath& operator=(const char* s) { path = s ? s : ""; return *this; }
        bool operator==(const AssetPath& o) const { return path == o.path; }
        bool operator!=(const AssetPath& o) const { return path != o.path; }
    };

    inline void ReflectAuto(Inspectables& v, const char* name, bool& field)        { v.Bool(name, &field); }
    inline void ReflectAuto(Inspectables& v, const char* name, int& field)         { v.Int(name, &field); }
    inline void ReflectAuto(Inspectables& v, const char* name, float& field)       { v.Float(name, &field); }
    inline void ReflectAuto(Inspectables& v, const char* name, std::string& field) { v.String(name, &field); }
    inline void ReflectAuto(Inspectables& v, const char* name, Vector2& field)     { v.Vec2(name, &field); }
    inline void ReflectAuto(Inspectables& v, const char* name, Color& field)       { v.Color(name, &field); }
    inline void ReflectAuto(Inspectables& v, const char* name, AssetPath& field)   { v.Path(name, &field.path, field.filter.c_str()); }

    inline void ReflectRange(Inspectables& v, const char* name, float& field, float vmin, float vmax, float speed = 0.01f)
    {
        v.Float(name, &field, speed, vmin, vmax);
    }

    inline void ReflectRange(Inspectables& v, const char* name, int& field, int vmin, int vmax, float speed = 1.0f)
    {
        v.Int(name, &field, speed, vmin, vmax);
    }

    inline void ReflectAsset(Inspectables& v, const char* name, std::string& field, const char* filterExt = "")
    {
        v.Path(name, &field, filterExt ? filterExt : "");
    }

    inline void ReflectAsset(Inspectables& v, const char* name, AssetPath& field, const char* filterExt = "")
    {
        const char* ext = (filterExt && filterExt[0] != '\0') ? filterExt : field.filter.c_str();
        v.Path(name, &field.path, ext);
    }

    /**
     * @brief Inspectables visitor that serializes exposed fields into a Nova::Json object.
     */
    class JsonFieldWriter : public Inspectables
    {
    public:
        Json data = Json::Object();

        void Header(const char*) override {}
        void ReadOnly(const char*, const char*) override {}

        void Float(const char* name, float* value,
            float = 0.01f, float = 0.0f, float = 0.0f, bool = false, float = 1.0f) override
        {
            if (name && value) writeFloat(name, *value);
        }
        void Float(const char* name, std::function<float()> get, std::function<void(float)>,
            float = 0.01f, float = 0.0f, float = 0.0f, bool = false, float = 1.0f) override
        {
            if (name && get) writeFloat(name, get());
        }

        void Int(const char* name, int* value, float = 1.0f, int = 0, int = 0) override
        {
            if (name && value) data[name] = *value;
        }
        void Int(const char* name, std::function<int()> get, std::function<void(int)>,
            float = 1.0f, int = 0, int = 0) override
        {
            if (name && get) data[name] = get();
        }

        void Vec2(const char* name, Vector2* value, float = 0.1f) override
        {
            if (name && value) data[name] = Json::Object({ {"x", value->x}, {"y", value->y} });
        }
        void Vec2(const char* name, std::function<Vector2()> get, std::function<void(Vector2)>, float = 0.1f) override
        {
            if (name && get)
            {
                Vector2 v = get();
                data[name] = Json::Object({ {"x", v.x}, {"y", v.y} });
            }
        }

        void Bool(const char* name, bool* value) override
        {
            if (name && value) data[name] = *value;
        }
        void Bool(const char* name, std::function<bool()> get, std::function<void(bool)>) override
        {
            if (name && get) data[name] = get();
        }

        void String(const char* name, std::string* value) override
        {
            if (name && value) data[name] = *value;
        }
        void String(const char* name, std::function<std::string()> get, std::function<void(std::string)>) override
        {
            if (name && get) data[name] = get();
        }

        void Color(const char* name, struct Color* value) override
        {
            if (name && value)
            {
                data[name] = Json::Object({
                    {"r", static_cast<int>(value->r)},
                    {"g", static_cast<int>(value->g)},
                    {"b", static_cast<int>(value->b)},
                    {"a", static_cast<int>(value->a)}
                });
            }
        }
        void Color(const char* name, std::function<struct Color()> get, std::function<void(struct Color)>) override
        {
            if (name && get)
            {
                struct Color c = get();
                data[name] = Json::Object({
                    {"r", static_cast<int>(c.r)},
                    {"g", static_cast<int>(c.g)},
                    {"b", static_cast<int>(c.b)},
                    {"a", static_cast<int>(c.a)}
                });
            }
        }

        void Path(const char* label, std::string* path, const char* = "") override
        {
            if (label && path) data[label] = *path;
        }
        void Path(const char* label, std::function<std::string()> get, std::function<void(std::string)>,
            const char* = "") override
        {
            if (label && get) data[label] = get();
        }

        void Enum(const char* name, int* value, const char* const*, int) override
        {
            if (name && value) data[name] = *value;
        }
        void Enum(const char* name, std::function<int()> get, std::function<void(int)>,
            const char* const*, int) override
        {
            if (name && get) data[name] = get();
        }

    private:
        void writeFloat(const char* name, float v)
        {
            if (std::isinf(v))
                data[name] = (v > 0.0f) ? Json("inf") : Json("-inf");
            else if (std::isnan(v))
                data[name] = 0.0f;
            else
                data[name] = v;
        }
    };

    /**
     * @brief Inspectables visitor that applies saved JSON field values onto a Behavior.
     *        Gracefully ignores missing keys or fields whose types changed across hot reloads.
     */
    class JsonFieldReader : public Inspectables
    {
    public:
        explicit JsonFieldReader(const Json& src) : m_src(src) {}

        void Header(const char*) override {}
        void ReadOnly(const char*, const char*) override {}

        void Float(const char* name, float* value,
            float = 0.01f, float = 0.0f, float = 0.0f, bool = false, float = 1.0f) override
        {
            if (name && value)
            {
                float out = 0.0f;
                if (readFloat(name, out)) *value = out;
            }
        }
        void Float(const char* name, std::function<float()>, std::function<void(float)> set,
            float = 0.01f, float = 0.0f, float = 0.0f, bool = false, float = 1.0f) override
        {
            if (name && set)
            {
                float out = 0.0f;
                if (readFloat(name, out)) set(out);
            }
        }

        void Int(const char* name, int* value, float = 1.0f, int = 0, int = 0) override
        {
            if (name && value && has(name) && m_src[name].IsNumber())
                *value = m_src[name].AsInt();
        }
        void Int(const char* name, std::function<int()>, std::function<void(int)> set,
            float = 1.0f, int = 0, int = 0) override
        {
            if (name && set && has(name) && m_src[name].IsNumber())
                set(m_src[name].AsInt());
        }

        void Vec2(const char* name, Vector2* value, float = 0.1f) override
        {
            if (name && value)
            {
                Vector2 out;
                if (readVec2(name, out)) *value = out;
            }
        }
        void Vec2(const char* name, std::function<Vector2()>, std::function<void(Vector2)> set, float = 0.1f) override
        {
            if (name && set)
            {
                Vector2 out;
                if (readVec2(name, out)) set(out);
            }
        }

        void Bool(const char* name, bool* value) override
        {
            if (name && value && has(name) && m_src[name].IsBool())
                *value = m_src[name].AsBool();
        }
        void Bool(const char* name, std::function<bool()>, std::function<void(bool)> set) override
        {
            if (name && set && has(name) && m_src[name].IsBool())
                set(m_src[name].AsBool());
        }

        void String(const char* name, std::string* value) override
        {
            if (name && value && has(name) && m_src[name].IsString())
                *value = m_src[name].AsString();
        }
        void String(const char* name, std::function<std::string()>, std::function<void(std::string)> set) override
        {
            if (name && set && has(name) && m_src[name].IsString())
                set(m_src[name].AsString());
        }

        void Color(const char* name, struct Color* value) override
        {
            if (name && value)
            {
                struct Color out;
                if (readColor(name, out)) *value = out;
            }
        }
        void Color(const char* name, std::function<struct Color()>, std::function<void(struct Color)> set) override
        {
            if (name && set)
            {
                struct Color out;
                if (readColor(name, out)) set(out);
            }
        }

        void Path(const char* label, std::string* path, const char* = "") override
        {
            if (label && path && has(label) && m_src[label].IsString())
                *path = m_src[label].AsString();
        }
        void Path(const char* label, std::function<std::string()>, std::function<void(std::string)> set,
            const char* = "") override
        {
            if (label && set && has(label) && m_src[label].IsString())
                set(m_src[label].AsString());
        }

        void Enum(const char* name, int* value, const char* const*, int itemCount) override
        {
            if (name && value && has(name) && m_src[name].IsNumber())
                *value = itemCount > 0 ? std::clamp(m_src[name].AsInt(), 0, itemCount - 1) : m_src[name].AsInt();
        }
        void Enum(const char* name, std::function<int()>, std::function<void(int)> set,
            const char* const*, int itemCount) override
        {
            if (name && set && has(name) && m_src[name].IsNumber())
            {
                int v = m_src[name].AsInt();
                if (itemCount > 0) v = std::clamp(v, 0, itemCount - 1);
                set(v);
            }
        }

    private:
        bool has(const char* name) const
        {
            return m_src.IsObject() && m_src.Contains(name);
        }

        bool readFloat(const char* name, float& out) const
        {
            if (!has(name)) return false;
            const Json& entry = m_src[name];
            if (entry.IsNumber())
            {
                out = entry.AsFloat();
                return true;
            }
            if (entry.IsString())
            {
                if (entry.AsString() == "inf")  { out = INFINITY; return true; }
                if (entry.AsString() == "-inf") { out = -INFINITY; return true; }
            }
            return false;
        }

        bool readVec2(const char* name, Vector2& out) const
        {
            if (!has(name) || !m_src[name].IsObject()) return false;
            const Json& o = m_src[name];
            if (!o.Contains("x") || !o.Contains("y") || !o["x"].IsNumber() || !o["y"].IsNumber())
                return false;
            out.x = o["x"].AsFloat();
            out.y = o["y"].AsFloat();
            return true;
        }

        bool readColor(const char* name, struct Color& out) const
        {
            if (!has(name) || !m_src[name].IsObject()) return false;
            const Json& o = m_src[name];
            if (!o.Contains("r") || !o.Contains("g") || !o.Contains("b"))
                return false;
            auto clampByte = [](int v) -> uint8_t { return static_cast<uint8_t>(std::clamp(v, 0, 255)); };
            out.r = clampByte(o["r"].AsInt(255));
            out.g = clampByte(o["g"].AsInt(255));
            out.b = clampByte(o["b"].AsInt(255));
            out.a = o.Contains("a") ? clampByte(o["a"].AsInt(255)) : 255;
            return true;
        }

        const Json& m_src;
    };
}

/**
 * @brief Declares exposed script fields on a Nova::Behavior subclass.
 *
 * Example:
 *   NOVA_FIELDS(
 *       NOVA_FIELD(speed),
 *       NOVA_FIELD(health),
 *       NOVA_FIELD(tint),
 *       NOVA_ASSET_FIELD(texturePath, ".png")
 *   )
 */
#define NOVA_FIELDS(...)                                                \
    void ReflectFields(Nova::Inspectables& visitor) override            \
    {                                                                   \
        __VA_ARGS__;                                                    \
    }

#define NOVA_FIELD(member)                  Nova::ReflectAuto(visitor, #member, member)
#define NOVA_FIELD_NAMED(label, member)     Nova::ReflectAuto(visitor, label, member)
#define NOVA_FIELD_RANGE(member, vmin, vmax) Nova::ReflectRange(visitor, #member, member, vmin, vmax)
#define NOVA_ASSET_FIELD(member, filterExt) Nova::ReflectAsset(visitor, #member, member, filterExt)
