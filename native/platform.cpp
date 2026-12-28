#include "platform.h"
#include <cstdio>

#ifdef _WIN32
#include <windows.h>
#include <fcntl.h>
#include <io.h>
#include <sys/stat.h>
#ifdef PERCENTCOOL_WIN_CRYPT
#include <wincrypt.h>
#endif
#else
#include <dirent.h>
#include <fstream>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace percentcool {
bool directory_entries(const std::string& path, std::vector<std::string>& entries) {
    if (path.empty()) return false;
    std::vector<std::string> files;
#ifdef _WIN32
    std::string pattern = path + "\\*";
    WIN32_FIND_DATAA data;
    HANDLE handle = FindFirstFileA(pattern.c_str(), &data);
    if (handle == INVALID_HANDLE_VALUE) return false;
    do {
        std::string name = data.cFileName;
        if (name != "." && name != "..") {
            std::string full = path + (path[path.size()-1] == '/' || path[path.size()-1] == '\\' ? "" : "\\") + name;
            if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) entries.push_back(full);
            else files.push_back(full);
        }
    } while (FindNextFileA(handle, &data));
    FindClose(handle);
    return true;
#else
    DIR* dir = opendir(path.c_str());
    if (!dir) return false;
    struct dirent* item;
    while ((item = readdir(dir)) != 0) {
        std::string name = item->d_name;
        if (name != "." && name != "..") {
            std::string full = path + (path[path.size()-1] == '/' ? "" : "/") + name;
            struct stat info;
            if (stat(full.c_str(), &info) == 0 && S_ISDIR(info.st_mode)) entries.push_back(full);
            else files.push_back(full);
        }
    }
    closedir(dir);
    entries.insert(entries.end(), files.begin(), files.end());
    return true;
#endif
}

bool random_bytes(unsigned char* data, unsigned int length) {
#if defined(_WIN32) && defined(PERCENTCOOL_WIN_CRYPT)
    HCRYPTPROV provider = 0;
    if (!CryptAcquireContext(&provider, 0, 0, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT)) return false;
    bool ok = CryptGenRandom(provider, length, data) != 0;
    CryptReleaseContext(provider, 0);
    return ok;
#elif defined(_WIN32)
    (void)data; (void)length;
    return false;
#else
    std::ifstream random("/dev/urandom", std::ios::binary);
    if (!random) return false;
    random.read(reinterpret_cast<char*>(data), length);
    return random.good();
#endif
}
bool write_new_file(const std::string& path, const std::string& data) {
#ifdef _WIN32
    int file = _open(path.c_str(), _O_CREAT | _O_EXCL | _O_WRONLY | _O_BINARY, _S_IREAD | _S_IWRITE);
#else
    int file = open(path.c_str(), O_CREAT | O_EXCL | O_WRONLY, 0600);
#endif
    if (file < 0) return false;
    std::size_t offset = 0;
    bool ok = true;
    while (offset < data.size()) {
        unsigned int chunk = static_cast<unsigned int>(data.size() - offset > 32768 ? 32768 : data.size() - offset);
#ifdef _WIN32
        int n = _write(file, data.data() + offset, chunk);
#else
        int n = static_cast<int>(write(file, data.data() + offset, chunk));
#endif
        if (n <= 0) { ok = false; break; }
        offset += static_cast<std::size_t>(n);
    }
#ifdef _WIN32
    if (_close(file) != 0) ok = false;
#else
    if (close(file) != 0) ok = false;
#endif
    if (!ok) std::remove(path.c_str());
    return ok;
}
}
