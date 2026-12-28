#include "web.h"
#include "platform.h"

#include <cctype>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iostream>
#include <sstream>

#ifdef _WIN32
#include <windows.h>
#else
#include <limits.h>
#include <stdlib.h>
#endif

namespace percentcool {
namespace {
void form(const std::string& data, const std::string& prefix, Request& r) {
    // https://stackoverflow.com/questions/5197579/getting-form-data-from-httplistenerrequest
    std::string::size_type start = 0;
    while (start <= data.size()) {
        std::string::size_type end = data.find('&', start);
        std::string part = data.substr(start, end == std::string::npos ? end : end-start);
        std::string::size_type equal = part.find('=');
        if (equal != std::string::npos) {
            std::string key = part.substr(0, equal);
            std::string value = url_decode(part.substr(equal + 1));
            if (prefix == "url.") { key = url_decode(key); value = url_decode(value); }
            key = prefix + key;
            if (prefix == "url." && r.variables.count(key)) r.variables[key] += "," + value;
            else r.variables[key] = value;
        }
        if (end == std::string::npos) break;
        start = end + 1;
    }
}
void multipart(const WebRequest& web, Request& r) {
    std::string::size_type b = web.content_type.find("boundary=");
    if (b == std::string::npos) return;
    std::string boundary = web.content_type.substr(b + 9);
    std::string::size_type semicolon = boundary.find(';');
    if (semicolon != std::string::npos) boundary.erase(semicolon);
    if (boundary.size() >= 2 && boundary[0] == '"' && boundary[boundary.size()-1] == '"')
        boundary = boundary.substr(1, boundary.size()-2);
    if (boundary.empty()) return;
    boundary = "--" + boundary;
    std::string::size_type pos = 0;
    while ((pos = web.body.find(boundary, pos)) != std::string::npos) {
        pos += boundary.size();
#ifdef __WATCOMC__
        if (web.body.find("--", pos) == 0) break; // End of multipart
        if (web.body.find("\r\n", pos) != 0) break; // Expect CRLF after boundary
#else
        if (web.body.compare(pos, 2, "--") == 0) break;
        if (web.body.compare(pos, 2, "\r\n") != 0) break;
#endif
        pos += 2;
        std::string::size_type head_end = web.body.find("\r\n\r\n", pos);
        if (head_end == std::string::npos) break;
        std::string headers = web.body.substr(pos, head_end-pos);
        std::string::size_type name = headers.find("name=\"");
        std::string::size_type end = web.body.find("\r\n" + boundary, head_end+4);
        if (name == std::string::npos || end == std::string::npos) break;
        name += 6;
        std::string::size_type name_end = headers.find('"', name);
        if (name_end == std::string::npos) break;
        std::string key = headers.substr(name, name_end-name);
        std::string data = web.body.substr(head_end+4, end-(head_end+4));
        if (headers.find("filename=\"") != std::string::npos) {
            // Upload file
            // I literally tried A LOT of different ways to do this, and then I found this on StackOverflow lmfaoooooooo
            unsigned char random[14];
            if (!random_bytes(random, sizeof(random))) { error(r, "Secure upload filename randomness unavailable"); return; }
            std::string filename = "atm_";
            filename += static_cast<char>('1' + random[0] % 9);
            for (std::size_t i=1; i<sizeof(random); ++i) filename += static_cast<char>('0' + random[i] % 10);
            filename += ".aks";
            if (!write_new_file(filename, data)) { error(r, "Cannot save upload"); return; } // Save it
            r.variables["post." + key] = filename;
        } else r.variables["post." + key] = data;
        pos = end + 2;
    }
}
std::string cookie_value(const std::string& cookies, const std::string& key) {
    std::string::size_type p=0;
    while (p<cookies.size()) {
        while (p<cookies.size() && (cookies[p]==' ' || cookies[p]==';')) ++p;
        std::string::size_type end = cookies.find(';', p);
        std::string part = cookies.substr(p, end == std::string::npos ? end : end-p);
        std::string::size_type eq = part.find('=');
        // Ignore malformed cookies
        if (eq != std::string::npos && part.substr(0,eq)==key) return part.substr(eq+1);
        if (end == std::string::npos) break;
        p=end+1;
    }
    return "";
}
bool safe_relative(const std::string& path) {
    if (path.find('\0') != std::string::npos || path.find('\\') != std::string::npos || path.find(':') != std::string::npos) return false;
    std::string::size_type start = 0;
    while (start <= path.size()) {
        std::string::size_type end=path.find('/',start);
        if (path.substr(start, end == std::string::npos ? end : end-start) == "..") return false;
        if (end == std::string::npos) break;
        start=end+1;
    }
    return true;
}
bool canonical(const std::string& path, std::string& result) {
#ifdef _WIN32
    char buffer[MAX_PATH];
    DWORD len = GetFullPathNameA(path.c_str(), MAX_PATH, buffer, 0);
    if (!len || len >= MAX_PATH) return false;
    result.assign(buffer, len);
    for (std::size_t i=0; i<result.size(); ++i) {
        if (result[i] == '\\') result[i] = '/';
        result[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(result[i])));
    }
    return true;
#else
    char buffer[PATH_MAX];
    if (!realpath(path.c_str(), buffer)) return false;
    result = buffer;
    return true;
#endif
}
bool inside(const std::string& root, const std::string& path) {
    std::string r, p;
    if (!canonical(root, r) || !canonical(path, p)) return false;
    if (r == p) return true;
    if (r[r.size()-1] != '/') r += '/';
#ifdef __WATCOMC__
    return p.size() > r.size() && p.find(r) == 0;
#else
    return p.size() > r.size() && p.compare(0, r.size(), r) == 0;
#endif
}
std::string utc(const char* fmt) {
    std::time_t now = std::time(0);
    std::tm* t = std::gmtime(&now);
    char out[64];
    return t && std::strftime(out, sizeof(out), fmt, t) ? out : "";
}
}

