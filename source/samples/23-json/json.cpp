#include <charconv>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

struct json_value;
using json_array = std::vector<json_value>;
using json_object = std::vector<std::pair<std::string, json_value>>;

struct json_value
{
    std::variant<std::nullptr_t, bool, double, std::string, json_array, json_object> data;

    bool operator==(const json_value& other) const = default;
};

struct parse_error
{
    std::string message;
    size_t position;
};

class json_parser
{
public:
    explicit json_parser(std::string_view text) : text_(text) {}

    json_value parse_document()
    {
        json_value value = parse_value(0);
        skip_space();
        if (position_ != text_.size())
            fail("unexpected text after the value");
        return value;
    }

private:
    static constexpr int max_depth = 64;

    std::string_view text_;
    size_t position_ = 0;

    [[noreturn]] void fail(const char* message) const { throw parse_error{ message, position_ }; }

    char peek() const { return position_ < text_.size() ? text_[position_] : '\0'; }

    void skip_space()
    {
        while (position_ < text_.size() && (peek() == ' ' || peek() == '\t' || peek() == '\n' || peek() == '\r'))
            position_++;
    }

    void expect(char c)
    {
        if (position_ == text_.size())
            fail("unexpected end of input");
        if (peek() != c)
            fail(c == ':' ? "expected ':'" : c == ',' ? "expected ','" : "unexpected character");
        position_++;
    }

    json_value parse_value(int depth)
    {
        if (depth > max_depth)
            fail("nesting is too deep");
        skip_space();
        switch (peek())
        {
        case '{': return parse_object(depth);
        case '[': return parse_array(depth);
        case '"': return json_value{ parse_string() };
        case 't': return parse_literal("true", json_value{ true });
        case 'f': return parse_literal("false", json_value{ false });
        case 'n': return parse_literal("null", json_value{ nullptr });
        case '\0': fail("unexpected end of input");
        default: return parse_number();
        }
    }

    json_value parse_literal(std::string_view word, json_value value)
    {
        if (text_.substr(position_, word.size()) != word)
            fail("invalid literal");
        position_ += word.size();
        return value;
    }

    json_value parse_object(int depth)
    {
        json_object members;
        position_++;
        skip_space();
        if (peek() == '}')
        {
            position_++;
            return json_value{ std::move(members) };
        }
        for (;;)
        {
            skip_space();
            if (peek() != '"')
                fail("expected a member name");
            std::string name = parse_string();
            skip_space();
            expect(':');
            members.emplace_back(std::move(name), parse_value(depth + 1));
            skip_space();
            if (peek() == '}')
            {
                position_++;
                return json_value{ std::move(members) };
            }
            expect(',');
        }
    }

    json_value parse_array(int depth)
    {
        json_array items;
        position_++;
        skip_space();
        if (peek() == ']')
        {
            position_++;
            return json_value{ std::move(items) };
        }
        for (;;)
        {
            items.push_back(parse_value(depth + 1));
            skip_space();
            if (peek() == ']')
            {
                position_++;
                return json_value{ std::move(items) };
            }
            expect(',');
        }
    }

    uint32_t parse_hex4()
    {
        uint32_t value = 0;
        for (int i = 0; i < 4; i++)
        {
            char c = peek();
            uint32_t digit = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : 16;
            if (digit == 16)
                fail("invalid \\u escape");
            value = value << 4 | digit;
            position_++;
        }
        return value;
    }

    static void append_utf8(std::string& out, uint32_t code_point)
    {
        if (code_point < 0x80)
            out += static_cast<char>(code_point);
        else if (code_point < 0x800)
        {
            out += static_cast<char>(0xC0 | code_point >> 6);
            out += static_cast<char>(0x80 | (code_point & 0x3F));
        }
        else if (code_point < 0x10000)
        {
            out += static_cast<char>(0xE0 | code_point >> 12);
            out += static_cast<char>(0x80 | (code_point >> 6 & 0x3F));
            out += static_cast<char>(0x80 | (code_point & 0x3F));
        }
        else
        {
            out += static_cast<char>(0xF0 | code_point >> 18);
            out += static_cast<char>(0x80 | (code_point >> 12 & 0x3F));
            out += static_cast<char>(0x80 | (code_point >> 6 & 0x3F));
            out += static_cast<char>(0x80 | (code_point & 0x3F));
        }
    }

