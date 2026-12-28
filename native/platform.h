#ifndef PERCENTCOOL_PLATFORM_H
#define PERCENTCOOL_PLATFORM_H

#include <string>
#include <vector>

namespace percentcool {
bool directory_entries(const std::string& path, std::vector<std::string>& entries);
bool random_bytes(unsigned char* data, unsigned int length);
bool write_new_file(const std::string& path, const std::string& data);
}
#endif
