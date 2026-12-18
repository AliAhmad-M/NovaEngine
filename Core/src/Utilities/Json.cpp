#include <Core/Utilities/Json.h>
#include <Core/Debug.h>
#include <nlohmann/json.hpp>
#include <fstream>
#include <stdexcept>

using namespace Nova;

namespace
{
    Json FromNlohmann(const nlohmann::json& src)
    {
        if (src.is_null())
            return Json(nullptr);
        if (src.is_boolean())
            return Json(src.get<bool>());
        if (src.is_number_unsigned())
            return Json(src.get<uint64_t>());
        if (src.is_number_integer())
            return Json(src.get<int64_t>());
        if (src.is_number_float())
            return Json(src.get<double>());
        if (src.is_string())
            return Json(src.get<std::string>());

        if (src.is_array())
        {
            Json::ArrayType arr;
            arr.reserve(src.size());
            for (const auto& elem : src)
                arr.push_back(FromNlohmann(elem));
            return Json(std::move(arr));
        }

        if (src.is_object())
        {
            Json::ObjectType obj;
            for (const auto& [k, v] : src.items())
                obj.emplace(k, FromNlohmann(v));
            return Json(std::move(obj));
        }

        return Json(nullptr);
    }

    nlohmann::json ToNlohmann(const Json& src)
    {
        switch (src.GetType())
        {
        case Json::Type::Null:
            return nullptr;
        case Json::Type::Bool:
            return src.AsBool();
        case Json::Type::Int:
            return src.AsInt64();
        case Json::Type::UInt:
            return src.AsUInt64();
        case Json::Type::Float:
            return src.AsDouble();
        case Json::Type::String:
            return src.AsString();
        case Json::Type::Array:
        {
            nlohmann::json arr = nlohmann::json::array();
            for (const auto& elem : src.AsArray())
                arr.push_back(ToNlohmann(elem));
            return arr;
        }
        case Json::Type::Object:
        {
            nlohmann::json obj = nlohmann::json::object();
            for (const auto& [k, v] : src.AsObject())
                obj[k] = ToNlohmann(v);
            return obj;
        }
        }
        return nullptr;
    }

    const Json& NullJson()
    {
        static const Json s_null;
        return s_null;
    }
}

Json::Json(const char* value) : m_type(Type::String)
{
    m_data.s = new std::string(value ? value : "");
}

Json::Json(const std::string& value) : m_type(Type::String)
{
    m_data.s = new std::string(value);
}

Json::Json(std::string&& value) : m_type(Type::String)
{
    m_data.s = new std::string(std::move(value));
}

Json::Json(const ArrayType& value) : m_type(Type::Array)
{
    m_data.arr = new ArrayType(value);
}

Json::Json(ArrayType&& value) : m_type(Type::Array)
{
    m_data.arr = new ArrayType(std::move(value));
}

Json::Json(const ObjectType& value) : m_type(Type::Object)
{
    m_data.obj = new ObjectType(value);
}

Json::Json(ObjectType&& value) : m_type(Type::Object)
{
    m_data.obj = new ObjectType(std::move(value));
}

Json::Json(const Json& other)
{
    copyFrom(other);
}

Json::Json(Json&& other) noexcept
{
    moveFrom(std::move(other));
}

Json& Json::operator=(const Json& other)
{
    if (this != &other)
    {
        Clear();
        copyFrom(other);
    }
    return *this;
}

Json& Json::operator=(Json&& other) noexcept
{
    if (this != &other)
    {
        Clear();
        moveFrom(std::move(other));
    }
    return *this;
}

Json::~Json()
{
    Clear();
}

Json Json::Object()
{
    return Json(ObjectType{});
}

Json Json::Object(std::initializer_list<std::pair<const std::string, Json>> fields)
{
    ObjectType obj;
    for (const auto& kv : fields)
        obj.emplace(kv.first, kv.second);
    return Json(std::move(obj));
}

Json Json::Array()
{
    return Json(ArrayType{});
}

Json Json::Array(std::initializer_list<Json> items)
{
    return Json(ArrayType(items));
}

