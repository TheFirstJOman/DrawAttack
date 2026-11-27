#ifndef DRAWATTACK_ROOMJSON_HPP
#define DRAWATTACK_ROOMJSON_HPP

#include <cctype>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

namespace DrawAttack {

namespace roomhub_detail {

inline void appendUtf8(std::string& out, unsigned int cp)
{
    if (cp <= 0x7f) out.push_back(static_cast<char>(cp));
    else if (cp <= 0x7ff) {
        out.push_back(static_cast<char>(0xc0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3f)));
    } else if (cp <= 0xffff) {
        out.push_back(static_cast<char>(0xe0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3f)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3f)));
    } else if (cp <= 0x10ffff) {
        out.push_back(static_cast<char>(0xf0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3f)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3f)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3f)));
    }
}

inline int hexValue(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

inline bool readJsonString(const std::string& source, std::size_t& pos, std::string& value)
{
    value.clear();
    if (pos >= source.size() || source[pos] != '"') return false;
    ++pos;
    while (pos < source.size()) {
        const char c = source[pos++];
        if (c == '"') return true;
        if (c != '\\') {
            value.push_back(c);
            continue;
        }
        if (pos >= source.size()) return false;
        const char escaped = source[pos++];
        switch (escaped) {
            case '"': value.push_back('"'); break;
            case '\\': value.push_back('\\'); break;
            case '/': value.push_back('/'); break;
            case 'b': value.push_back('\b'); break;
            case 'f': value.push_back('\f'); break;
            case 'n': value.push_back('\n'); break;
            case 'r': value.push_back('\r'); break;
            case 't': value.push_back('\t'); break;
            case 'u': {
                if (pos + 4 > source.size()) return false;
                unsigned int cp = 0;
                for (unsigned int i = 0; i < 4; ++i) {
                    const int digit = hexValue(source[pos++]);
                    if (digit < 0) return false;
                    cp = (cp << 4) | static_cast<unsigned int>(digit);
                }
                if (cp >= 0xd800 && cp <= 0xdbff && pos + 6 <= source.size() &&
                    source[pos] == '\\' && source[pos + 1] == 'u') {
                    std::size_t pairPos = pos + 2;
                    unsigned int low = 0;
                    bool valid = true;
                    for (unsigned int i = 0; i < 4; ++i) {
                        const int digit = hexValue(source[pairPos++]);
                        if (digit < 0) { valid = false; break; }
                        low = (low << 4) | static_cast<unsigned int>(digit);
                    }
                    if (valid && low >= 0xdc00 && low <= 0xdfff) {
                        cp = 0x10000 + ((cp - 0xd800) << 10) + (low - 0xdc00);
                        pos = pairPos;
                    }
                }
                appendUtf8(value, cp);
                break;
            }
            default: return false;
        }
    }
    return false;
}

inline std::size_t keyValueStart(const std::string& object, const std::string& key)
{
    const std::string needle = "\"" + key + "\"";
    std::size_t pos = object.find(needle);
    if (pos == std::string::npos) return pos;
    pos = object.find(':', pos + needle.size());
    if (pos == std::string::npos) return pos;
    ++pos;
    while (pos < object.size() && std::isspace(static_cast<unsigned char>(object[pos]))) ++pos;
    return pos;
}

inline bool stringField(const std::string& object, const std::string& key, std::string& value)
{
    std::size_t pos = keyValueStart(object, key);
    return pos != std::string::npos && readJsonString(object, pos, value);
}

inline unsigned int numberField(const std::string& object, const std::string& key, unsigned int fallback)
{
    std::size_t pos = keyValueStart(object, key);
    if (pos == std::string::npos || pos >= object.size() || !std::isdigit(static_cast<unsigned char>(object[pos])))
        return fallback;
    return static_cast<unsigned int>(std::strtoul(object.c_str() + pos, NULL, 10));
}

inline bool boolField(const std::string& object, const std::string& key, bool fallback)
{
    const std::size_t pos = keyValueStart(object, key);
    if (pos == std::string::npos) return fallback;
    if (object.compare(pos, 4, "true") == 0) return true;
    if (object.compare(pos, 5, "false") == 0) return false;
    return fallback;
}

inline std::vector<std::string> objectArrayField(const std::string& json, const std::string& key)
{
    std::vector<std::string> objects;
    const std::string needle = "\"" + key + "\"";
    std::size_t pos = json.find(needle);
    if (pos == std::string::npos) return objects;
    pos = json.find('[', pos + needle.size());
    if (pos == std::string::npos) return objects;
    ++pos;
    while (pos < json.size()) {
        while (pos < json.size() && (std::isspace(static_cast<unsigned char>(json[pos])) || json[pos] == ',')) ++pos;
        if (pos >= json.size() || json[pos] == ']') break;
        if (json[pos] != '{') return std::vector<std::string>();
        const std::size_t start = pos;
        unsigned int depth = 0;
        bool inString = false;
        bool escaped = false;
        for (; pos < json.size(); ++pos) {
            const char c = json[pos];
            if (inString) {
                if (escaped) escaped = false;
                else if (c == '\\') escaped = true;
                else if (c == '"') inString = false;
                continue;
            }
            if (c == '"') inString = true;
            else if (c == '{') ++depth;
            else if (c == '}') {
                if (depth == 0) return std::vector<std::string>();
                --depth;
                if (depth == 0) {
                    ++pos;
                    objects.push_back(json.substr(start, pos - start));
                    break;
                }
            }
        }
        if (depth != 0) return std::vector<std::string>();
    }
    return objects;
}

inline std::string escapeJson(const std::string& value)
{
    std::ostringstream out;
    for (std::size_t i = 0; i < value.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(value[i]);
        switch (c) {
            case '"': out << "\\\""; break;
            case '\\': out << "\\\\"; break;
            case '\b': out << "\\b"; break;
            case '\f': out << "\\f"; break;
            case '\n': out << "\\n"; break;
            case '\r': out << "\\r"; break;
            case '\t': out << "\\t"; break;
            default:
                if (c < 0x20) out << ' ';
                else out << static_cast<char>(c);
        }
    }
    return out.str();
}

} // namespace roomhub_detail

} // namespace DrawAttack

#endif // DRAWATTACK_ROOMJSON_HPP