void process_request(const WebRequest& web, WebResponse& response) {
    // Print out some info about the request
    static unsigned long request_count = 0;
#ifndef __WATCOMC__
    std::cout << "Request #: " << ++request_count << "\n" << web.path << "\n"
              << web.method << "\n" << web.host << "\n" << web.user_agent << "\n\n";
#endif
    static const char not_found[] = "<!DOCTYPE><html>  <body>    <p>HTTP 404 NOT Found</p>  </body></html>";
    std::string path = url_decode(web.path);
    while (!path.empty() && path[0] == '/') path.erase(0,1);
    if (!safe_relative(path)) { response.status=400; response.body="Bad Request"; return; }
    std::string root = web.document_root.empty() ? "." : web.document_root;
    std::string file = web.script_filename.empty() ? root + "/" + path : web.script_filename;
    if (!web.script_filename.empty() && !inside(root, file)) {
        response.status=403; response.body="Forbidden"; return;
    }
    std::string data;
    if (!inside(root, file) || !read_file(file, data)) {
        file = root + "/" + path + "/index.cool";
        if (!inside(root, file) || !read_file(file, data)) {
            file = root + "/" + path + "/index.html";
            if (!inside(root, file) || !read_file(file, data)) {
                response.body=not_found; return;
            }
        }
    }
    std::string::size_type dot = file.find_last_of('.');
    std::string ext = dot == std::string::npos ? "" : file.substr(dot+1);
    if (ext == "html" || ext == "cool") {
        Request r;
        r.log_errors = true;
        r.document_root = web.document_root;
        r.session_directory = web.session_directory;
        r.session_id = cookie_value(web.cookie, "session");
        r.variables["_TIME"] = utc("%I:%M:%S");
        r.variables["_DATE"] = utc("%Y-%m-%d");
        form(web.query, "url.", r);
        // Get post request into variable
        if (web.content_type.find("multipart/form-data;") != std::string::npos) multipart(web, r);
        else form(web.body, "post.", r);
        if (r.error.empty()) render(data, r);
        response.body = r.output;
        response.cookie = r.response_cookie;
        response.content_type = "text/html";
    } else {
        response.body = data;
        if (ext == "png") response.content_type="image/png";
        else if (ext == "jpg" || ext == "jpeg") response.content_type="image/jpeg";
        else if (ext == "mp3") response.content_type="audio/mpeg";
        else if (ext == "exe" || ext == "zip" || ext == "7z" || ext == "rar" || ext == "apk" || ext == "dll") response.content_type="application/octet-stream";
    }
}
}
