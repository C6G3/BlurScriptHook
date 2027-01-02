#pragma once
// The settings of the plugins and of the add-ons: JSON, RFC 8259, and in there also comments (// and /* */) and a comma behind the last thing. Names count
// by their letters and digits only, so "high_beam", "High Beam" and "highBeam" are the same.
//
// Every plugin brings this file along, because each of them can be installed alone; it is the same in all of them.

#include <windows.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <iterator>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace settings {

using Complain = std::function<void(const std::string& problem)>;
using Path = std::vector<std::string>; ///< {"views", "last"}

// Words ---------------------------------------------------------------------------------------------------

/// "High Beam", "high_beam" and "highBeam" are all "highbeam".
inline std::string lettersOf(std::string_view name)
{
    std::string letters;
    for (const unsigned char c : name)
        if (std::isalnum(c) != 0 || c >= 0x80)
            letters += static_cast<char>(std::tolower(c));
    return letters;
}

inline std::string_view trimmed(std::string_view text)
{
    constexpr std::string_view kBlank = " \t\r\n";
    const std::size_t first = text.find_first_not_of(kBlank);
    return first == std::string_view::npos ? std::string_view() : text.substr(first, text.find_last_not_of(kBlank) - first + 1);
}

/// Takes everything up to `separator` off the front.
inline std::string_view takeUntil(std::string_view& text, char separator)
{
    const std::size_t end = std::min(text.find(separator), text.size());
    const std::string_view taken = text.substr(0, end);
    text.remove_prefix(std::min(end + 1, text.size()));
    return trimmed(taken);
}

inline std::optional<double> numberFrom(std::string_view text)
{
    text = trimmed(text);
    double value = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    return error == std::errc() && end == text.data() + text.size() && std::isfinite(value) ? std::optional(value) : std::nullopt;
}

/// "FFC8A0", also with a # in front of it. Throws std::runtime_error.
inline std::uint32_t colourFrom(std::string_view text)
{
    text = trimmed(text);
    if (text.starts_with('#'))
        text.remove_prefix(1);
    std::uint32_t value = 0;
    if (const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value, 16); text.size() != 6 || error != std::errc() || end != text.data() + text.size())
        throw std::runtime_error("a colour is written like \"FFC8A0\"");
    return value;
}

/// How JSON has a text.
inline std::string jsonOf(std::string_view text)
{
    std::string json = "\"";
    for (const char letter : text) {
        constexpr std::string_view kMeant = "\"\\\n\r\t", kWritten = "\"\\nrt";
        if (const std::size_t at = kMeant.find(letter); at != std::string_view::npos)
            (json += '\\') += kWritten[at];
        else if (static_cast<unsigned char>(letter) < 0x20)
            json += std::format("\\u{:04x}", static_cast<unsigned>(letter));
        else
            json += letter;
    }
    return json + '"';
}

/// ... and a number, as somebody would write it: 0.15 and not 0.15000000596.
inline std::string jsonOf(double number, int digits = 6)
{
    std::string json = std::format("{:.{}f}", number, digits);
    if (json.find('.') != std::string::npos) {
        json.erase(json.find_last_not_of('0') + 1);
        if (json.ends_with('.'))
            json.pop_back();
    }
    return json == "-0" ? "0" : json;
}

// The tree ------------------------------------------------------------------------------------------------

/// One thing in such a file, with all that is in it.
struct Node {
    enum class Kind { Nothing, Bool, Number, Text, List, Table };

    Kind kind = Kind::Nothing;
    bool is = false;
    double number = 0;
    std::string text;
    std::vector<Node> items; ///< of a list or a table, in the order of the file

    std::string name;        ///< in a table: as it is written there
    int line = 0;            ///< where that stands, from 1 on. 0: nowhere
    std::size_t begin = 0, end = 0; ///< where its value stands in the text

    bool isTable() const { return kind == Kind::Table; }

    const Node* find(std::string_view wanted) const
    {
        const std::string letters = lettersOf(wanted);
        const auto found = std::ranges::find_if(items, [&](const Node& one) { return lettersOf(one.name) == letters; });
        return isTable() && found != items.end() ? &*found : nullptr;
    }
    const Node* at(std::span<const std::string> path) const
    {
        const Node* node = this;
        for (const std::string& step : path)
            node = node != nullptr ? node->find(step) : nullptr;
        return node;
    }

