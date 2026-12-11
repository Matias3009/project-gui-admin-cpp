// json.cpp -- recursive-descent JSON parser and writer.
#include "core/json.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace pgui {

namespace {

const std::string kEmptyString;
const Json::Array kEmptyArray;
const Json::Object kEmptyObject;
const Json kNull;

class Parser {
public:
    explicit Parser(std::string_view t) : t_(t) {}

    std::optional<Json> run(std::string* error)
    {
        try {
            skip_ws();
            Json v = value(0);
            skip_ws();
            if (i_ != t_.size()) fail("trailing characters");
            return v;
        } catch (const std::string& e) {
            if (error) *error = e;
            return std::nullopt;
        }
    }

private:
    [[noreturn]] void fail(const std::string& what)
    {
        throw what + " at offset " + std::to_string(i_);
    }

    void skip_ws()
    {
        while (i_ < t_.size() && (t_[i_] == ' ' || t_[i_] == '\t' || t_[i_] == '\n' || t_[i_] == '\r'))
            ++i_;
    }

    char peek() { return i_ < t_.size() ? t_[i_] : '\0'; }

    void expect(char c)
    {
        if (peek() != c) fail(std::string("expected '") + c + "'");
        ++i_;
    }

    bool literal(std::string_view word)
    {
        if (t_.substr(i_, word.size()) != word) return false;
        i_ += word.size();
        return true;
    }

    Json value(int depth)
    {
        if (depth > 200) fail("nesting too deep");
        char c = peek();
        if (c == '{') return object(depth);
        if (c == '[') return array(depth);
        if (c == '"') return Json(string());
        if (literal("true")) return Json(true);
        if (literal("false")) return Json(false);
        if (literal("null")) return Json();
        if (c == '-' || (c >= '0' && c <= '9')) return number();
        fail("unexpected character");
    }

    Json object(int depth)
    {
        expect('{');
        Json::Object obj;
        skip_ws();
        if (peek() == '}') {
            ++i_;
            return Json(std::move(obj));
        }
        for (;;) {
            skip_ws();
            std::string key = string();
            skip_ws();
            expect(':');
            skip_ws();
            obj[key] = value(depth + 1);
            skip_ws();
            if (peek() == ',') {
                ++i_;
                continue;
            }
            expect('}');
            return Json(std::move(obj));
        }
    }

    Json array(int depth)
    {
        expect('[');
        Json::Array arr;
        skip_ws();
        if (peek() == ']') {
            ++i_;
            return Json(std::move(arr));
        }
        for (;;) {
            skip_ws();
            arr.push_back(value(depth + 1));
            skip_ws();
            if (peek() == ',') {
                ++i_;
                continue;
            }
            expect(']');
            return Json(std::move(arr));
        }
    }

    static void append_utf8(std::string& out, unsigned cp)
    {
        if (cp < 0x80) {
            out += static_cast<char>(cp);
        } else if (cp < 0x800) {
            out += static_cast<char>(0xC0 | (cp >> 6));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            out += static_cast<char>(0xE0 | (cp >> 12));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        } else {
            out += static_cast<char>(0xF0 | (cp >> 18));
            out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        }
    }

