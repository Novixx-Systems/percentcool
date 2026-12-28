#include "parser.h"

#include <cctype>
#ifdef __WATCOMC__
#include <strstream>
#include <stdio.h>
#include "compat.h"
#else
#include <sstream>
#endif
#include <fstream>
#include <iostream>
#include <cstdlib>

namespace percentcool {
namespace {

bool starts(const std::string& s, const std::string& prefix) {
#ifdef __WATCOMC__
    return s.find(prefix) == 0;
#else
    return s.compare(0, prefix.size(), prefix) == 0;
#endif
}

std::string normalized(const std::string& s) {
    std::string result;
    bool pending = false;
    for (std::string::size_type i = 0; i < s.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        if (std::isspace(c)) {
            if (!result.empty()) pending = true;
        } else {
            if (pending) result += ' ';
            pending = false;
            result += static_cast<char>(c);
        }
    }
    return result;
}

//TODO add comment what this is used for
bool word_char(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '$';
}

std::string replace_word(const std::string& text, const std::string& word,
                         const std::string& replacement) {
    std::string result;
    std::string::size_type from = 0, pos = 0;
    while ((pos = text.find(word, pos)) != std::string::npos) {
        if ((pos == 0 || !word_char(text[pos - 1])) &&
            (pos + word.size() == text.size() || !word_char(text[pos + word.size()]))) {
            result.append(text, from, pos - from);
            result += replacement;
            pos += word.size();
            from = pos;
        } else {
            ++pos;
        }
    }
    result.append(text, from, std::string::npos);
    return result;
}

}

std::string argument(const std::vector<std::string>& args, std::size_t index,
                     const Request& request) {
    if (index >= args.size()) return "";
    std::string result = args[index];
    for (std::size_t i = 0; i < request.variables.slots.size(); ++i) {
        if (!request.variables.occupied[i]) continue;
        Variables::const_iterator item = request.variables.find(request.variables.slots[i]);
        if (item != request.variables.end()) result = replace_word(result, "$" + item->first, item->second);
    }
    return result;
}

/// <summary>
/// Display error message
/// </summary>
/// <param name="errorReason">The error message</param>
bool error(Request& request, const std::string& message) {    // Error
    #ifdef __WATCOMC__
    std::ostrstream line;
    #else
    std::ostringstream line;
    #endif

    line << request.line;
    #ifdef __WATCOMC__
    request.error = "percentCool error: " + message + " at line " + std::string(line.str(), line.pcount());
    #else
    request.error = "percentCool error: " + message + " at line " + line.str();
    #endif
    request.output = request.error;
    if (request.log_errors) {
#ifdef __WATCOMC__
        printf("%s\n", request.error.c_str());
#else
        std::ofstream log("error_log", std::ios::app);
        log << request.error << "\n";
        std::cout << request.error << "\n";
#endif
    }
    return false;
}

namespace {

double number(const std::string& s, bool& ok) {
    const char* begin = s.c_str();
    char* end = 0;
#ifdef __WATCOMC__
    double n = watcom_strtod(begin, &end);
#else
    double n = std::strtod(begin, &end);
#endif
    if (end == begin) { ok = false; return 0; }
    while (*end && std::isspace(static_cast<unsigned char>(*end))) ++end;
    ok = *end == '\0';
    return n;
}

struct Branch {
    bool parent, matched;
    Branch() : parent(false), matched(false) {}
    Branch(bool p, bool m) : parent(p), matched(m) {}
};

// Special character functions
/// <summary>
/// Formats a string using a weird formatting thing
/// </summary>
/// <param name="toFormat">The string to format</param>
/// <returns></returns>
std::string format(const std::string& input, const Request& r) {
    std::string out(32768, ' ');
    bool escape = false; // Bool for checking if the escape character appeared
    for (std::size_t i = 0; i < input.size(); ++i) {
        char c = input[i];
        if (escape) {
            escape = false;
            if (i < out.size()) out[i] = c;
        } else if (c == '$') out.insert(i, r.output);
        else if (c == '%') out.insert(i, "1.4-dev");
        else if (c == '~') {
            #ifdef __WATCOMC__
            std::ostrstream n;
            #else
            std::ostringstream n;
            #endif
            #ifdef __WATCOMC__
            n << (r.random_max > 0 ? watcom_rand() % r.random_max : 0);
            out.insert(i, n.str(), n.pcount());
            #else
            n << (r.random_max > 0 ? std::rand() % r.random_max : 0);
            out.insert(i, n.str());
            #endif
        } else if (c != '\\' && i < out.size()) out[i] = c;
        if (c == '\\') escape = true;
    }
    std::string::size_type first = out.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    return out.substr(first, out.find_last_not_of(" \t\r\n") - first + 1);
}

}

bool tokenize(const std::string& line, std::vector<std::string>& tokens) {
    tokens.clear();
    std::string temp;
    bool quoted = false;
    for (std::string::size_type i = 0; i < line.size(); ++i) {
        char current = line[i];
        char previous = i ? line[i - 1] : '\0';
        char next = i + 1 < line.size() ? line[i + 1] : '\0';
        if (previous != '\\' && current == '"') {
            if (quoted) {
                std::string::size_type p = 0;
                while ((p = temp.find("\\n", p)) != std::string::npos) {
                    temp.replace(p, 2, "\n");
                    ++p;
                }
                tokens.push_back(temp);
                temp.clear();
                quoted = false;
            } else {
                if (!temp.empty()) tokens.push_back(temp);
                temp.clear();
                quoted = true;
            }
        } else if (!quoted && current == ' ') {
            if (!temp.empty()) tokens.push_back(temp);
            temp.clear();
        } else if (current != '\\' || next != '"') {
            temp += current;
        }
    }
    if (quoted) {
        tokens.clear();
        return false;
    }
    if (!temp.empty()) tokens.push_back(temp);
    return true;
}

bool evaluate_condition(const std::string& statement, const Variables& variables) {
    // Parse the operator before resolving variables containing spaces or symbols.
    std::string parts[4];
    std::string::size_type from = 0;
    for (int i = 0; i < 3; ++i) {
        std::string::size_type at = statement.find(' ', from);
        if (at == std::string::npos) return false;
        parts[i] = statement.substr(from, at - from);
        from = at + 1;
    }
    parts[3] = statement.substr(from);
    std::string left = parts[1], right = parts[3];
    if (!left.empty() && left[0] == '$') {
        Variables::const_iterator it = variables.find(left.substr(1));
        if (it != variables.end()) left = it->second;
    }
    if (!right.empty() && right[0] == '$') {
        Variables::const_iterator it = variables.find(right.substr(1));
        if (it != variables.end()) right = it->second;
    }
    if (parts[2] == "=") {
        if (parts[3] == "NULL")
            return !parts[1].empty() && parts[1][0] == '$' &&
                   variables.find(parts[1].substr(1)) == variables.end();
        return left == (parts[3] == "NOTHING" ? "" : right);
    }
    bool a_ok = false, b_ok = false;
    double a = number(left, a_ok), b = number(right, b_ok);
    return a_ok && b_ok && (parts[2] == "<" ? a < b : parts[2] == ">" && a > b);
}

// Parse COOL code
bool render(const std::string& source, Request& request) {
    std::vector<std::string> lines;
    std::string::size_type pos = 0;
    do {
        std::string::size_type end = source.find('\n', pos);
        lines.push_back(source.substr(pos, end == std::string::npos ? end : end - pos));
        if (end == std::string::npos) break;
        pos = end + 1;
    } while (true);

    std::vector<Branch> branches;
    bool active = true;
    bool looping = false;
    std::size_t loop_start = 0, loop_index = 0;
    std::string loop_name;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        ++request.line;
        std::string line = normalized(lines[i]);
        if (line.empty()) continue;
        if (starts(line, "<%cool")) { request.in_code = true; continue; }
        if (!request.in_code) {
            if (active) request.output += line + "\n";
            continue;
        }
        if (starts(line, "%>")) { request.in_code = false; continue; }
        // Consume structural tokens even inside an inactive branch.
        if (starts(line, "if ")) {
            bool matched = active && evaluate_condition(line, request.variables);
            branches.push_back(Branch(active, matched));
            active = matched;
            continue;
        }
        if (line == "else") {
            if (!branches.empty()) active = branches.back().parent && !branches.back().matched;
            continue;
        }
        if (line == "stopif") {
            if (!branches.empty()) { active = branches.back().parent; branches.pop_back(); }
            continue;
        }
        if (line == "stoploop") {
            if (looping) {
                ++loop_index;
                if (loop_index < request.arrays[loop_name].size()) {
                    request.variables["i"] = request.arrays[loop_name][loop_index];
                    i = loop_start;
                } else looping = false;
            }
            continue;
        }
        if (!active || starts(line, "//")) continue;
        std::vector<std::string> args;
        if (!tokenize(line, args)) return error(request, "Unterminated string");
        if (args.empty()) continue;
        if (starts(line, "include ")) {
            std::string path = line.substr(8), contents;
            if (!request.document_root.empty() && !path.empty() && path[0] != '/' &&
                !(path.size() > 1 && path[1] == ':'))
                path = request.document_root + "/" + path;
            if (!read_file(path, contents)) {
                error(request, "Cannot open " + line.substr(8));
                continue;
            }
            if (request.include_depth >= 64) return error(request, "Include nesting limit exceeded");
            ++request.include_depth;
            bool ok = render(contents, request);
            --request.include_depth;
            if (!ok && request.error.find("Unknown statement ") == std::string::npos) return false;
            request.in_code = true;
        } else if (starts(line, "echo ")) {
            request.output += argument(args, 1, request);
        } else if (starts(line, "$=")) {
            request.output += format(argument(args, 1, request), request);
        } else if (starts(line, "$")) {        // Array or variable
            std::string::size_type eq = line.find('=');
            if (eq == std::string::npos) return error(request, "Invalid argument for variable");
            if (eq && line[eq - 1] == '@' && eq + 1 < line.size() && line[eq+1] == '=') {
                std::string name = line.substr(1, eq - 2);
                for (std::string::size_type p = name.find(' '); p != std::string::npos; p = name.find(' '))
                    name.erase(p, 1);
                std::string raw = line.substr(eq + 2);
                std::string::size_type next = raw.find("@==");
                if (next != std::string::npos) raw.erase(next);
                std::string::size_type begin = raw.find_first_not_of(' ');
                raw = begin == std::string::npos ? "" : raw.substr(begin);
                std::string array_name = name;
                for (std::string::size_type p = array_name.find('|'); p != std::string::npos; p = array_name.find('|'))
                    array_name.erase(p, 1);
                if (request.arrays.count(array_name)) request.arrays[array_name].push_back(raw); // Insert into array
                request.variables.erase(name);
                request.variables[name] = format(raw, request);
                continue;
            }
            std::string name = line.substr(1, eq - 1), rhs = line.substr(eq + 1);
            std::string::size_type next_equals = rhs.find('=');
            if (next_equals != std::string::npos) rhs.erase(next_equals);
            for (std::string::size_type p = name.find(' '); p != std::string::npos; p = name.find(' '))
                name.erase(p, 1);
            std::string::size_type begin = rhs.find_first_not_of(' ');
            rhs = begin == std::string::npos ? "" : rhs.substr(begin);
            request.arrays.erase(name);
            request.variables.erase(name);
            if (!rhs.empty() && rhs[0] == '|') {
                std::string::size_type close = rhs.find('|', 1);
                std::string contents = rhs.substr(1, close == std::string::npos ? close : close - 1);
                std::vector<std::string>& items = request.arrays[name];
                std::string::size_type from = 0;
                do {
                    std::string::size_type comma = contents.find(',', from);
                    items.push_back(contents.substr(from, comma == std::string::npos ? comma : comma - from));
                    if (comma == std::string::npos) break;
                    from = comma + 1;
                } while (true);
            } else {
                // Variable -> Variable
                Variables::const_iterator found = rhs.empty() || rhs[0] != '$' ?
                    request.variables.end() : request.variables.find(rhs.substr(1));
                request.variables[name] = found == request.variables.end() ? rhs : found->second;
            }
        } else if (starts(line, "foreach ")) {
            // Check for argument
            // Check if it's a variable
            if (args.size() < 2 || args[1].empty() || args[1][0] != '$')
                return error(request, "Variable expected");
            loop_name = args[1].substr(1);
            Arrays::iterator array = request.arrays.find(loop_name);
            if (array == request.arrays.end()) return error(request, "Not an array");
            if (looping) return error(request, "Nested foreach loops are not supported");
            if (!array->second.empty()) {
                looping = true;
                loop_start = i;
                loop_index = 0;
                request.variables["i"] = array->second[0];
            }
        } else if (starts(line, "existing ")) {
            // This is a special keyword that is used to check if a variable exists
            // Remove the $ from the name
            // Check if a string is a variable name
            if (args.size() > 1 && !args[1].empty() && args[1][0] == '$')
                request.variables["_EXISTS"] = request.variables.count(args[1].substr(1)) ? "true" : "false";
        } else {
            if (!execute_keyword(line, args, request)) return false;
        }
    }
    return true;
}

}
