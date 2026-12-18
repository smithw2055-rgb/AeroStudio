#pragma once

#include "realscript/tooling/Json.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace aero_studio::design_dataset {

constexpr std::size_t kMaxBytes = 256u * 1024u;
// Keep the byte/depth guards and allow a realistic 100-row sample
// with several fields per item. This is a total JSON-node cap, not the
// separate limit on rendered preview records.
constexpr std::size_t kMaxRows = 4096u;
constexpr int kMaxDepth = 24;

enum class Kind { Object, List, String, Number, Boolean, Null };

inline std::string_view KindName(Kind k) {
    switch (k) {
    case Kind::Object: return "Object";
    case Kind::List: return "List";
    case Kind::String: return "String";
    case Kind::Number: return "Number";
    case Kind::Boolean: return "Boolean";
    case Kind::Null: return "Null";
    }
    return {};
}

struct Row {
    Kind kind = Kind::Null;
    int depth = 0;
    int parent = -1;
    std::string label;
    std::string pointer; // RFC 6901 address into this exact draft revision.
    int arrayIndex = -1;
    std::string scalar;
    std::size_t entry = 0, begin = 0, end = 0;
    std::vector<std::size_t> children;
};

inline std::string EscapePointerSegment(std::string_view key) {
    std::string result;
    for (const char c : key) {
        if (c == '~') result += "~0";
        else if (c == '/') result += "~1";
        else result.push_back(c);
    }
    return result;
}

struct Diagnostic {
    std::string message;
    int line = 0;
    int column = 0;
};

inline bool IsDigit(char ch) { return ch >= '0' && ch <= '9'; }

inline bool ReadNumber(std::string_view s, std::size_t& p) {
    if (p < s.size() && s[p] == '-') ++p;
    if (p == s.size() || !IsDigit(s[p])) return false;
    if (s[p] == '0') ++p;
    else while (p < s.size() && IsDigit(s[p])) ++p;
    if (p < s.size() && s[p] == '.') {
        ++p;
        const auto first = p;
        while (p < s.size() && IsDigit(s[p])) ++p;
        if (p == first) return false;
    }
    if (p < s.size() && (s[p] == 'e' || s[p] == 'E')) {
        ++p;
        if (p < s.size() && (s[p] == '+' || s[p] == '-')) ++p;
        const auto first = p;
        while (p < s.size() && IsDigit(s[p])) ++p;
        if (p == first) return false;
    }
    return true;
}

// Record byte ranges without serializing the old tree: numbers, key order,
// escapes and formatting that were not edited must survive exactly.
class Index {
public:
    explicit Index(std::string_view src) : src_(src) {}
    bool Parse() {
        rows.clear();
        error_ = {};
        at_ = 0;
        if (src_.size() > kMaxBytes) return Fail("A sample dataset may not exceed 256 KiB.");
        if (src_.substr(0, 3) == "\xef\xbb\xbf") at_ = 3;
        Skip();
        if (Peek() != '{') return Fail("Expected a JSON object at the root.");
        if (!Value(-1, 0, at_, "Dataset")) {
            if (error_.empty()) return Fail("Expected a valid JSON value, key or separator.");
            return false;
        }
        Skip();
        return at_ == src_.size() || Fail("Unexpected content after the JSON object.");
    }

    Diagnostic Error() const {
        if (error_.empty()) return {};
        int line = 1, column = 1;
        const std::size_t start = src_.substr(0, 3) == "\xef\xbb\xbf" ? 3u : 0u;
        for (std::size_t n = start; n < std::min(at_, src_.size()); ++n) {
            const auto ch = static_cast<unsigned char>(src_[n]);
            if (ch == '\n') {
                if (n == start || src_[n - 1] != '\r') ++line;
                column = 1;
            } else if (ch == '\r') {
                ++line;
                column = 1;
            } else if ((ch & 0xc0u) != 0x80u) {
                ++column;
            }
        }
        return {std::string(error_), line, column};
    }

