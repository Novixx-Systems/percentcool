// copyright (c) 2023 Novixx Systems
#include "parser.h"
#include "web.h"

#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iostream>
#include <string>

#ifdef __WATCOMC__
#include <stdio.h>
#endif

#ifdef _WIN32
#include <direct.h>
#define pc_chdir _chdir
#define pc_getcwd _getcwd
#define pc_mkdir(path) _mkdir(path)
#else
#include <unistd.h>
#include <sys/stat.h>
#define pc_chdir chdir
#define pc_getcwd getcwd
#define pc_mkdir(path) mkdir(path, 0777)
#endif

namespace {
std::string utc(const char* fmt) {
    std::time_t now = std::time(0);
    std::tm* t = std::gmtime(&now);
    char out[64];
    return t && std::strftime(out, sizeof(out), fmt, t) ? out : "";
}
}

int main(int argc, char** argv) {
    std::srand(static_cast<unsigned int>(std::time(0)));
    if (argc > 1) {
        std::string source;
        if (percentcool::read_file(argv[1], source)) {
            percentcool::Request r;
            r.log_errors = true;
            r.variables["_TIME"] = utc("%I:%M:%S");
            r.variables["_DATE"] = utc("%Y-%m-%d");
            bool ok = percentcool::render(source, r);
#ifdef __WATCOMC__
            printf("%s\n", r.output.c_str());
#else
            std::cout << r.output << "\n";
#endif
            return ok ? 0 : 1;
        }
    }

    std::string url="http://*:8000/", cwd, socket_path="/run/percentcool/percentcool.sock";
    bool fastcgi=false;
    // Check for file .cfg
    std::ifstream config("cool.cfg");
    std::string line;
#ifdef __WATCOMC__
    char buf[256];
    while (config.getline(buf, sizeof(buf))) {
        line = buf;
        if (!line.empty() && line[line.size()-1]=='\r') line.erase(line.size()-1);
        if (line.find("url=")==0) url=line.substr(4);
        else if (line.find("fastcgi=")==0) fastcgi=line.substr(8)=="true";
        else if (line.find("cwd=")==0) cwd=line.substr(4);
        else if (line.find("fastcgi_socket=")==0) socket_path=line.substr(15);
    }
    if (!cwd.empty() && pc_chdir(cwd.c_str()) != 0) { printf("Cannot change directory to %s\n", cwd.c_str()); return 1; }
#else
    while (std::getline(config,line)) {
        if (!line.empty() && line[line.size()-1]=='\r') line.erase(line.size()-1);
        if (line.compare(0,4,"url=")==0) url=line.substr(4);
        else if (line.compare(0,8,"fastcgi=")==0) fastcgi=line.substr(8)=="true";
        else if (line.compare(0,4,"cwd=")==0) cwd=line.substr(4);
        else if (line.compare(0,15,"fastcgi_socket=")==0) socket_path=line.substr(15);
    }
    if (!cwd.empty() && pc_chdir(cwd.c_str()) != 0) { std::cerr << "Cannot change directory to " << cwd << "\n"; return 1; }
#endif
    pc_mkdir("www");
    pc_mkdir("sessions");
    char current[4096];
    if (!pc_getcwd(current,sizeof(current))) { std::cerr << "Cannot determine working directory\n"; return 1; }
    std::string sessions=std::string(current)+"/sessions";
    if (pc_chdir("www") != 0) { std::cerr << "Cannot enter www directory\n"; return 1; }
    std::cout << "percentCool version 1.4-dev" << std::endl;
    if (fastcgi) {
#ifndef _WIN32
        if (socket_path == "/run/percentcool/percentcool.sock") {
            struct stat info;
            if (stat("/run/percentcool", &info) != 0 && pc_mkdir("/run/percentcool") != 0) {
                std::cerr << "Cannot create /run/percentcool\n";
                return 1;
            }
        }
#endif
        return percentcool::serve_fastcgi(socket_path,sessions);
    }
    return percentcool::serve_http(url,sessions);
}