    /// `indent`: so many blanks stand in front of it. Less than 0: all of it is in one line.
    std::string json(int indent = -1) const
    {
        switch (kind) {
        case Kind::Nothing: return "null";
        case Kind::Bool: return is ? "true" : "false";
        case Kind::Number: return jsonOf(number);
        case Kind::Text: return jsonOf(text);
        default: break;
        }
        const bool isShort = indent < 0 || (kind == Kind::List && std::ranges::none_of(items, [](const Node& one) { return one.kind >= Kind::List; }));
        const std::string last = isShort || items.empty() ? "" : "\n" + std::string(static_cast<std::size_t>(indent), ' '), before = isShort ? "" : last + "    ";
        std::string all(1, isTable() ? '{' : '[');
        for (const Node& one : items)
            all += (&one == items.data() ? "" : isShort ? ", " : ",") + before + (isTable() ? jsonOf(one.name) + ": " : "") + one.json(isShort ? -1 : indent + 4);
        return all + last + (isTable() ? '}' : ']');
    }
};

/// `over` on top of `node`: a table changes only what it has itself, and anything else takes the place of what was there.
inline Node merged(Node node, const Node& over)
{
    if (!node.isTable() || !over.isTable())
        return over;
    for (const Node& one : over.items) {
        const auto same = std::ranges::find_if(node.items, [letters = lettersOf(one.name)](const Node& there) { return lettersOf(there.name) == letters; });
        if (same != node.items.end())
            *same = merged(std::move(*same), one);
        else
            node.items.push_back(one);
    }
    node.name = over.name;
    node.line = over.line;
    return node;
}

/// Reads JSON. Throws std::runtime_error, which says what is wrong and in which line.
class JsonReader {
public:
    explicit JsonReader(std::string_view json) : m_all(json), m_at(json.starts_with("\xEF\xBB\xBF") ? 3 : 0) {} // some editors begin a file with that

    Node whole()
    {
        Node node = next(0);
        skip();
        if (m_at != m_all.size())
            fail("there is something behind the end");
        return node;
    }

private:
    static constexpr int kDeepest = 32;

    [[noreturn]] void fail(std::string_view what) { throw std::runtime_error(std::format("line {}: {}", line(), what)); }
    int line()
    {
        m_line += static_cast<int>(std::ranges::count(m_all.substr(m_counted, m_at - m_counted), '\n'));
        m_counted = m_at;
        return m_line;
    }
    char now() const { return m_at < m_all.size() ? m_all[m_at] : '\0'; }

    void skip()
    {
        for (;;) {
            m_at = std::min(m_all.find_first_not_of(" \t\r\n", m_at), m_all.size());
            const std::string_view rest = m_all.substr(m_at);
            if (rest.starts_with("//")) {
                m_at = std::min(m_all.find('\n', m_at), m_all.size());
            } else if (rest.starts_with("/*")) {
                const std::size_t end = m_all.find("*/", m_at + 2);
                if (end == std::string_view::npos)
                    fail("this comment has no end: */");
                m_at = end + 2;
            } else {
                return;
            }
        }
    }
    bool takes(char letter)
    {
        skip();
        if (now() != letter)
            return false;
        ++m_at;
        return true;
    }

    Node next(int depth)
    {
        if (depth > kDeepest)
            fail("there are too many brackets in each other");
        skip();
        Node node;
        node.line = line();
        node.begin = m_at;
        const std::size_t length = std::min(m_all.find_first_of(" \t\r\n,:[]{}\"/", m_at), m_all.size()) - m_at;
        const std::string_view word = m_all.substr(m_at, length);
        if (now() == '"') {
            node.kind = Node::Kind::Text;
            node.text = text();
        } else if (now() == '{' || now() == '[') {
            fill(node, depth);
        } else if (word == "true" || word == "false") {
            node.kind = Node::Kind::Bool;
            node.is = word == "true";
            m_at += length;
        } else if (word == "null") {
            m_at += length;
        } else if (const std::optional<double> number = numberFrom(word)) {
            node.kind = Node::Kind::Number;
            node.number = *number;
            m_at += length;
        } else {
            fail(word.empty() ? std::string("here a value is missing") : std::format("{} is no value. A text stands in quotation marks: \"{}\"", word, word));
        }
        node.end = m_at;
        return node;
    }

