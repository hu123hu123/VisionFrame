#pragma once

// =============================================================================
// FJson —— 零依赖 JSON 读写（工具程序集用，替代 Qt 的 QJson*，不引入任何 Qt 头）
//
// 设计目标：只覆盖工具参数序列化用到的子集，头部实现、无外部依赖：
//   FJsonObject o; o["x"] = 1.0; o["name"] = FString("abc");
//   o.contains("x"); o["x"].toDouble(def); o["x"].toInt(def); o["x"].toBool(def);
//   o["s"].toString(def).toStdString();
//   FJsonDocument(o).toJson(FJsonDocument::Compact).toStdString();
//   FJsonObject o = FJsonDocument::fromJson(FByteArray::fromStdString(json)).object();
//
// 兼容旧工具代码的写法（FByteArray / FString 提供与 QByteArray / QString 对应子集的方法，
// 包含 Base64 编解码与 Latin1 转换，供模板数据等二进制参数的 JSON 存取）。
// =============================================================================

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <string>
#include <vector>

// ---------------------------------------------------------------------------
// FByteArray：字节缓冲（Base64 / Latin1 转换）
// ---------------------------------------------------------------------------
class FByteArray
{
public:
    FByteArray() = default;
    FByteArray(const std::string& s) : m_data(s) {}
    FByteArray(const char* p, int n) : m_data(p ? p : "", p && n > 0 ? static_cast<size_t>(n) : 0) {}
    FByteArray(const char* p) : m_data(p ? p : "") {}

    static FByteArray fromStdString(const std::string& s) { return FByteArray(s); }
    std::string toStdString() const { return m_data; }
    const char* data() const { return m_data.data(); }
    int size() const { return static_cast<int>(m_data.size()); }
    bool isEmpty() const { return m_data.empty(); }

    FByteArray toLatin1() const { return *this; }
    FByteArray toBase64() const;
    static FByteArray fromBase64(const FByteArray& b64);

    operator std::string() const { return m_data; }
    std::string::iterator begin() { return m_data.begin(); }
    std::string::iterator end() { return m_data.end(); }
    std::string::const_iterator begin() const { return m_data.begin(); }
    std::string::const_iterator end() const { return m_data.end(); }
    std::string::const_iterator cbegin() const { return m_data.cbegin(); }
    std::string::const_iterator cend() const { return m_data.cend(); }

private:
    std::string m_data;
};

// ---------------------------------------------------------------------------
// FString：字符串（UTF-8 内部存储，兼容旧工具中 QString 的少量用法）
// ---------------------------------------------------------------------------
class FString
{
public:
    FString() = default;
    FString(const std::string& s) : m_s(s) {}
    FString(const char* s) : m_s(s ? s : "") {}
    FString(const FByteArray& b) : m_s(b.toStdString()) {}

    static FString fromStdString(const std::string& s) { return FString(s); }
    static FString fromLatin1(const FByteArray& b) { return FString(b.toStdString()); }
    static FString fromLatin1(const char* s) { return FString(s ? s : ""); }

    std::string toStdString() const { return m_s; }
    FByteArray toLatin1() const { return FByteArray(m_s); }
    FByteArray toUtf8() const { return FByteArray(m_s); }
    bool isEmpty() const { return m_s.empty(); }

    const std::string& str() const { return m_s; }
    operator std::string() const { return m_s; }
    bool operator==(const FString& o) const { return m_s == o.m_s; }
    bool operator!=(const FString& o) const { return m_s != o.m_s; }

private:
    std::string m_s;
};

