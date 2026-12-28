#ifndef PERCENTCOOL_WEB_H
#define PERCENTCOOL_WEB_H

#include "parser.h"

namespace percentcool {
struct WebRequest {
    std::string path, query, method, host, user_agent, content_type, body, cookie;
    std::string document_root, script_filename;
    std::string session_directory;
};
struct WebResponse {
    int status;
    std::string content_type, body, cookie;
    WebResponse() : status(200), content_type("text/plain") {}
};
void process_request(const WebRequest& request, WebResponse& response);
int serve_http(const std::string& url, const std::string& session_directory);
int serve_fastcgi(const std::string& socket_path, const std::string& session_directory);
}
#endif