    void fill(Node& node, int depth)
    {
        const bool isTable = now() == '{';
        const char close = isTable ? '}' : ']';
        node.kind = isTable ? Node::Kind::Table : Node::Kind::List;
        ++m_at;
        while (!takes(close)) {
            std::string name;
            if (isTable) {
                if (now() != '"')
                    fail("here the name of something should stand, in quotation marks, or }");
                name = text();
                if (!takes(':'))
                    fail(std::format("behind \"{}\" there should be a :", name));
            }
            Node item = next(depth + 1);
            item.name = std::move(name);
            const auto same = std::ranges::find_if(node.items, [&](const Node& one) { return isTable && one.name == item.name; });
            if (same != node.items.end())
                *same = std::move(item); // the last one counts
            else
                node.items.push_back(std::move(item));
            if (!takes(',') && now() != close)
                fail(std::format("here a comma or {} is missing", close));
        }
    }

    std::string text()
    {
        const int began = line();
        std::string result;
        for (++m_at; now() != '"'; ++m_at) {
            if (m_at >= m_all.size() || now() == '\n')
                throw std::runtime_error(std::format("line {}: this text has no second quotation mark", began));
            if (now() != '\\') {
                result += now();
                continue;
            }
            ++m_at;
            constexpr std::string_view kWritten = "\"\\/bfnrt", kMeant = "\"\\/\b\f\n\r\t";
            if (const std::size_t at = kWritten.find(now()); at != std::string_view::npos && now() != '\0')
                result += kMeant[at];
            else if (now() == 'u')
                letter(result);
            else
                fail("a \\ in a text is written twice: \\\\. In the name of a file, / does as well");
        }
        ++m_at;
        return result;
    }

    std::uint32_t four()
    {
        std::uint32_t number = 0;
        const std::string_view word = m_all.substr(std::min(m_at + 1, m_all.size()), 4);
        if (const auto [end, error] = std::from_chars(word.data(), word.data() + word.size(), number, 16); word.size() != 4 || error != std::errc() || end != word.data() + 4)
            fail("behind \\u there should be four digits");
        m_at += 4;
        return number;
    }
    /// \u00e9, also in two halves, as UTF-8.
    void letter(std::string& result)
    {
        std::uint32_t code = four();
        if (code >= 0xD800 && code < 0xDC00 && m_all.substr(m_at + 1).starts_with("\\u")) {
            m_at += 2;
            code = 0x10000 + ((code - 0xD800) << 10) + (four() & 0x3FF);
        }
        const int more = code < 0x80 ? 0 : code < 0x800 ? 1 : code < 0x10000 ? 2 : 3; // bytes behind the first one
        constexpr std::uint32_t kFirst[] = {0, 0xC0, 0xE0, 0xF0};
        result += static_cast<char>(kFirst[more] | code >> (6 * more));
        for (int i = more; i-- > 0;)
            result += static_cast<char>(0x80 | (code >> (6 * i) & 0x3F));
    }

    std::string_view m_all;
    std::size_t m_at, m_counted = 0; ///< up to there `m_line` has counted
    int m_line = 1;
};

inline Node fromJson(std::string_view json) { return JsonReader(json).whole(); }

// Reading a tree ------------------------------------------------------------------------------------------

// What is in a node. These throw std::runtime_error.

inline double numberIn(const Node& node, double least, double most)
{
    if (node.kind != Node::Kind::Number || node.number < least || node.number > most)
        throw std::runtime_error(std::format("it should be a number from {} to {}, without quotation marks", jsonOf(least), jsonOf(most)));
    return node.number;
}

inline bool isOn(const Node& node)
{
    if (node.kind != Node::Kind::Bool)
        throw std::runtime_error("it should be true or false, without quotation marks");
    return node.is;
}

inline std::string textIn(const Node& node)
{
    if (node.kind == Node::Kind::Number)
        return jsonOf(node.number);
    if (node.kind != Node::Kind::Text)
        throw std::runtime_error("it should be a text, in quotation marks");
    return node.text;
}

template <std::size_t Count>
std::array<float, Count> numbersIn(const Node& node, double least, double most)
{
    if (node.kind != Node::Kind::List || node.items.size() != Count)
        throw std::runtime_error(std::format("it should be {} numbers in [ ]", Count));
    std::array<float, Count> numbers{};
    for (std::size_t i = 0; i < Count; ++i)
        numbers[i] = static_cast<float>(numberIn(node.items[i], least, most));
    return numbers;
}

/// Several texts, or a single one.
inline std::vector<std::string> textsIn(const Node& node)
{
    if (node.kind == Node::Kind::Text)
        return {node.text};
    if (node.kind != Node::Kind::List)
        throw std::runtime_error("it should be a text in quotation marks, or several in [ ]");
    std::vector<std::string> texts;
    for (const Node& one : node.items)
        texts.push_back(textIn(one));
    return texts;
}