    std::string parse_string()
    {
        std::string out;
        position_++;
        for (;;)
        {
            char c = peek();
            if (c == '\0' && position_ >= text_.size())
                fail("unterminated string");
            position_++;
            if (c == '"')
                return out;
            if (static_cast<unsigned char>(c) < 0x20)
            {
                position_--;
                fail("control character in string");
            }
            if (c != '\\')
            {
                out += c;
                continue;
            }

            char escape = peek();
            position_++;
            switch (escape)
            {
            case '"': out += '"'; break;
            case '\\': out += '\\'; break;
            case '/': out += '/'; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'n': out += '\n'; break;
            case 'r': out += '\r'; break;
            case 't': out += '\t'; break;
            case 'u':
            {
                uint32_t unit = parse_hex4();
                if (unit >= 0xDC00 && unit <= 0xDFFF)
                    fail("unpaired low surrogate");
                if (unit >= 0xD800 && unit <= 0xDBFF)
                {
                    if (peek() != '\\' || text_.substr(position_ + 1, 1) != "u")
                        fail("unpaired high surrogate");
                    position_ += 2;
                    uint32_t low = parse_hex4();
                    if (low < 0xDC00 || low > 0xDFFF)
                        fail("unpaired high surrogate");
                    unit = 0x10000 + ((unit - 0xD800) << 10) + (low - 0xDC00);
                }
                append_utf8(out, unit);
                break;
            }
            default:
                position_--;
                fail("invalid escape");
            }
        }
    }

    json_value parse_number()
    {
        size_t start = position_;
        auto digits = [this]() {
            size_t first = position_;
            while (peek() >= '0' && peek() <= '9')
                position_++;
            return position_ - first;
        };

        if (peek() == '-')
            position_++;
        if (peek() == '0')
        {
            position_++;
            if (peek() >= '0' && peek() <= '9')
                fail("leading zero in number");
        }
        else if (digits() == 0)
            fail(position_ == start ? "unexpected character" : "expected a digit");
        if (peek() == '.')
        {
            position_++;
            if (digits() == 0)
                fail("expected a digit");
        }
        if (peek() == 'e' || peek() == 'E')
        {
            position_++;
            if (peek() == '+' || peek() == '-')
                position_++;
            if (digits() == 0)
                fail("expected a digit");
        }

        double value = 0.0;
        auto result = std::from_chars(text_.data() + start, text_.data() + position_, value);
        if (result.ec != std::errc())
        {
            position_ = start;
            fail("number is out of range");
        }
        return json_value{ value };
    }
};

static void write_string(std::string& out, const std::string& text)
{
    static const char hex[] = "0123456789abcdef";
    auto unicode_escape = [&](uint32_t unit) {
        out += "\\u";
        for (int shift = 12; shift >= 0; shift -= 4)
            out += hex[unit >> shift & 0xF];
    };

    out += '"';
    for (size_t i = 0; i < text.size(); i++)
    {
        unsigned char c = static_cast<unsigned char>(text[i]);
        if (c == '"' || c == '\\')
        {
            out += '\\';
            out += static_cast<char>(c);
        }
        else if (c == '\n')
            out += "\\n";
        else if (c == '\t')
            out += "\\t";
        else if (c < 0x20)
            unicode_escape(c);
        else if (c < 0x80)
            out += static_cast<char>(c);
        else
        {
            /* The parser makes only valid UTF-8. Write it as \u escapes, so the output is ASCII. */
            int extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
            uint32_t code_point = c & (0x3F >> extra);
            for (int k = 0; k < extra; k++)
                code_point = code_point << 6 | (static_cast<unsigned char>(text[++i]) & 0x3F);
            if (code_point >= 0x10000)
            {
                code_point -= 0x10000;
                unicode_escape(0xD800 + (code_point >> 10));
                unicode_escape(0xDC00 + (code_point & 0x3FF));
            }
            else
                unicode_escape(code_point);
        }
    }
    out += '"';
}

static void write_value(std::string& out, const json_value& value)
{
    std::visit(
        [&out](const auto& v) {
            using T = std::decay_t<decltype(v)>;
            if constexpr (std::is_same_v<T, std::nullptr_t>)
                out += "null";
            else if constexpr (std::is_same_v<T, bool>)
                out += v ? "true" : "false";
            else if constexpr (std::is_same_v<T, double>)
            {
                char buffer[32];
                auto result = std::to_chars(buffer, buffer + sizeof(buffer), v);
                out.append(buffer, result.ptr);
            }
            else if constexpr (std::is_same_v<T, std::string>)
                write_string(out, v);
            else if constexpr (std::is_same_v<T, json_array>)
            {
                out += '[';
                for (size_t i = 0; i < v.size(); i++)
                {
                    if (i != 0)
                        out += ',';
                    write_value(out, v[i]);
                }
                out += ']';
            }
            else
            {
                out += '{';
                for (size_t i = 0; i < v.size(); i++)
                {
                    if (i != 0)
                        out += ',';
                    write_string(out, v[i].first);
                    out += ':';
                    write_value(out, v[i].second);
                }
                out += '}';
            }
        },
        value.data);
}