    int Find(std::string_view pointer) const {
        const auto row = std::find_if(rows.begin(), rows.end(), [&](const auto& value) { return value.pointer == pointer; });
        return row == rows.end() ? -1 : static_cast<int>(row - rows.begin());
    }
    std::vector<Row> rows;

private:
    bool Fail(std::string_view message) { error_ = message; return false; }
    char Peek() const { return at_ < src_.size() ? src_[at_] : '\0'; }
    void Skip() {
        while (Peek() == ' ' || Peek() == '\t' || Peek() == '\r' || Peek() == '\n') ++at_;
    }
    bool String(std::string& out) {
        const auto start = at_++;
        bool escaped = false;
        while (at_ < src_.size()) {
            const char ch = src_[at_++];
            if (static_cast<unsigned char>(ch) < 0x20) return false;
            if (escaped) { escaped = false; continue; }
            if (ch == '\\') { escaped = true; continue; }
            if (ch == '"') {
                std::string error;
                const auto value = realscript::tooling::Json::parse(std::string(src_.substr(start, at_ - start)), error);
                if (!value || !value->isString()) return false;
                out = value->stringValue();
                // NUL cannot be losslessly represented in a text control.
                return true;
            }
        }
        return false;
    }
    bool Value(int parent, int depth, std::size_t entry, std::string label) {
        if (depth > kMaxDepth) return Fail("A sample dataset may not exceed 24 levels of nesting.");
        if (rows.size() >= kMaxRows) return Fail("A sample dataset may not exceed 4096 JSON nodes.");
        Skip();
        const auto id = rows.size();
        Row row;
        row.parent = parent; row.depth = depth; row.entry = entry; row.begin = at_; row.label = std::move(label);
        if (parent >= 0) {
            auto& parentRow = rows[static_cast<std::size_t>(parent)];
            if (parentRow.kind == Kind::List) row.arrayIndex = static_cast<int>(parentRow.children.size());
            row.pointer = parentRow.pointer + "/" +
                          (row.arrayIndex >= 0 ? std::to_string(row.arrayIndex) : EscapePointerSegment(row.label));
            parentRow.children.push_back(id);
        }
        rows.push_back(std::move(row));
        const char c = Peek();
        if (c == '{' || c == '[') {
            const bool object = c == '{';
            const char close = object ? '}' : ']';
            rows[id].kind = object ? Kind::Object : Kind::List;
            ++at_;
            Skip();
            std::set<std::string> keys;
            if (Peek() != close) {
                while (true) {
                    const auto childStart = at_;
                    std::string name;
                    if (object) {
                        if (Peek() != '"' || !String(name)) return Fail("Expected a quoted JSON key.");
                        if (!keys.insert(name).second) {
                            at_ = childStart;
                            return Fail("Duplicate JSON object key.");
                        }
                        Skip();
                        if (Peek() != ':') return false;
                        ++at_;
                    } else {
                        name = "[" + std::to_string(rows[id].children.size()) + "]";
                    }
                    if (!Value(static_cast<int>(id), depth + 1, childStart, std::move(name))) return false;
                    Skip();
                    if (Peek() == close) break;
                    if (Peek() != ',') return false;
                    ++at_; Skip();
                }
            }
            ++at_;
        } else if (c == '"') {
            rows[id].kind = Kind::String;
            if (!String(rows[id].scalar)) return false;
        } else if (c == '-' || IsDigit(c)) {
            rows[id].kind = Kind::Number;
            if (!ReadNumber(src_, at_)) return false;
            rows[id].scalar.assign(src_.substr(rows[id].begin, at_ - rows[id].begin));
        } else if (src_.substr(at_, 4) == "true" || src_.substr(at_, 5) == "false") {
            rows[id].kind = Kind::Boolean;
            rows[id].scalar = c == 't' ? "true" : "false";
            at_ += rows[id].scalar.size();
        } else if (src_.substr(at_, 4) == "null") {
            rows[id].kind = Kind::Null;
            rows[id].scalar = "null";
            at_ += 4;
        } else {
            return false;
        }
        rows[id].end = at_;
        return true;
    }
    std::string_view src_;
    std::string_view error_;
    std::size_t at_ = 0;
};

inline std::optional<std::string> Encode(Kind k, std::string_view text) {
    if (text.size() > kMaxBytes || text.find('\0') != std::string_view::npos) return {};
    if (k == Kind::String) return realscript::tooling::Json(std::string(text)).dump();
    if (k == Kind::Object) return "{}";
    if (k == Kind::List) return "[]";
    if (k == Kind::Null) return "null";
    if (k == Kind::Boolean) {
        if (text == "true" || text == "false") return std::string(text);
        return {};
    }
    std::size_t end = 0;
    double value = 0;
    if (text.empty() || !ReadNumber(text, end) || end != text.size()) return {};
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
    if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size() || !std::isfinite(value)) return {};
    return std::string(text);
}

inline std::optional<Kind> FromLabel(std::string_view type) {
    for (auto k : {Kind::String, Kind::Number, Kind::Boolean, Kind::Object, Kind::List, Kind::Null})
        if (KindName(k) == type) return k;
    return {};
}

// Build a blank record from the schema of one representative row. Duplicate,
// in contrast, copies the original value bytes including numeric lexemes.
inline std::string BlankShape(const Index& index, std::size_t id) {
    const auto& row = index.rows[id];
    switch (row.kind) {
    case Kind::String: return "\"\"";
    case Kind::Number: return "0";
    case Kind::Boolean: return "false";
    case Kind::List: return "[]";
    case Kind::Null: return "null";
    case Kind::Object: {
        std::string out = "{";
        for (const auto child : row.children) {
            if (out.size() > 1u) out += ", ";
            out += realscript::tooling::Json(index.rows[child].label).dump() + ": " + BlankShape(index, child);
        }
        return out + "}";
    }
    }
    return "null";
}