/// Reads what stands in a table, name by name. Whatever makes no sense is told to somebody, and counts as if it weren't there.
class Group {
public:
    Group(const Node* node, std::string path, const Complain& complain) : m_node(node != nullptr && node->isTable() ? node : nullptr), m_path(std::move(path)), m_complain(&complain)
    {
        if (node != nullptr && !node->isTable() && node->kind != Node::Kind::Nothing)
            tell(m_path, node->line, "it should be a group, in { }");
    }

    bool isThere() const { return m_node != nullptr; }
    const std::string& path() const { return m_path; }
    int line() const { return m_node != nullptr ? m_node->line : 0; }

    /// What has this name, or null. From then on it is known.
    const Node* find(std::string_view name)
    {
        if (std::ranges::find(m_known, name) == m_known.end())
            m_known.emplace_back(name);
        return m_node != nullptr ? m_node->find(name) : nullptr;
    }

    /// Anything. `convert` takes the node, and throws std::runtime_error when it makes no sense.
    template <class Convert>
    void with(std::string_view name, Convert convert)
    {
        const Node* const node = find(name);
        if (node == nullptr)
            return;
        try {
            convert(*node);
        } catch (const std::exception& error) {
            tell(pathOf(name), node->line, error.what());
        }
    }

    void read(std::string_view name, float& value, float least, float most)
    {
        with(name, [&](const Node& node) { value = static_cast<float>(numberIn(node, least, most)); });
    }
    void read(std::string_view name, int& value, int least, int most)
    {
        with(name, [&](const Node& node) { value = static_cast<int>(std::lround(numberIn(node, least, most))); });
    }
    void read(std::string_view name, bool& value)
    {
        with(name, [&](const Node& node) { value = isOn(node); });
    }
    void read(std::string_view name, std::string& value)
    {
        with(name, [&](const Node& node) { value = textIn(node); });
    }
    void read(std::string_view name, std::vector<std::string>& texts)
    {
        with(name, [&](const Node& node) { texts = textsIn(node); });
    }
    /// `make` gets so many numbers, and its result is what one wants: a place.
    template <std::size_t Count, class Value, class Make>
    void readNumbers(std::string_view name, Value& value, float least, float most, Make make)
    {
        with(name, [&](const Node& node) { value = make(numbersIn<Count>(node, least, most)); });
    }

    Group group(std::string_view name) { return {find(name), pathOf(name), *m_complain}; }
    /// All groups in here, when their names are free: those of mirrors, of triggers.
    std::vector<std::pair<std::string, Group>> groups()
    {
        std::vector<std::pair<std::string, Group>> all;
        if (m_node != nullptr)
            for (const Node& one : m_node->items)
                all.emplace_back(one.name, group(one.name));
        return all;
    }
    /// Several groups in [ ], or a single one.
    std::vector<Group> list(std::string_view name)
    {
        const Node* const node = find(name);
        std::vector<Group> all;
        if (node != nullptr && node->kind == Node::Kind::List)
            for (const Node& one : node->items)
                all.emplace_back(&one, std::format("{}[{}]", pathOf(name), all.size() + 1), *m_complain);
        else if (node != nullptr)
            all.emplace_back(node, pathOf(name), *m_complain);
        return all;
    }

    void complain(std::string_view what) const { tell(m_path, line(), what); }
    /// To be called when everything has been read: says what nobody has asked for.
    void finish() const
    {
        std::string names;
        for (const std::string& name : m_known)
            names += (names.empty() ? "" : ", ") + name;
        if (m_node == nullptr)
            return;
        for (const Node& one : m_node->items)
            if (std::ranges::none_of(m_known, [&](const std::string& name) { return lettersOf(name) == lettersOf(one.name); }))
                tell(pathOf(one.name), one.line, "the plugin doesn't know that. Possible here: " + names);
    }

private:
    std::string pathOf(std::string_view name) const { return m_path + (m_path.empty() ? "" : ".") + std::string(name); }
    void tell(const std::string& path, int line, std::string_view what) const { (*m_complain)(std::format("line {}, {}: {}", line, path, what)); }

    const Node* m_node;
    std::string m_path;
    const Complain* m_complain;
    std::vector<std::string> m_known;
};

// Changing a text -----------------------------------------------------------------------------------------

