#pragma once

#include <cctype>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

namespace s950::headless
{
    /// Minimal zero-dependency JSON value & recursive-descent parser for program/MIDI specs.
    struct Json
    {
        enum class Type { Null, Bool, Number, String, Array, Object };

        Type                        type = Type::Null;
        bool                        b    = false;
        double                      num  = 0.0;
        std::string                 str;
        std::vector<Json>           arr;
        std::map<std::string, Json> obj;

        bool isObject() const { return type == Type::Object; }
        bool isArray()  const { return type == Type::Array; }
        bool isString() const { return type == Type::String; }
        bool isNumber() const { return type == Type::Number; }
        bool isBool()   const { return type == Type::Bool; }

        bool has (const std::string& key) const
        {
            return type == Type::Object && obj.find (key) != obj.end();
        }

        const Json* get (const std::string& key) const
        {
            if (type != Type::Object) return nullptr;
            auto it = obj.find (key);
            return it == obj.end() ? nullptr : &it->second;
        }

        double getNumber (const std::string& key, double fallback) const
        {
            const Json* v = get (key);
            return (v != nullptr && v->isNumber()) ? v->num : fallback;
        }

        int getInt (const std::string& key, int fallback) const
        {
            const Json* v = get (key);
            return (v != nullptr && v->isNumber()) ? static_cast<int> (v->num) : fallback;
        }

        bool getBool (const std::string& key, bool fallback) const
        {
            const Json* v = get (key);
            return (v != nullptr && v->isBool()) ? v->b : fallback;
        }

        std::string getString (const std::string& key, const std::string& fallback = "") const
        {
            const Json* v = get (key);
            return (v != nullptr && v->isString()) ? v->str : fallback;
        }
    };

    class JsonParser
    {
    public:
        explicit JsonParser (const std::string& src) : s (src) {}

        bool parse (Json& out, std::string& error)
        {
            skipWs();
            if (! parseValue (out, error))
                return false;
            skipWs();
            if (p != s.size())
            {
                error = "Trailing characters after JSON root at offset " + std::to_string (p);
                return false;
            }
            return true;
        }

    private:
        const std::string& s;
        size_t             p = 0;

        void skipWs()
        {
            while (p < s.size() && std::isspace (static_cast<unsigned char> (s[p])))
                ++p;
        }

        bool parseValue (Json& out, std::string& error)
        {
            skipWs();
            if (p >= s.size()) { error = "Unexpected end of JSON"; return false; }

            const char c = s[p];
            if (c == '{') return parseObject (out, error);
            if (c == '[') return parseArray (out, error);
            if (c == '"') return parseString (out, error);
            if (c == 't' && s.compare (p, 4, "true") == 0)  { p += 4; out.type = Json::Type::Bool; out.b = true; return true; }
            if (c == 'f' && s.compare (p, 5, "false") == 0) { p += 5; out.type = Json::Type::Bool; out.b = false; return true; }
            if (c == 'n' && s.compare (p, 4, "null") == 0)  { p += 4; out.type = Json::Type::Null; return true; }
            if (c == '-' || std::isdigit (static_cast<unsigned char> (c))) return parseNumber (out, error);

            error = std::string ("Unexpected JSON token '") + c + "' at offset " + std::to_string (p);
            return false;
        }

        bool parseObject (Json& out, std::string& error)
        {
            out = Json {};
            out.type = Json::Type::Object;
            ++p; // '{'
            skipWs();
            if (p < s.size() && s[p] == '}') { ++p; return true; }

            while (p < s.size())
            {
                Json key;
                if (! parseString (key, error)) return false;
                skipWs();
                if (p >= s.size() || s[p] != ':') { error = "Expected ':' in JSON object"; return false; }
                ++p;
                Json val;
                if (! parseValue (val, error)) return false;
                out.obj[key.str] = std::move (val);
                skipWs();
                if (p < s.size() && s[p] == ',') { ++p; skipWs(); continue; }
                if (p < s.size() && s[p] == '}') { ++p; return true; }
                error = "Expected ',' or '}' in JSON object";
                return false;
            }
            error = "Unterminated JSON object";
            return false;
        }

        bool parseArray (Json& out, std::string& error)
        {
            out = Json {};
            out.type = Json::Type::Array;
            ++p; // '['
            skipWs();
            if (p < s.size() && s[p] == ']') { ++p; return true; }

            while (p < s.size())
            {
                Json elem;
                if (! parseValue (elem, error)) return false;
                out.arr.push_back (std::move (elem));
                skipWs();
                if (p < s.size() && s[p] == ',') { ++p; skipWs(); continue; }
                if (p < s.size() && s[p] == ']') { ++p; return true; }
                error = "Expected ',' or ']' in JSON array";
                return false;
            }
            error = "Unterminated JSON array";
            return false;
        }

        bool parseString (Json& out, std::string& error)
        {
            out = Json {};
            out.type = Json::Type::String;
            if (p >= s.size() || s[p] != '"') { error = "Expected '\"'"; return false; }
            ++p;
            while (p < s.size())
            {
                const char c = s[p++];
                if (c == '"') return true;
                if (c == '\\')
                {
                    if (p >= s.size()) { error = "Unterminated escape in JSON string"; return false; }
                    const char e = s[p++];
                    switch (e)
                    {
                        case '"':  out.str.push_back ('"');  break;
                        case '\\': out.str.push_back ('\\'); break;
                        case '/':  out.str.push_back ('/');  break;
                        case 'n':  out.str.push_back ('\n'); break;
                        case 'r':  out.str.push_back ('\r'); break;
                        case 't':  out.str.push_back ('\t'); break;
                        default:   out.str.push_back (e);    break;
                    }
                }
                else
                {
                    out.str.push_back (c);
                }
            }
            error = "Unterminated JSON string";
            return false;
        }

        bool parseNumber (Json& out, std::string& error)
        {
            out = Json {};
            out.type = Json::Type::Number;
            const char* start = s.c_str() + p;
            char* end = nullptr;
            out.num = std::strtod (start, &end);
            if (end == start)
            {
                error = "Invalid JSON number at offset " + std::to_string (p);
                return false;
            }
            p = static_cast<size_t> (end - s.c_str());
            return true;
        }
    };

    inline bool parseJson (const std::string& text, Json& out, std::string& error)
    {
        JsonParser parser (text);
        return parser.parse (out, error);
    }
}