inline FByteArray FByteArray::toBase64() const
{
    static const char tbl[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const unsigned char* d = reinterpret_cast<const unsigned char*>(m_data.data());
    const size_t n = m_data.size();
    std::string out;
    out.reserve(((n + 2) / 3) * 4);
    for (size_t i = 0; i < n; i += 3)
    {
        const unsigned a = d[i];
        const unsigned b = (i + 1 < n) ? d[i + 1] : 0;
        const unsigned c = (i + 2 < n) ? d[i + 2] : 0;
        const unsigned v = (a << 16) | (b << 8) | c;
        out.push_back(tbl[(v >> 18) & 0x3F]);
        out.push_back(tbl[(v >> 12) & 0x3F]);
        out.push_back((i + 1 < n) ? tbl[(v >> 6) & 0x3F] : '=');
        out.push_back((i + 2 < n) ? tbl[v & 0x3F] : '=');
    }
    return FByteArray(out);
}

inline FByteArray FByteArray::fromBase64(const FByteArray& b64)
{
    auto dec = [](char c) -> int {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '+') return 62;
        if (c == '/') return 63;
        return -1;
    };
    const std::string s = b64.toStdString();
    std::string out;
    out.reserve((s.size() / 4) * 3);
    int buf = 0, bits = 0;
    for (size_t i = 0; i < s.size(); ++i)
    {
        const char c = s[i];
        if (c == '=' || c == '\n' || c == '\r' || c == ' ' || c == '\t')
            continue;
        const int v = dec(c);
        if (v < 0)
            continue;
        buf = (buf << 6) | v;
        bits += 6;
        if (bits >= 8)
        {
            bits -= 8;
            out.push_back(static_cast<char>((buf >> bits) & 0xFF));
        }
    }
    return FByteArray(out);
}

// ---------------------------------------------------------------------------
// 内部工具：JSON 转义 / 解析
// ---------------------------------------------------------------------------
namespace fjson_detail {

inline void appendEscaped(std::string& out, const std::string& s)
{
    out.push_back('"');
    for (unsigned char c : s)
    {
        switch (c)
        {
        case '"':  out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20)
            {
                char buf[8];
                std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                out += buf;
            }
            else
            {
                out.push_back(static_cast<char>(c));
            }
            break;
        }
    }
    out.push_back('"');
}

inline std::string formatNumber(double v)
{
    if (!std::isfinite(v))
        return "0";
    // %.15g 足够保留 double 往返精度又不会带出 1e 科学计数法之外的噪声
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.15g", v);
    return buf;
}

