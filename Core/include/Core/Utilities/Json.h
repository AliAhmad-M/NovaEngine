#pragma once
#include <cstdint>
#include <cstddef>
#include <initializer_list>
#include <map>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace Nova
{
    /**
     * @brief Engine JSON value container backed by nlohmann::json for parsing and serialization.
     */
    class Json
    {
    public:
        /**
         * @brief Underlying JSON value type.
         */
        enum class Type
        {
            Null,
            Bool,
            Int,
            UInt,
            Float,
            String,
            Array,
            Object
        };

        using ArrayType  = std::vector<Json>;
        using ObjectType = std::map<std::string, Json>;

        /** @brief Constructs a null JSON value. */
        Json() noexcept = default;

        /** @brief Constructs a null JSON value. */
        Json(std::nullptr_t) noexcept : m_type(Type::Null) {}

        /** @brief Constructs a boolean JSON value. */
        Json(bool value) noexcept : m_type(Type::Bool) { m_data.b = value; }

        /** @brief Constructs an integer or unsigned integer JSON value. */
        template<typename T, std::enable_if_t<std::is_integral_v<T> && !std::is_same_v<T, bool>, int> = 0>
        Json(T value) noexcept
        {
            if constexpr (std::is_unsigned_v<T>)
            {
                m_type = Type::UInt;
                m_data.u = static_cast<uint64_t>(value);
            }
            else
            {
                m_type = Type::Int;
                m_data.i = static_cast<int64_t>(value);
            }
        }

        /** @brief Constructs a floating-point JSON value. */
        Json(float value) noexcept : m_type(Type::Float) { m_data.d = static_cast<double>(value); }

        /** @brief Constructs a floating-point JSON value. */
        Json(double value) noexcept : m_type(Type::Float) { m_data.d = value; }

        /** @brief Constructs a string JSON value from a C-string. */
        Json(const char* value);

        /** @brief Constructs a string JSON value. */
        Json(const std::string& value);

        /** @brief Constructs a string JSON value by moving. */
        Json(std::string&& value);

        /** @brief Constructs an array JSON value. */
        Json(const ArrayType& value);

        /** @brief Constructs an array JSON value by moving. */
        Json(ArrayType&& value);

        /** @brief Constructs an object JSON value. */
        Json(const ObjectType& value);

        /** @brief Constructs an object JSON value by moving. */
        Json(ObjectType&& value);

        /** @brief Constructs an array JSON value from a typed vector. */
        template<typename T, std::enable_if_t<!std::is_same_v<T, Json>, int> = 0>
        Json(const std::vector<T>& values) : m_type(Type::Array)
        {
            m_data.arr = new ArrayType();
            m_data.arr->reserve(values.size());
            for (const auto& v : values)
                m_data.arr->emplace_back(v);
        }

        Json(const Json& other);
        Json(Json&& other) noexcept;
        Json& operator=(const Json& other);
        Json& operator=(Json&& other) noexcept;
        ~Json();

        /** @brief Creates an empty JSON object. */
        static Json Object();

        /** @brief Creates a JSON object initialized with key-value pairs. */
        static Json Object(std::initializer_list<std::pair<const std::string, Json>> fields);

        /** @brief Creates an empty JSON array. */
        static Json Array();

        /** @brief Creates a JSON array initialized with elements. */
        static Json Array(std::initializer_list<Json> items);

        /**
         * @brief Loads and parses a JSON document from disk.
         * @param path File path to the JSON file.
         * @return True on success, false on I/O or parse failure.
         */
        bool LoadFromFile(const std::string& path);

        /**
         * @brief Parses a JSON document from an in-memory string.
         * @param jsonText JSON text to parse.
         * @return True on success, false on parse failure.
         */
        bool Parse(const std::string& jsonText);

        /**
         * @brief Serializes and writes this JSON value to disk.
         * @param path Destination file path.
         * @param indent Indentation spaces (-1 for compact output).
         * @return True on success, false on I/O failure.
         */
        bool SaveToFile(const std::string& path, int indent = 4) const;

        /**
         * @brief Serializes this JSON value to a string.
         * @param indent Indentation spaces (-1 for compact output).
         * @return JSON string representation.
         */
        std::string Dump(int indent = -1) const;

        /** @brief Resets this JSON value to null and frees owned storage. */
        void Clear();

        /** @brief Releases owned storage and resets to null (alias for Clear). */
        void Destroy() { Clear(); }

        /** @brief Returns the stored JSON value type. */
        Type GetType() const noexcept { return m_type; }

        bool IsNull() const noexcept { return m_type == Type::Null; }
        bool IsBool() const noexcept { return m_type == Type::Bool; }
        bool IsInt() const noexcept { return m_type == Type::Int || m_type == Type::UInt; }
        bool IsFloat() const noexcept { return m_type == Type::Float; }
        bool IsNumber() const noexcept { return IsInt() || IsFloat(); }
        bool IsString() const noexcept { return m_type == Type::String; }
        bool IsArray() const noexcept { return m_type == Type::Array; }
        bool IsObject() const noexcept { return m_type == Type::Object; }

        /** @brief Checks whether this value is an object containing the specified key. */
        bool Contains(const std::string& key) const;

        /** @brief Returns the element/member count for arrays/objects, 0 for null, 1 for scalars. */
        size_t Size() const;

        /** @brief Returns true if this value is null or an empty array/object. */
        bool Empty() const;

        /** @brief Removes a key from an object. Returns true if the key existed. */
        bool Erase(const std::string& key);

        /** @brief Appends a value to an array (converts null to array). */
        void PushBack(const Json& value);

        /** @brief Appends a value to an array by moving (converts null to array). */
        void PushBack(Json&& value);

        /** @brief Accesses or inserts an object member by key (converts null to object). */
        Json& operator[](const std::string& key);

        /** @brief Accesses an object member by key, returning a null Json if missing. */
        const Json& operator[](const std::string& key) const;

        /** @brief Accesses or inserts an object member by C-string key. */
        Json& operator[](const char* key) { return (*this)[std::string(key ? key : "")]; }

        /** @brief Accesses an object member by C-string key, returning a null Json if missing. */
        const Json& operator[](const char* key) const { return (*this)[std::string(key ? key : "")]; }

        /** @brief Accesses an array element by index. */
        template<typename IntT, std::enable_if_t<std::is_integral_v<IntT> && !std::is_same_v<IntT, bool>, int> = 0>
        Json& operator[](IntT index)
        {
            return atIndex(static_cast<size_t>(index));
        }

        /** @brief Accesses an array element by index, returning a null Json if out of bounds. */
        template<typename IntT, std::enable_if_t<std::is_integral_v<IntT> && !std::is_same_v<IntT, bool>, int> = 0>
        const Json& operator[](IntT index) const
        {
            return atIndexConst(static_cast<size_t>(index));
        }

        /** @brief Returns the underlying array, or an empty array if not an array. */
        const ArrayType& AsArray() const;

        /** @brief Returns a mutable reference to the underlying array (converts null to array). */
        ArrayType& AsArray();

        /** @brief Returns the underlying object map, or an empty map if not an object. */
        const ObjectType& AsObject() const;

        /** @brief Returns a mutable reference to the underlying object map (converts null to object). */
        ObjectType& AsObject();

        bool AsBool(bool defaultValue = false) const;
        int AsInt(int defaultValue = 0) const;
        int64_t AsInt64(int64_t defaultValue = 0) const;
        uint64_t AsUInt64(uint64_t defaultValue = 0) const;
        float AsFloat(float defaultValue = 0.0f) const;
        double AsDouble(double defaultValue = 0.0) const;
        const std::string& AsString() const;

        /** @brief Extracts the value converted to type T. */
        template<typename T>
        T Get() const
        {
            if constexpr (std::is_same_v<T, bool>)
            {
                return AsBool();
            }
            else if constexpr (std::is_same_v<T, std::string>)
            {
                return AsString();
            }
            else if constexpr (std::is_floating_point_v<T>)
            {
                return static_cast<T>(AsDouble());
            }
            else if constexpr (std::is_integral_v<T>)
            {
                if constexpr (std::is_unsigned_v<T>)
                    return static_cast<T>(AsUInt64());
                else
                    return static_cast<T>(AsInt64());
            }
            else if constexpr (is_std_vector<T>::value)
            {
                using ElemT = typename T::value_type;
                T result;
                const ArrayType& arr = AsArray();
                result.reserve(arr.size());
                for (const auto& item : arr)
                    result.push_back(item.Get<ElemT>());
                return result;
            }
            else
            {
                static_assert(always_false<T>::value, "Unsupported type for Nova::Json::Get<T>()");
            }
        }

        /** @brief Looks up a key in an object, returning defaultValue if missing or incompatible. */
        template<typename T>
        T Value(const std::string& key, const T& defaultValue) const
        {
            if (!IsObject() || !Contains(key))
                return defaultValue;

            const Json& entry = (*this)[key];
            if constexpr (std::is_same_v<T, bool>)
            {
                return entry.IsBool() ? entry.AsBool() : defaultValue;
            }
            else if constexpr (std::is_same_v<T, std::string>)
            {
                return entry.IsString() ? entry.AsString() : defaultValue;
            }
            else if constexpr (std::is_arithmetic_v<T>)
            {
                return entry.IsNumber() ? entry.Get<T>() : defaultValue;
            }
            else if constexpr (is_std_vector<T>::value)
            {
                return entry.IsArray() ? entry.Get<T>() : defaultValue;
            }
            else
            {
                return defaultValue;
            }
        }

        /** @brief Looks up a string key in an object with a C-string default value. */
        std::string Value(const std::string& key, const char* defaultValue) const
        {
            return Value<std::string>(key, std::string(defaultValue ? defaultValue : ""));
        }

        /** @brief Range-based iteration over array elements. */
        ArrayType::const_iterator begin() const { return AsArray().begin(); }
        ArrayType::const_iterator end() const { return AsArray().end(); }
        ArrayType::iterator begin() { return AsArray().begin(); }
        ArrayType::iterator end() { return AsArray().end(); }

        bool operator==(const Json& other) const;
        bool operator!=(const Json& other) const { return !(*this == other); }

    private:
        template<typename T>
        struct always_false : std::false_type {};

        template<typename T>
        struct is_std_vector : std::false_type {};

        template<typename T, typename Alloc>
        struct is_std_vector<std::vector<T, Alloc>> : std::true_type {};

        Json& atIndex(size_t index);
        const Json& atIndexConst(size_t index) const;

        void copyFrom(const Json& other);
        void moveFrom(Json&& other) noexcept;

        Type m_type = Type::Null;

        union Storage
        {
            bool         b;
            int64_t      i;
            uint64_t     u;
            double       d;
            std::string* s;
            ArrayType*   arr;
            ObjectType*  obj;

            Storage() noexcept : u(0) {}
        } m_data;
    };
}