/// The text of such a file with another value at this place. Everything else stays, comments as well. `value` is JSON. Throws std::runtime_error when the
/// text can't be read.
inline std::string withValue(std::string_view text, std::span<const std::string> path, const std::string& value)
{
    const std::string end = text.find("\r\n") != std::string_view::npos ? "\r\n" : "\n";
    const Node tree = fromJson(text);
    std::string result(text);
    const Node* table = &tree;
    std::size_t depth = 0;
    for (; depth < path.size(); ++depth) {
        const Node* const there = table->find(path[depth]);
        if (there == nullptr)
            break;
        if (depth + 1 == path.size() || !there->isTable())
            return result.replace(there->begin, there->end - there->begin, value);
        table = there;
    }
    // It is new: the last thing in its table.
    std::string entry = value;
    for (std::size_t i = path.size(); i-- > depth;)
        entry = jsonOf(path[i]) + ": " + (i + 1 < path.size() ? "{ " + entry + " }" : entry);
    const std::string blanks(depth * 4, ' ');
    if (table->items.empty())
        return result.replace(table->begin, table->end - table->begin, "{" + end + blanks + "    " + entry + end + blanks + "}");
    return result.insert(table->items.back().end, "," + end + blanks + "    " + entry);
}

/// The same without what is at this place.
inline std::string withoutValue(std::string_view text, std::span<const std::string> path)
{
    const Node tree = fromJson(text);
    const Node* const table = path.empty() ? nullptr : tree.at(path.first(path.size() - 1));
    const Node* const there = table != nullptr ? table->find(path.back()) : nullptr;
    std::string result(text);
    if (there == nullptr)
        return result;
    const bool isFirst = there == table->items.data(), isLast = there == &table->items.back();
    const std::size_t begin = isFirst ? table->begin + 1 : (there - 1)->end, end = isFirst && !isLast ? result.find(',', there->end) + 1 : there->end;
    return result.erase(begin, end - begin);
}

/// The text of such a file, with the groups of `complete` that it hasn't got: an older version of the plugin has written it. They come with their comments.
inline std::string withMissingGroups(std::string_view text, std::string_view complete)
{
    const bool isLong = text.find("\r\n") != std::string_view::npos;
    const Node there = fromJson(text), all = fromJson(complete);
    std::string missing;
    for (std::size_t i = 0; i < all.items.size(); ++i) {
        if (there.find(all.items[i].name) != nullptr)
            continue;
        // What stands behind the one before, in its line, is about that one.
        const std::size_t from = complete.find('\n', i > 0 ? all.items[i - 1].end : all.begin) + 1;
        missing += ",\n\n" + std::string(complete.substr(from, all.items[i].end - from));
    }
    if (missing.empty())
        return std::string(text);
    std::erase(missing, '\r');
    if (isLong)
        for (std::size_t at = 0; (at = missing.find('\n', at)) != std::string::npos; at += 2)
            missing.insert(at, 1, '\r');
    return std::string(text).insert(there.items.empty() ? there.begin + 1 : there.items.back().end, there.items.empty() ? missing.substr(1) : missing);
}

// Files ---------------------------------------------------------------------------------------------------

inline std::optional<std::string> contentOf(const std::filesystem::path& file)
{
    std::ifstream stream(file, std::ios::binary);
    return stream ? std::optional(std::string(std::istreambuf_iterator<char>(stream), {})) : std::nullopt;
}

/// First beside it, so that nothing in there gets lost halfway.
inline bool write(const std::filesystem::path& file, std::string_view text)
{
    const std::filesystem::path fresh = file.wstring() + L".new";
    std::ofstream stream(fresh, std::ios::binary);
    stream.write(text.data(), static_cast<std::streamsize>(text.size()));
    stream.close();
    return stream && MoveFileExW(fresh.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING) != FALSE;
}

/// The settings of a plugin: a .json file beside it, with its name. `first` is how that looks at first, with all explanations. It is inside the plugin and not
/// in its zip, because then an update would take the player's own settings away. False: it can't be written.
inline bool create(const std::filesystem::path& file, std::string_view first, const Complain& complain)
{
    std::error_code ignored;
    if (!std::filesystem::exists(file, ignored))
        return write(file, first);
    try {
        const std::string there = contentOf(file).value_or("");
        const std::string wanted = trimmed(there).empty() ? there : withMissingGroups(there, first); // (empty: the player wants it like that)
        return wanted == there || write(file, wanted);
    } catch (const std::exception& error) {
        complain(error.what());
        return true;
    }
}

/// What is in such a file. Without a file, and when it is empty, that is nothing at all. With a mistake in it somebody is told, and there is no result.
inline std::optional<Node> read(const std::optional<std::string>& json, const Complain& complain)
{
    try {
        return json && !trimmed(*json).empty() ? fromJson(*json) : Node{};
    } catch (const std::exception& error) {
        complain(error.what());
        return std::nullopt;
    }
}

} // namespace settings