inline std::optional<std::string> Edit(std::string_view bytes, std::size_t id, std::string_view op,
                                       std::string_view named, std::string_view type, std::string_view value,
                                       int toIndex = -1, int templateRow = -1, std::string* selection = nullptr) {
    Index index(bytes);
    if (!index.Parse() || id >= index.rows.size()) return {};
    const auto& row = index.rows[id];
    std::string out(bytes);
    std::string selected = row.pointer;
    const auto arrayAddress = [](const Row& parent, std::size_t nth) {
        return parent.pointer + "/" + std::to_string(nth);
    };
    if (op == "edit") {
        if (row.kind != Kind::String && row.kind != Kind::Number && row.kind != Kind::Boolean) return {};
        if (row.scalar == value) {
            if (selection) *selection = selected;
            return out;
        }
        const auto encoded = Encode(row.kind, value);
        if (!encoded) return {};
        out.replace(row.begin, row.end - row.begin, *encoded);
    } else if (op == "add" || op == "append") {
        if (row.kind != Kind::Object && row.kind != Kind::List) return {};
        if (op == "append" && row.kind != Kind::List) return {};
        std::optional<std::string> encoded;
        if (row.kind == Kind::List && type == "Schema") {
            const auto schema = templateRow < 0
                ? std::find_if(row.children.begin(), row.children.end(), [&](const auto child) {
                    return index.rows[child].kind != Kind::Null;
                })
                : std::find(row.children.begin(), row.children.end(), static_cast<std::size_t>(templateRow));
            encoded = schema == row.children.end() ? "{}" : BlankShape(index, *schema);
        } else if (const auto k = FromLabel(type)) {
            encoded = Encode(*k, value);
        }
        if (!encoded) return {};
        std::string entry = row.children.empty() ? "" : ", ";
        if (row.kind == Kind::Object) {
            if (named.empty() || named.size() > 256u || named.find('\0') != std::string_view::npos) return {};
            for (auto i : row.children) if (index.rows[i].label == named) return {};
            entry += realscript::tooling::Json(std::string(named)).dump() + ": ";
            selected = row.pointer + "/" + EscapePointerSegment(named);
        } else {
            selected = arrayAddress(row, row.children.size());
        }
        const auto insertAt = row.children.empty() ? row.end - 1 : index.rows[row.children.back()].end;
        out.insert(insertAt, entry + *encoded);
    } else if (op == "delete" || op == "duplicate" || op == "move") {
        if (row.parent < 0) return {};
        const auto& parent = index.rows[static_cast<std::size_t>(row.parent)];
        const auto& siblings = parent.children;
        const auto found = std::find(siblings.begin(), siblings.end(), id);
        if (found == siblings.end()) return {};
        const auto n = static_cast<std::size_t>(found - siblings.begin());
        if (op == "delete") {
            if (n + 1 < siblings.size()) {
                out.erase(row.entry, index.rows[siblings[n + 1]].entry - row.entry);
                selected = parent.kind == Kind::List ? arrayAddress(parent, n) : index.rows[siblings[n + 1]].pointer;
            } else {
                const auto begin = n == 0 ? row.entry : index.rows[siblings[n - 1]].end;
                out.erase(begin, row.end - begin);
                selected = n == 0 ? parent.pointer : index.rows[siblings[n - 1]].pointer;
            }
        } else {
            if (parent.kind != Kind::List) return {};
            if (op == "duplicate") {
                std::string_view separator = ", ";
                if (n + 1 < siblings.size()) {
                    separator = bytes.substr(row.end, index.rows[siblings[n + 1]].begin - row.end);
                } else if (n > 0) {
                    const auto past = index.rows[siblings[n - 1]].end;
                    separator = bytes.substr(past, row.begin - past);
                }
                out.insert(row.end, std::string(separator) + std::string(bytes.substr(row.begin, row.end - row.begin)));
                selected = arrayAddress(parent, n + 1);
            } else {
                if (toIndex < 0 || static_cast<std::size_t>(toIndex) >= siblings.size()) return {};
                const auto dest = static_cast<std::size_t>(toIndex);
                if (dest == n) {
                    if (selection) *selection = selected;
                    return out;
                }
                auto order = siblings;
                order.erase(order.begin() + static_cast<std::ptrdiff_t>(n));
                order.insert(order.begin() + static_cast<std::ptrdiff_t>(dest), id);
                // Move only values. Keep existing separators/whitespace in their
                // original slots, so unrelated formatting is never round-tripped.
                std::string reordered;
                const auto first = std::min(n, dest), last = std::max(n, dest);
                for (auto i = first; i <= last; ++i) {
                    const auto& piece = index.rows[order[i]];
                    reordered += bytes.substr(piece.begin, piece.end - piece.begin);
                    if (i < last) {
                        const auto from = index.rows[siblings[i]].end;
                        const auto to = index.rows[siblings[i + 1]].begin;
                        reordered += bytes.substr(from, to - from);
                    }
                }
                const auto begin = index.rows[siblings[first]].begin;
                out.replace(begin, index.rows[siblings[last]].end - begin, reordered);
                selected = arrayAddress(parent, dest);
            }
        }
    } else {
        return {};
    }
    Index check(out);
    if (!check.Parse()) return {};
    if (selection) *selection = std::move(selected);
    return out;
}

} // namespace aero_studio::design_dataset
