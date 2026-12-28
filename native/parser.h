#ifndef PERCENTCOOL_NATIVE_PARSER_H
#define PERCENTCOOL_NATIVE_PARSER_H

#include <map>
#include <string>
#include <vector>

namespace percentcool {

struct Variables : std::map<std::string, std::string> {
    std::vector<std::string> slots;
    std::vector<bool> occupied;
    std::vector<std::size_t> free_slots;

    std::string& operator[](const std::string& key) {
        if (find(key) == end()) {
            if (free_slots.empty()) {
                slots.push_back(key);
                occupied.push_back(true);
            } else {
                std::size_t slot = free_slots.back();
                free_slots.pop_back();
                slots[slot] = key;
                occupied[slot] = true;
            }
        }
        return std::map<std::string, std::string>::operator[](key);
    }

    std::size_t erase(const std::string& key) {
        if (find(key) == end()) return 0;
        for (std::size_t i = 0; i < slots.size(); ++i) {
            if (occupied[i] && slots[i] == key) {
                occupied[i] = false;
                free_slots.push_back(i);
                break;
            }
        }
        return std::map<std::string, std::string>::erase(key);
    }
};
typedef std::map<std::string, std::vector<std::string> > Arrays;

struct Request {
    Variables variables;
    Arrays arrays;
    std::string output;
    std::string error;
    std::string document_root;
    std::string session_directory;
    std::string session_id;
    std::string response_cookie;
    std::string database_host, database_name, database_user, database_password;
    unsigned long line;
    bool in_code;
    bool log_errors;
    unsigned int include_depth;
    int random_max;

    Request() : session_directory("sessions"), line(0), in_code(false), log_errors(false),
                include_depth(0), random_max(0) {}
};

bool tokenize(const std::string& line, std::vector<std::string>& tokens);
bool evaluate_condition(const std::string& statement, const Variables& variables);
bool render(const std::string& source, Request& request);
bool execute_keyword(const std::string& line, const std::vector<std::string>& args, Request& request);
std::string argument(const std::vector<std::string>& args, std::size_t index, const Request& request);
bool error(Request& request, const std::string& message);
std::string url_decode(const std::string& text);
bool read_file(const std::string& path, std::string& data);
bool is_multiple_of(int source, int multiple);

}
#endif