struct json_stats
{
    int counts[6] = {};
    int max_depth = 0;
    double number_sum = 0.0;
};

static void collect_stats(const json_value& value, int depth, json_stats& stats)
{
    stats.counts[value.data.index()]++;
    if (depth > stats.max_depth)
        stats.max_depth = depth;
    if (const double* number = std::get_if<double>(&value.data))
        stats.number_sum += *number;
    else if (const json_array* array = std::get_if<json_array>(&value.data))
    {
        for (const json_value& item : *array)
            collect_stats(item, depth + 1, stats);
    }
    else if (const json_object* object = std::get_if<json_object>(&value.data))
    {
        for (const auto& member : *object)
            collect_stats(member.second, depth + 1, stats);
    }
}

/* Path syntax: name, .name and [index], for example "servers[1].tags[0]". */
static const json_value* query(const json_value& root, std::string_view path)
{
    const json_value* current = &root;
    size_t i = 0;
    while (i < path.size())
    {
        if (path[i] == '[')
        {
            size_t close = path.find(']', i);
            if (close == std::string_view::npos)
                return nullptr;
            size_t index = 0;
            auto result = std::from_chars(path.data() + i + 1, path.data() + close, index);
            const json_array* array = std::get_if<json_array>(&current->data);
            if (result.ec != std::errc() || result.ptr != path.data() + close || array == nullptr || index >= array->size())
                return nullptr;
            current = &(*array)[index];
            i = close + 1;
            continue;
        }

        if (path[i] == '.')
            i++;
        size_t end = path.find_first_of(".[", i);
        std::string_view name = path.substr(i, end == std::string_view::npos ? std::string_view::npos : end - i);
        const json_object* object = std::get_if<json_object>(&current->data);
        if (object == nullptr)
            return nullptr;
        const json_value* found = nullptr;
        for (const auto& member : *object)
        {
            if (member.first == name)
                found = &member.second;
        }
        if (found == nullptr)
            return nullptr;
        current = found;
        i = end == std::string_view::npos ? path.size() : end;
    }
    return current;
}

using ini_document = std::map<std::string, std::map<std::string, std::string>>;

static std::string_view trim(std::string_view text)
{
    size_t first = text.find_first_not_of(" \t\r");
    if (first == std::string_view::npos)
        return {};
    size_t last = text.find_last_not_of(" \t\r");
    return text.substr(first, last - first + 1);
}

/* Returns 0 on success, or the 1-based number of the first line that is not valid. */
static int parse_ini(std::string_view text, ini_document& document)
{
    std::string section;
    int line_number = 0;
    while (!text.empty())
    {
        line_number++;
        size_t end = text.find('\n');
        std::string_view line = trim(text.substr(0, end));
        text = end == std::string_view::npos ? std::string_view() : text.substr(end + 1);

        if (line.empty() || line[0] == ';' || line[0] == '#')
            continue;
        if (line[0] == '[')
        {
            if (line.back() != ']' || line.size() < 3)
                return line_number;
            section = std::string(trim(line.substr(1, line.size() - 2)));
            continue;
        }

        size_t equals = line.find('=');
        if (equals == std::string_view::npos || equals == 0)
            return line_number;
        std::string_view key = trim(line.substr(0, equals));
        std::string_view value = trim(line.substr(equals + 1));
        if (key.empty())
            return line_number;
        if (value.size() >= 2 && value.front() == '"' && value.back() == '"')
            value = value.substr(1, value.size() - 2);
        document[section][std::string(key)] = std::string(value);
    }
    return 0;
}

static void replace_all(std::string& text, std::string_view token, const std::string& value)
{
    for (size_t at = text.find(token); at != std::string::npos; at = text.find(token, at + value.size()))
        text.replace(at, token.size(), value);
}

static const char document_template[] = R"({
  "name": "sample-$SEED",
  "version": 3,
  "enabled": true,
  "ratio": $RATIO,
  "seed": $SEED,
  "unicode": "caf\u00e9 \ud83d\ude00 \"quoted\"\ttab \/ slash",
  "servers": [
    { "host": "alpha.local", "port": $PORT0, "tags": ["primary", "eu"] },
    { "host": "beta.local", "port": $PORT1, "tags": [] },
    { "host": "gamma.local", "port": $PORT2, "tags": ["backup"], "weight": -1.5E-3 }
  ],
  "limits": { "max": $MAX, "min": -$MIN, "nested": { "deep": [[[$SEED, false]]] } },
  "nothing": null
})";