bool Json::LoadFromFile(const std::string& path)
{
    std::ifstream file(path);
    if (!file.is_open())
    {
        Debug::LogWarn("Failed to open JSON file: %s", path.c_str());
        return false;
    }

    try
    {
        nlohmann::json parsed = nlohmann::json::parse(file);
        *this = FromNlohmann(parsed);
        return true;
    }
    catch (const std::exception& e)
    {
        Debug::LogError("Failed to parse JSON file '%s': %s", path.c_str(), e.what());
        return false;
    }
}

bool Json::Parse(const std::string& jsonText)
{
    try
    {
        nlohmann::json parsed = nlohmann::json::parse(jsonText);
        *this = FromNlohmann(parsed);
        return true;
    }
    catch (const std::exception& e)
    {
        Debug::LogError("Failed to parse JSON string: %s", e.what());
        return false;
    }
}

bool Json::SaveToFile(const std::string& path, int indent) const
{
    std::ofstream out(path, std::ios::trunc);
    if (!out.is_open())
    {
        Debug::LogError("Failed to open JSON file for writing: %s", path.c_str());
        return false;
    }

    out << Dump(indent);
    return out.good();
}

std::string Json::Dump(int indent) const
{
    return ToNlohmann(*this).dump(indent);
}

void Json::Clear()
{
    switch (m_type)
    {
    case Type::String:
        delete m_data.s;
        break;
    case Type::Array:
        delete m_data.arr;
        break;
    case Type::Object:
        delete m_data.obj;
        break;
    default:
        break;
    }
    m_type = Type::Null;
    m_data.u = 0;
}

bool Json::Contains(const std::string& key) const
{
    if (m_type != Type::Object || !m_data.obj)
        return false;
    return m_data.obj->find(key) != m_data.obj->end();
}

size_t Json::Size() const
{
    switch (m_type)
    {
    case Type::Null:
        return 0;
    case Type::Array:
        return m_data.arr ? m_data.arr->size() : 0;
    case Type::Object:
        return m_data.obj ? m_data.obj->size() : 0;
    default:
        return 1;
    }
}

bool Json::Empty() const
{
    switch (m_type)
    {
    case Type::Null:
        return true;
    case Type::Array:
        return !m_data.arr || m_data.arr->empty();
    case Type::Object:
        return !m_data.obj || m_data.obj->empty();
    default:
        return false;
    }
}

bool Json::Erase(const std::string& key)
{
    if (m_type != Type::Object || !m_data.obj)
        return false;
    return m_data.obj->erase(key) > 0;
}

void Json::PushBack(const Json& value)
{
    if (m_type == Type::Null)
    {
        m_type = Type::Array;
        m_data.arr = new ArrayType();
    }
    if (m_type != Type::Array)
        throw std::runtime_error("Nova::Json::PushBack called on non-array value");
    m_data.arr->push_back(value);
}

void Json::PushBack(Json&& value)
{
    if (m_type == Type::Null)
    {
        m_type = Type::Array;
        m_data.arr = new ArrayType();
    }
    if (m_type != Type::Array)
        throw std::runtime_error("Nova::Json::PushBack called on non-array value");
    m_data.arr->push_back(std::move(value));
}

Json& Json::operator[](const std::string& key)
{
    if (m_type == Type::Null)
    {
        m_type = Type::Object;
        m_data.obj = new ObjectType();
    }
    if (m_type != Type::Object)
        throw std::runtime_error("Nova::Json::operator[key] called on non-object value");
    return (*m_data.obj)[key];
}

const Json& Json::operator[](const std::string& key) const
{
    if (m_type != Type::Object || !m_data.obj)
        return NullJson();
    auto it = m_data.obj->find(key);
    return it != m_data.obj->end() ? it->second : NullJson();
}

Json& Json::atIndex(size_t index)
{
    if (m_type != Type::Array || !m_data.arr || index >= m_data.arr->size())
        throw std::out_of_range("Nova::Json array index out of range");
    return (*m_data.arr)[index];
}

const Json& Json::atIndexConst(size_t index) const
{
    if (m_type != Type::Array || !m_data.arr || index >= m_data.arr->size())
        return NullJson();
    return (*m_data.arr)[index];
}

const Json::ArrayType& Json::AsArray() const
{
    static const ArrayType s_empty;
    return (m_type == Type::Array && m_data.arr) ? *m_data.arr : s_empty;
}