inline void appendUtf8(std::string& out, unsigned cp)
{
    if (cp <= 0x7F)
        out.push_back(static_cast<char>(cp));
    else if (cp <= 0x7FF)
    {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
    else if (cp <= 0xFFFF)
    {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
    else
    {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

class Parser
{
public:
    explicit Parser(const std::string& s) : m_s(s) {}

    void skipWs()
    {
        while (m_i < m_s.size())
        {
            const char c = m_s[m_i];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r')
                ++m_i;
            else
                break;
        }
    }
    bool eof() { skipWs(); return m_i >= m_s.size(); }
    char peek() { skipWs(); return m_i < m_s.size() ? m_s[m_i] : '\0'; }
    bool consume(char c)
    {
        skipWs();
        if (m_i < m_s.size() && m_s[m_i] == c)
        {
            ++m_i;
            return true;
        }
        return false;
    }

    bool parseString(std::string& out)
    {
        if (!consume('"'))
            return false;
        out.clear();
        while (m_i < m_s.size())
        {
            const char c = m_s[m_i++];
            if (c == '"')
                return true;
            if (c != '\\')
            {
                out.push_back(c);
                continue;
            }
            if (m_i >= m_s.size())
                return false;
            const char e = m_s[m_i++];
            switch (e)
            {
            case '"':  out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/':  out.push_back('/'); break;
            case 'b':  out.push_back('\b'); break;
            case 'f':  out.push_back('\f'); break;
            case 'n':  out.push_back('\n'); break;
            case 'r':  out.push_back('\r'); break;
            case 't':  out.push_back('\t'); break;
            case 'u':
            {
                if (m_i + 4 > m_s.size())
                    return false;
                unsigned cp = 0;
                for (int k = 0; k < 4; ++k)
                {
                    const char h = m_s[m_i + k];
                    cp <<= 4;
                    if (h >= '0' && h <= '9') cp |= static_cast<unsigned>(h - '0');
                    else if (h >= 'a' && h <= 'f') cp |= static_cast<unsigned>(h - 'a' + 10);
                    else if (h >= 'A' && h <= 'F') cp |= static_cast<unsigned>(h - 'A' + 10);
                    else return false;
                }
                m_i += 4;
                // 代理对
                if (cp >= 0xD800 && cp <= 0xDBFF && m_i + 6 <= m_s.size()
                    && m_s[m_i] == '\\' && m_s[m_i + 1] == 'u')
                {
                    unsigned lo = 0;
                    bool ok = true;
                    for (int k = 0; k < 4; ++k)
                    {
                        const char h = m_s[m_i + 2 + k];
                        lo <<= 4;
                        if (h >= '0' && h <= '9') lo |= static_cast<unsigned>(h - '0');
                        else if (h >= 'a' && h <= 'f') lo |= static_cast<unsigned>(h - 'a' + 10);
                        else if (h >= 'A' && h <= 'F') lo |= static_cast<unsigned>(h - 'A' + 10);
                        else { ok = false; break; }
                    }
                    if (ok && lo >= 0xDC00 && lo <= 0xDFFF)
                    {
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                        m_i += 6;
                    }
                }
                appendUtf8(out, cp);
                break;
            }
            default:
                return false;
            }
        }
        return false;
    }

    bool parseNumber(double& out)
    {
        skipWs();
        const size_t start = m_i;
        if (m_i < m_s.size() && (m_s[m_i] == '-' || m_s[m_i] == '+'))
            ++m_i;
        bool digits = false;
        while (m_i < m_s.size() && std::isdigit(static_cast<unsigned char>(m_s[m_i])))
        {
            ++m_i;
            digits = true;
        }
        if (m_i < m_s.size() && m_s[m_i] == '.')
        {
            ++m_i;
            while (m_i < m_s.size() && std::isdigit(static_cast<unsigned char>(m_s[m_i])))
            {
                ++m_i;
                digits = true;
            }
        }
        if (digits && m_i < m_s.size() && (m_s[m_i] == 'e' || m_s[m_i] == 'E'))
        {
            ++m_i;
            if (m_i < m_s.size() && (m_s[m_i] == '-' || m_s[m_i] == '+'))
                ++m_i;
            while (m_i < m_s.size() && std::isdigit(static_cast<unsigned char>(m_s[m_i])))
                ++m_i;
        }
        if (!digits)
            return false;
        out = std::strtod(m_s.substr(start, m_i - start).c_str(), nullptr);
        return true;
    }

    std::string m_s;
    size_t m_i{ 0 };
};

} // namespace fjson_detail

class FJsonObject;

// ---------------------------------------------------------------------------
// FJsonValue
// ---------------------------------------------------------------------------
class FJsonValue
{
public:
    enum class Kind { Null, Bool, Number, String, Object, Array };

    FJsonValue() = default;
    FJsonValue(bool v) : m_kind(Kind::Bool), m_bool(v) {}
    FJsonValue(int v) : m_kind(Kind::Number), m_num(v) {}
    FJsonValue(double v) : m_kind(Kind::Number), m_num(v) {}
    FJsonValue(float v) : m_kind(Kind::Number), m_num(v) {}
    FJsonValue(const char* v) : m_kind(Kind::String), m_str(v ? v : "") {}
    FJsonValue(const std::string& v) : m_kind(Kind::String), m_str(v) {}
    FJsonValue(const FString& v) : m_kind(Kind::String), m_str(v.toStdString()) {}
    FJsonValue(const FJsonObject& v);
    FJsonValue(const std::vector<FJsonValue>& v) : m_kind(Kind::Array), m_arr(v) {}

    bool isNull() const { return m_kind == Kind::Null; }
    bool isBool() const { return m_kind == Kind::Bool; }
    bool isNumber() const { return m_kind == Kind::Number; }
    bool isString() const { return m_kind == Kind::String; }
    bool isObject() const { return m_kind == Kind::Object; }
    bool isArray() const { return m_kind == Kind::Array; }

    bool toBool(bool def = false) const
    {
        if (m_kind == Kind::Bool) return m_bool;
        if (m_kind == Kind::Number) return m_num != 0.0;
        return def;
    }
    int toInt(int def = 0) const
    {
        if (m_kind == Kind::Number) return static_cast<int>(std::llround(m_num));
        if (m_kind == Kind::Bool) return m_bool ? 1 : 0;
        return def;
    }
    double toDouble(double def = 0.0) const
    {
        if (m_kind == Kind::Number) return m_num;
        if (m_kind == Kind::Bool) return m_bool ? 1.0 : 0.0;
        return def;
    }
    FString toString(const FString& def = FString()) const
    {
        if (m_kind == Kind::String) return FString(m_str);
        if (m_kind == Kind::Number) return FString(fjson_detail::formatNumber(m_num));
        if (m_kind == Kind::Bool) return FString(m_bool ? "true" : "false");
        return def;
    }
    FJsonObject toObject() const;

    void dump(std::string& out) const;

    // 内部数据（供 FJsonObject/FJsonDocument 使用）
    const std::string& rawString() const { return m_str; }
    double rawNumber() const { return m_num; }
    bool rawBool() const { return m_bool; }
    const std::vector<FJsonValue>& rawArray() const { return m_arr; }

private:
    Kind                    m_kind{ Kind::Null };
    bool                    m_bool{ false };
    double                  m_num{ 0.0 };
    std::string             m_str;
    std::vector<FJsonValue> m_arr;
    // object 成员保存在 FJsonObject；这里用指针间接持有以打破循环定义
    std::shared_ptr<std::map<std::string, FJsonValue>> m_obj;

    friend class FJsonObject;
    friend class FJsonDocument;
    friend struct FJsonParserBridge;
};

// ---------------------------------------------------------------------------
// FJsonObject
// ---------------------------------------------------------------------------
class FJsonObject
{
public:
    FJsonObject() = default;
    explicit FJsonObject(const std::map<std::string, FJsonValue>& m) : m_members(m) {}

    FJsonValue& operator[](const std::string& key) { return m_members[key]; }
    FJsonValue operator[](const std::string& key) const
    {
        const auto it = m_members.find(key);
        return it == m_members.end() ? FJsonValue() : it->second;
    }
    FJsonValue value(const std::string& key) const { return (*this)[key]; }
    bool contains(const std::string& key) const { return m_members.find(key) != m_members.end(); }
    bool isEmpty() const { return m_members.empty(); }
    void remove(const std::string& key) { m_members.erase(key); }
    std::vector<std::string> keys() const
    {
        std::vector<std::string> ks;
        ks.reserve(m_members.size());
        for (const auto& kv : m_members)
            ks.push_back(kv.first);
        return ks;
    }
    const std::map<std::string, FJsonValue>& members() const { return m_members; }

private:
    std::map<std::string, FJsonValue> m_members;
};

inline FJsonValue::FJsonValue(const FJsonObject& v) : m_kind(Kind::Object)
{
    m_obj = std::make_shared<std::map<std::string, FJsonValue>>(v.members());
}

inline FJsonObject FJsonValue::toObject() const
{
    if (m_kind == Kind::Object && m_obj)
        return FJsonObject(*m_obj);
    return FJsonObject();
}

inline void FJsonValue::dump(std::string& out) const
{
    switch (m_kind)
    {
    case Kind::Null:   out += "null"; break;
    case Kind::Bool:   out += (m_bool ? "true" : "false"); break;
    case Kind::Number: out += fjson_detail::formatNumber(m_num); break;
    case Kind::String: fjson_detail::appendEscaped(out, m_str); break;
    case Kind::Array:
    {
        out.push_back('[');
        for (size_t i = 0; i < m_arr.size(); ++i)
        {
            if (i) out.push_back(',');
            m_arr[i].dump(out);
        }
        out.push_back(']');
        break;
    }
    case Kind::Object:
    {
        out.push_back('{');
        bool first = true;
        if (m_obj)
        {
            for (const auto& kv : *m_obj)
            {
                if (!first) out.push_back(',');
                first = false;
                fjson_detail::appendEscaped(out, kv.first);
                out.push_back(':');
                kv.second.dump(out);
            }
        }
        out.push_back('}');
        break;
    }
    }
}

// ---------------------------------------------------------------------------
// FJsonDocument
// ---------------------------------------------------------------------------
class FJsonDocument
{
public:
    enum JsonFormat { Indented = 0, Compact = 1 };

    FJsonDocument() = default;
    explicit FJsonDocument(const FJsonObject& o) : m_root(FJsonValue(o)) {}

    FString toJson(JsonFormat = Compact) const
    {
        std::string out;
        m_root.dump(out);
        return FString(out);
    }

    FJsonObject object() const { return m_root.toObject(); }
    bool isNull() const { return m_root.isNull(); }

    static FJsonDocument fromJson(const FByteArray& data)
    {
        FJsonDocument doc;
        const std::string s = data.toStdString();
        fjson_detail::Parser p(s);
        if (p.peek() != '{')
            return doc; // 仅支持对象根；非法输入按空对象处理（与旧行为一致）
        FJsonObject obj;
        if (parseObject(p, obj))
            doc.m_root = FJsonValue(obj);
        return doc;
    }

private:
    static bool parseObject(fjson_detail::Parser& p, FJsonObject& obj)
    {
        if (!p.consume('{'))
            return false;
        if (p.consume('}'))
            return true;
        while (true)
        {
            std::string key;
            if (!p.parseString(key))
                return false;
            if (!p.consume(':'))
                return false;
            FJsonValue val;
            if (!parseValue(p, val))
                return false;
            obj[key] = val;
            if (p.consume(','))
                continue;
            return p.consume('}');
        }
    }
    static bool parseValue(fjson_detail::Parser& p, FJsonValue& out)
    {
        const char c = p.peek();
        if (c == '"')
        {
            std::string s;
            if (!p.parseString(s))
                return false;
            out = FJsonValue(s);
            return true;
        }
        if (c == '{')
        {
            FJsonObject o;
            if (!parseObject(p, o))
                return false;
            out = FJsonValue(o);
            return true;
        }
        if (c == '[')
        {
            if (!p.consume('['))
                return false;
            std::vector<FJsonValue> arr;
            if (p.consume(']'))
            {
                out = FJsonValue(arr);
                return true;
            }
            while (true)
            {
                FJsonValue v;
                if (!parseValue(p, v))
                    return false;
                arr.push_back(v);
                if (p.consume(','))
                    continue;
                if (!p.consume(']'))
                    return false;
                break;
            }
            out = FJsonValue(arr);
            return true;
        }
        if (c == 't' && p.m_s.compare(p.m_i, 4, "true") == 0) { p.m_i += 4; out = FJsonValue(true); return true; }
        if (c == 'f' && p.m_s.compare(p.m_i, 5, "false") == 0) { p.m_i += 5; out = FJsonValue(false); return true; }
        if (c == 'n' && p.m_s.compare(p.m_i, 4, "null") == 0) { p.m_i += 4; out = FJsonValue(); return true; }
        double n = 0;
        if (p.parseNumber(n))
        {
            out = FJsonValue(n);
            return true;
        }
        return false;
    }

    FJsonValue m_root;
};
