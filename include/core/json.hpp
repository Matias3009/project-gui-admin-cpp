// json.hpp -- a small JSON value, parser and writer.
//
// Enough for compile_commands.json and the call-graph cache
// (.pgui/analysis/callgraph.json); not a general-purpose library. Numbers
// are kept as double (integers up to 2^53 are exact, plenty for mtimes and
// sizes); objects are std::map (keys sorted on output).
#pragma once

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace pgui {

// One JSON value of any type.
class Json {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };
    using Array = std::vector<Json>;
    using Object = std::map<std::string, Json>;

    Json() = default;
    Json(std::nullptr_t) {}
    Json(bool b) : type_(Type::Bool), bool_(b) {}
    Json(double d) : type_(Type::Number), num_(d) {}
    Json(int i) : type_(Type::Number), num_(i) {}
    Json(long long i) : type_(Type::Number), num_(static_cast<double>(i)) {}
    Json(const char* s) : type_(Type::String), str_(s) {}
    Json(std::string s) : type_(Type::String), str_(std::move(s)) {}
    Json(Array a) : type_(Type::Array), arr_(std::make_shared<Array>(std::move(a))) {}
    Json(Object o) : type_(Type::Object), obj_(std::make_shared<Object>(std::move(o))) {}

    // (std::string_view text)
    // parses TEXT; nullopt on a syntax error (ERROR, when given, says where)
    static std::optional<Json> parse(std::string_view text, std::string* error = nullptr);

    // compact JSON text (no spaces)
    std::string dump() const;

    Type type() const { return type_; }
    bool is_null() const { return type_ == Type::Null; }
    bool is_string() const { return type_ == Type::String; }
    bool is_number() const { return type_ == Type::Number; }
    bool is_array() const { return type_ == Type::Array; }
    bool is_object() const { return type_ == Type::Object; }

    // the value, or a default when the type differs
    bool as_bool(bool def = false) const { return type_ == Type::Bool ? bool_ : def; }
    double as_number(double def = 0) const { return type_ == Type::Number ? num_ : def; }
    long long as_int(long long def = 0) const
    {
        return type_ == Type::Number ? static_cast<long long>(num_) : def;
    }
    const std::string& as_string() const;

    // the elements of an array (empty for other types)
    const Array& items() const;
    // the members of an object (empty for other types)
    const Object& members() const;

    // (const std::string& key)
    // member KEY of an object, or a null value
    const Json& operator[](const std::string& key) const;

    // (const std::string& key) member KEY, created when missing (makes this an object)
    Json& set(const std::string& key, Json value);

    // (Json value) appends VALUE (makes this an array)
    void push(Json value);

private:
    Type type_ = Type::Null;
    bool bool_ = false;
    double num_ = 0;
    std::string str_;
    // shared: copies are cheap, and mutation (set/push) detaches first
    std::shared_ptr<Array> arr_;
    std::shared_ptr<Object> obj_;
};

// (std::string_view s) S as a quoted, escaped JSON string
std::string json_quote(std::string_view s);

} // namespace pgui