Json::ArrayType& Json::AsArray()
{
    if (m_type == Type::Null)
    {
        m_type = Type::Array;
        m_data.arr = new ArrayType();
    }
    if (m_type != Type::Array)
        throw std::runtime_error("Nova::Json::AsArray called on non-array value");
    return *m_data.arr;
}

const Json::ObjectType& Json::AsObject() const
{
    static const ObjectType s_empty;
    return (m_type == Type::Object && m_data.obj) ? *m_data.obj : s_empty;
}

Json::ObjectType& Json::AsObject()
{
    if (m_type == Type::Null)
    {
        m_type = Type::Object;
        m_data.obj = new ObjectType();
    }
    if (m_type != Type::Object)
        throw std::runtime_error("Nova::Json::AsObject called on non-object value");
    return *m_data.obj;
}

bool Json::AsBool(bool defaultValue) const
{
    return (m_type == Type::Bool) ? m_data.b : defaultValue;
}

int Json::AsInt(int defaultValue) const
{
    switch (m_type)
    {
    case Type::Int:   return static_cast<int>(m_data.i);
    case Type::UInt:  return static_cast<int>(m_data.u);
    case Type::Float: return static_cast<int>(m_data.d);
    default:          return defaultValue;
    }
}

int64_t Json::AsInt64(int64_t defaultValue) const
{
    switch (m_type)
    {
    case Type::Int:   return m_data.i;
    case Type::UInt:  return static_cast<int64_t>(m_data.u);
    case Type::Float: return static_cast<int64_t>(m_data.d);
    default:          return defaultValue;
    }
}

uint64_t Json::AsUInt64(uint64_t defaultValue) const
{
    switch (m_type)
    {
    case Type::UInt:  return m_data.u;
    case Type::Int:   return static_cast<uint64_t>(m_data.i);
    case Type::Float: return static_cast<uint64_t>(m_data.d);
    default:          return defaultValue;
    }
}

float Json::AsFloat(float defaultValue) const
{
    switch (m_type)
    {
    case Type::Float: return static_cast<float>(m_data.d);
    case Type::Int:   return static_cast<float>(m_data.i);
    case Type::UInt:  return static_cast<float>(m_data.u);
    default:          return defaultValue;
    }
}

double Json::AsDouble(double defaultValue) const
{
    switch (m_type)
    {
    case Type::Float: return m_data.d;
    case Type::Int:   return static_cast<double>(m_data.i);
    case Type::UInt:  return static_cast<double>(m_data.u);
    default:          return defaultValue;
    }
}

const std::string& Json::AsString() const
{
    static const std::string s_empty;
    return (m_type == Type::String && m_data.s) ? *m_data.s : s_empty;
}

bool Json::operator==(const Json& other) const
{
    if (IsNumber() && other.IsNumber())
        return AsDouble() == other.AsDouble();

    if (m_type != other.m_type)
        return false;

    switch (m_type)
    {
    case Type::Null:   return true;
    case Type::Bool:   return m_data.b == other.m_data.b;
    case Type::String: return *m_data.s == *other.m_data.s;
    case Type::Array:  return *m_data.arr == *other.m_data.arr;
    case Type::Object: return *m_data.obj == *other.m_data.obj;
    default:           return false;
    }
}

void Json::copyFrom(const Json& other)
{
    m_type = other.m_type;
    switch (m_type)
    {
    case Type::Null:   m_data.u = 0; break;
    case Type::Bool:   m_data.b = other.m_data.b; break;
    case Type::Int:    m_data.i = other.m_data.i; break;
    case Type::UInt:   m_data.u = other.m_data.u; break;
    case Type::Float:  m_data.d = other.m_data.d; break;
    case Type::String: m_data.s = new std::string(*other.m_data.s); break;
    case Type::Array:  m_data.arr = new ArrayType(*other.m_data.arr); break;
    case Type::Object: m_data.obj = new ObjectType(*other.m_data.obj); break;
    }
}

void Json::moveFrom(Json&& other) noexcept
{
    m_type = other.m_type;
    m_data = other.m_data;
    other.m_type = Type::Null;
    other.m_data.u = 0;
}
