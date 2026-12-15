#include "monitor/Capabilities.h"

#include <algorithm>
#include <cctype>

namespace rog::capabilities {

namespace {

bool isWord(char c)
{
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
}

bool isHex(char c)
{
    return std::isxdigit(static_cast<unsigned char>(c)) != 0;
}

// From the '(' at `open` to the ')' that closes it: what lies between, and
// where the closing one is. To the end where it is never closed -- a string
// cut short keeps what it has.
std::string group(const std::string& text, size_t open, size_t* close)
{
    int depth = 0;
    for (size_t i = open; i < text.size(); ++i) {
        if (text[i] == '(')
            ++depth;
        else if (text[i] == ')' && --depth == 0) {
            *close = i;
            return text.substr(open + 1, i - open - 1);
        }
    }
    *close = text.size();
    return text.substr(std::min(open + 1, text.size()));
}

int hexValue(const std::string& token)
{
    int value = 0;
    for (const char c : token) {
        const int digit = std::isdigit(static_cast<unsigned char>(c)) ? c - '0'
                                                                       : std::tolower(static_cast<unsigned char>(c)) - 'a' + 10;
        value = value * 16 + digit;
    }
    return value;
}

} // namespace

std::string section(const std::string& text, const std::string& name)
{
    const std::string key = name + "(";
    for (size_t at = text.find(key); at != std::string::npos; at = text.find(key, at + 1)) {
        // The whole word: "vcp(" is not the end of "mccs_vcp(".
        if (at > 0 && isWord(text[at - 1]))
            continue;
        size_t close = 0;
        return group(text, at + name.size(), &close);
    }
    return {};
}

std::string model(const std::string& text)
{
    std::string name = section(text, "model");
    const auto blank = [](char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; };
    while (!name.empty() && blank(name.back()))
        name.pop_back();
    while (!name.empty() && blank(name.front()))
        name.erase(name.begin());
    return name;
}

std::vector<int> featureValues(const std::string& text, int feature)
{
    // vcp(...) is a list of feature codes in hex, each with its values in
    // parentheses where the display names them.
    const std::string vcp = section(text, "vcp");
    size_t i = 0;
    while (i < vcp.size()) {
        if (!isHex(vcp[i])) {
            ++i;
            continue;
        }
        size_t end = i;
        while (end < vcp.size() && isHex(vcp[end]))
            ++end;
        const int code = hexValue(vcp.substr(i, end - i));
        i = end;
        while (i < vcp.size() && vcp[i] == ' ')
            ++i;
        std::string values;
        if (i < vcp.size() && vcp[i] == '(') {
            size_t close = 0;
            values = group(vcp, i, &close);
            i = close + 1;
        }
        if (code != feature)
            continue;
        std::vector<int> out;
        for (size_t v = 0; v < values.size();) {
            if (!isHex(values[v])) {
                ++v;
                continue;
            }
            size_t stop = v;
            while (stop < values.size() && isHex(values[stop]))
                ++stop;
            const int value = hexValue(values.substr(v, stop - v));
            if (std::find(out.begin(), out.end(), value) == out.end())
                out.push_back(value);
            v = stop;
        }
        return out;
    }
    return {};
}

} // namespace rog::capabilities