    unsigned hex4()
    {
        if (i_ + 4 > t_.size()) fail("short \\u escape");
        unsigned v = 0;
        for (int k = 0; k < 4; ++k) {
            char c = t_[i_++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= static_cast<unsigned>(c - '0');
            else if (c >= 'a' && c <= 'f') v |= static_cast<unsigned>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= static_cast<unsigned>(c - 'A' + 10);
            else fail("bad \\u escape");
        }
        return v;
    }

    std::string string()
    {
        expect('"');
        std::string out;
        for (;;) {
            if (i_ >= t_.size()) fail("unterminated string");
            char c = t_[i_++];
            if (c == '"') return out;
            if (c != '\\') {
                out += c;
                continue;
            }
            if (i_ >= t_.size()) fail("unterminated escape");
            char e = t_[i_++];
            switch (e) {
            case '"': out += '"'; break;
            case '\\': out += '\\'; break;
            case '/': out += '/'; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'n': out += '\n'; break;
            case 'r': out += '\r'; break;
            case 't': out += '\t'; break;
            case 'u': {
                unsigned cp = hex4();
                if (cp >= 0xD800 && cp < 0xDC00 && t_.substr(i_, 2) == "\\u") {
                    i_ += 2;
                    unsigned lo = hex4();
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                }
                append_utf8(out, cp);
                break;
            }
            default: fail("bad escape");
            }
        }
    }

    Json number()
    {
        std::size_t start = i_;
        if (peek() == '-') ++i_;
        while (i_ < t_.size() && ((t_[i_] >= '0' && t_[i_] <= '9') || t_[i_] == '.' || t_[i_] == 'e' ||
                                  t_[i_] == 'E' || t_[i_] == '+' || t_[i_] == '-'))
            ++i_;
        std::string s(t_.substr(start, i_ - start));
        char* end = nullptr;
        double d = std::strtod(s.c_str(), &end);
        if (end != s.c_str() + s.size()) fail("bad number");
        return Json(d);
    }

    std::string_view t_;
    std::size_t i_ = 0;
};

void dump_to(const Json& v, std::string& out)
{
    switch (v.type()) {
    case Json::Type::Null: out += "null"; break;
    case Json::Type::Bool: out += v.as_bool() ? "true" : "false"; break;
    case Json::Type::Number: {
        double d = v.as_number();
        if (std::isfinite(d) && d == std::floor(d) && std::fabs(d) < 9e15) {
            out += std::to_string(static_cast<long long>(d));
        } else {
            char buf[32];
            std::snprintf(buf, sizeof buf, "%.17g", std::isfinite(d) ? d : 0.0);
            out += buf;
        }
        break;
    }
    case Json::Type::String: out += json_quote(v.as_string()); break;
    case Json::Type::Array: {
        out += '[';
        bool first = true;
        for (const auto& e : v.items()) {
            if (!first) out += ',';
            first = false;
            dump_to(e, out);
        }
        out += ']';
        break;
    }
    case Json::Type::Object: {
        out += '{';
        bool first = true;
        for (const auto& [k, e] : v.members()) {
            if (!first) out += ',';
            first = false;
            out += json_quote(k);
            out += ':';
            dump_to(e, out);
        }
        out += '}';
        break;
    }
    }
}

} // namespace

std::optional<Json> Json::parse(std::string_view text, std::string* error)
{
    return Parser(text).run(error);
}

std::string Json::dump() const
{
    std::string out;
    dump_to(*this, out);
    return out;
}

const std::string& Json::as_string() const { return type_ == Type::String ? str_ : kEmptyString; }
const Json::Array& Json::items() const { return arr_ ? *arr_ : kEmptyArray; }
const Json::Object& Json::members() const { return obj_ ? *obj_ : kEmptyObject; }

const Json& Json::operator[](const std::string& key) const
{
    if (!obj_) return kNull;
    auto it = obj_->find(key);
    return it == obj_->end() ? kNull : it->second;
}

Json& Json::set(const std::string& key, Json value)
{
    if (type_ != Type::Object || !obj_) {
        type_ = Type::Object;
        obj_ = std::make_shared<Object>();
    } else if (obj_.use_count() > 1) {
        obj_ = std::make_shared<Object>(*obj_);
    }
    return (*obj_)[key] = std::move(value);
}

void Json::push(Json value)
{
    if (type_ != Type::Array || !arr_) {
        type_ = Type::Array;
        arr_ = std::make_shared<Array>();
    } else if (arr_.use_count() > 1) {
        arr_ = std::make_shared<Array>(*arr_);
    }
    arr_->push_back(std::move(value));
}

std::string json_quote(std::string_view s)
{
    std::string out = "\"";
    for (char c : s) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (static_cast<unsigned char>(c) < 0x20) {
                char buf[8];
                std::snprintf(buf, sizeof buf, "\\u%04x", static_cast<unsigned>(static_cast<unsigned char>(c)));
                out += buf;
            } else {
                out += c;
            }
        }
    }
    return out + "\"";
}

} // namespace pgui