static const char ini_template[] = R"(; sample configuration
[server]
host = example.org
port = $PORT0

[client]
retries=3
name = "station $SEED"
# comment line
[empty]
)";

int main(int argc, char** argv)
{
    char* end = nullptr;
    unsigned long long value = argc == 2 ? std::strtoull(argv[1], &end, 0) : 0;
    if (argc != 2 || end == argv[1] || *end != '\0' || value > 0xFFFFFFFFull)
    {
        std::printf("usage: 23-json <seed>\n");
        std::printf("  seed: 32-bit unsigned number, decimal or 0x-prefixed hex\n");
        return 1;
    }
    uint32_t seed = static_cast<uint32_t>(value);

    std::string text = document_template;
    replace_all(text, "$SEED", std::to_string(seed));
    replace_all(text, "$RATIO", std::to_string(seed % 1000) + "." + std::to_string(seed % 97));
    for (int i = 0; i < 3; i++)
        replace_all(text, "$PORT" + std::to_string(i), std::to_string(8000 + (seed >> (i * 4)) % 1000));
    replace_all(text, "$MAX", std::to_string(seed % 65536));
    replace_all(text, "$MIN", std::to_string(seed % 777));

    json_value root;
    try
    {
        root = json_parser(text).parse_document();
    }
    catch (const parse_error& e)
    {
        std::printf("document error: %s at %zu\n", e.message.c_str(), e.position);
        return 2;
    }

    json_stats stats;
    collect_stats(root, 0, stats);
    std::printf("document: %zu bytes\n", text.size());
    std::printf("values: null %d, bool %d, number %d, string %d, array %d, object %d, max depth %d\n",
                stats.counts[0], stats.counts[1], stats.counts[2], stats.counts[3], stats.counts[4], stats.counts[5], stats.max_depth);
    std::printf("number sum: %.6f\n", stats.number_sum);

    static const char* const paths[] = {
        "name", "ratio", "servers[1].port", "servers[2].tags[0]", "servers[2].weight",
        "limits.nested.deep[0][0][0]", "limits.min", "unicode", "servers[3]", "limits.missing", "name[0]"
    };
    for (const char* path : paths)
    {
        const json_value* found = query(root, path);
        std::string out;
        if (found != nullptr)
            write_value(out, *found);
        std::printf("query %-28s %s\n", path, found != nullptr ? out.c_str() : "not found");
    }

    std::string compact;
    write_value(compact, root);
    std::printf("compact: %zu bytes\n%s\n", compact.size(), compact.c_str());
    json_value again = json_parser(compact).parse_document();
    std::string compact_again;
    write_value(compact_again, again);
    std::printf("round trip: %s\n", again == root && compact_again == compact ? "equal" : "DIFFERENT");

    static const char* const bad_documents[] = {
        R"({"a": 1,})", "[1, 2", R"({"a" 1})", R"("bad \x escape")", "01", R"("\ud800")", R"("\udc00")",
        "[1] 2", "tru", "-", "1.", "1e+", "\"line\nbreak\"", "\"open", "", "{\"a\":}",
        "[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[1]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]",
        "1e999"
    };
    for (const char* bad : bad_documents)
    {
        std::string shown;
        write_string(shown, bad);
        if (shown.size() > 24)
            shown = shown.substr(0, 20) + "...\"";
        try
        {
            json_parser(bad).parse_document();
            std::printf("error %-24s accepted\n", shown.c_str());
        }
        catch (const parse_error& e)
        {
            std::printf("error %-24s %s at %zu\n", shown.c_str(), e.message.c_str(), e.position);
        }
    }

    std::string ini = ini_template;
    replace_all(ini, "$SEED", std::to_string(seed));
    replace_all(ini, "$PORT0", std::to_string(8000 + seed % 1000));
    ini_document document;
    int bad_line = parse_ini(ini, document);
    std::printf("ini: %s\n", bad_line == 0 ? "ok" : "error");
    for (const auto& [section, entries] : document)
    {
        for (const auto& [key, entry] : entries)
            std::printf("  %s.%s = %s\n", section.c_str(), key.c_str(), entry.c_str());
    }
    ini_document broken;
    std::printf("ini error line: %d\n", parse_ini("[ok]\na = 1\n= missing key\n", broken));

    return 0;
}
