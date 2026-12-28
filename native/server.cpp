#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#endif
#include "web.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <iostream>
#include <map>
#include <sstream>

#ifdef _WIN32
#include <winsock.h>
typedef SOCKET Socket;
const Socket bad_socket = INVALID_SOCKET;
#define socket_close closesocket
#else
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <unistd.h>
#include <signal.h>
#ifdef PERCENTCOOL_FASTCGI
#include <sys/un.h>
#include <sys/stat.h>
#endif
typedef int Socket;
const Socket bad_socket = -1;
#define socket_close close
#endif

#ifdef __WATCOMC__
#include <strstream>
#include <stdio.h>
#endif

namespace percentcool
{
    namespace
    {
        const std::size_t max_request = 16U * 1024U * 1024U;
        bool sockets_init()
        {
#ifdef _WIN32
            WSADATA data;
            if (WSAStartup(MAKEWORD(1, 1), &data) != 0)
                return false;
            if (LOBYTE(data.wVersion) != 1 || HIBYTE(data.wVersion) != 1)
            {
                WSACleanup();
                return false;
            }
            return true;
#else
            signal(SIGPIPE, SIG_IGN);
            return true;
#endif
        }
        bool send_all(Socket s, const std::string &data)
        {
            std::size_t p = 0;
            while (p < data.size())
            {
                int n = send(s, data.data() + p, static_cast<int>(std::min(data.size() - p, static_cast<std::size_t>(32768))), 0);
                if (n <= 0)
                    return false;
                p += n;
            }
            return true;
        }
#if !defined(_WIN32) && defined(PERCENTCOOL_FASTCGI)
        bool read_exact(Socket s, std::string &out, std::size_t len)
        {
            char buf[4096];
            out.clear();
            while (out.size() < len)
            {
                int n = recv(s, buf, static_cast<int>(std::min(len - out.size(), sizeof(buf))), 0);
                if (n <= 0)
                    return false;
                out.append(buf, n);
            }
            return true;
        }
#endif
        std::string lower(std::string s)
        {
            for (std::size_t i = 0; i < s.size(); ++i)
                s[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(s[i])));
            return s;
        }
        std::string trim(const std::string &s)
        {
            std::string::size_type b = s.find_first_not_of(" \t\r\n");
            if (b == std::string::npos)
                return "";
            return s.substr(b, s.find_last_not_of(" \t\r\n") - b + 1);
        }
        std::string reason(int status)
        {
            if (status == 400)
                return "Bad Request";
            if (status == 403)
                return "Forbidden";
            if (status == 404)
                return "Not Found";
            if (status == 413)
                return "Payload Too Large";
            if (status == 501)
                return "Not Implemented";
            if (status == 500)
                return "Internal Server Error";
            return "OK";
        }
        std::string headers(const WebResponse &r, bool cgi)
        {
#ifdef __WATCOMC__
            std::ostrstream o;
#else
            std::ostringstream o;
#endif
            if (cgi)
                o << "Status: ";
            else
                o << "HTTP/1.1 ";
            // o << r.status << ' ' << reason(r.status) << "\r\nContent-Type: " << r.content_type
#ifdef __WATCOMC__
            o << r.status;
            o << ' ';
            o << const_cast<char *>(reason(r.status).c_str());
            o << "\r\nContent-Length: " << r.body.size() << "\r\n";
            o << "Content-Type: ";
            o << const_cast<char *>(r.content_type.c_str()) << "\r\n";
#else
            o << r.status << ' ' << reason(r.status) << "\r\nContent-Length: " << r.body.size() << "\r\n";
            o << "Content-Type: " << r.content_type << "\r\n";
#endif
            if (!r.cookie.empty())
            {
                o << "Set-Cookie: ";
#ifdef __WATCOMC__
                o << const_cast<char *>(r.cookie.c_str());
#else
                o << r.cookie;
#endif
                o << "\r\n";
            }
            if (!cgi)
                o << "Connection: close\r\n";
            o << "\r\n";
#ifdef __WATCOMC__
            return std::string(o.str(), o.pcount());
#else
            return o.str();
#endif
        }
        void process_safely(const WebRequest &request, WebResponse &response)
        {
            try
            {
                process_request(request, response);
            }
            catch (const std::exception &ex)
            {
                std::cerr << "Request failed: " << ex.what() << "\n";
                response.status = 500;
                response.content_type = "text/plain";
                response.body = "Internal Server Error";
            }
            catch (...)
            {
                std::cerr << "Request failed\n";
                response.status = 500;
                response.content_type = "text/plain";
                response.body = "Internal Server Error";
            }
        }
        void http_client(Socket client, const std::string &sessions)
        {
            std::string data;
            char buffer[4096];
            std::string::size_type end = std::string::npos;
            WebResponse response;
            while ((end = data.find("\r\n\r\n")) == std::string::npos)
            {
                int n = recv(client, buffer, sizeof(buffer), 0);
                if (n <= 0)
                    return;
                data.append(buffer, n);
                if (data.size() > 65536)
                {
                    response.status = 413;
                    response.body = "Headers too large";
                    send_all(client, headers(response, false) + response.body);
                    return;
                }
            }
            std::string first, method, uri, version;
#ifdef __WATCOMC__
            std::string::size_type first_end = data.find('\n');
            if (first_end == std::string::npos || first_end > end)
                first_end = end;
            first = data.substr(0, first_end);
            std::string *fields[] = {&method, &uri, &version};
            std::string::size_type pos = 0;
            for (int i = 0; i < 3; ++i)
            {
                pos = first.find_first_not_of(" \t\r\n\v\f", pos);
                if (pos == std::string::npos)
                    break;
                std::string::size_type next = first.find_first_of(" \t\r\n\v\f", pos);
                *fields[i] = first.substr(pos, next == std::string::npos ? next : next - pos);
                if (next == std::string::npos)
                    break;
                pos = next;
            }
            std::string::size_type header_pos = first_end < end ? first_end + 1 : end;
#else
            std::istringstream input(data.substr(0, end));
            std::getline(input, first);
            std::istringstream request_line(first);
            request_line >> method >> uri >> version;
#endif
#ifdef __WATCOMC__
            if (method.empty() || uri.empty() || version.find("HTTP/") != 0 || uri[0] != '/')
#else
            if (method.empty() || uri.empty() || version.compare(0, 5, "HTTP/") != 0 || uri[0] != '/')
#endif
            {
                response.status = 400;
                response.body = "Bad Request";
                send_all(client, headers(response, false) + response.body);
                return;
            }
            std::map<std::string, std::string> h;
            std::string line;
#ifdef __WATCOMC__
            while (header_pos < end)
            {
                std::string::size_type next = data.find('\n', header_pos);
                if (next == std::string::npos || next > end)
                    next = end;
                line = data.substr(header_pos, next - header_pos);
                header_pos = next < end ? next + 1 : end;
#else
            while (std::getline(input, line))
            {
#endif
                std::string::size_type colon = line.find(':');
                if (colon != std::string::npos)
                    h[lower(trim(line.substr(0, colon)))] = trim(line.substr(colon + 1));
            }
            if (h.count("transfer-encoding"))
            {
                response.status = 501;
                response.body = "Transfer-Encoding unsupported";
                send_all(client, headers(response, false) + response.body);
                return;
            }
            unsigned long length = 0;
            if (h.count("content-length"))
            {
                char *tail = 0;
                length = std::strtoul(h["content-length"].c_str(), &tail, 10);
                if (!tail || *tail || h["content-length"].empty() || h["content-length"][0] == '-')
                {
                    response.status = 400;
                    response.body = "Invalid Content-Length";
                    send_all(client, headers(response, false) + response.body);
                    return;
                }
            }
            if (length > max_request)
            {
                response.status = 413;
                response.body = "Body too large";
                send_all(client, headers(response, false) + response.body);
                return;
            }
            WebRequest web;
            std::string::size_type q = uri.find('?');
            web.path = uri.substr(0, q);
            if (q != std::string::npos)
                web.query = uri.substr(q + 1);
            web.method = method;
            web.host = h["host"];
            web.user_agent = h["user-agent"];
            web.content_type = h["content-type"];
            web.cookie = h["cookie"];
            web.session_directory = sessions;
            web.body = data.substr(end + 4, length);
            while (web.body.size() < length)
            {
                int n = recv(client, buffer, static_cast<int>(std::min(static_cast<std::size_t>(length) - web.body.size(), sizeof(buffer))), 0);
                if (n <= 0)
                    return;
                web.body.append(buffer, n);
            }
            process_safely(web, response);
            // Write the response info
            // Write out to the response stream (asynchronously), then close it
            send_all(client, headers(response, false) + (method == "HEAD" ? "" : response.body));
        }

#if !defined(_WIN32) && defined(PERCENTCOOL_FASTCGI)
        struct FcgiState
        {
            bool keep;
            std::string params, body;
            FcgiState() : keep(false) {}
        };
        bool fcgi_record(Socket s, unsigned char type, unsigned int id, const std::string &body)
        {
            if (body.size() > 65535)
                return false;
            char h[8] = {1, static_cast<char>(type), static_cast<char>(id >> 8), static_cast<char>(id),
                         static_cast<char>(body.size() >> 8), static_cast<char>(body.size()), 0, 0};
            return send_all(s, std::string(h, 8) + body);
        }
        bool fcgi_end(Socket s, unsigned int id, unsigned char status)
        {
            char b[8] = {0, 0, 0, 0, static_cast<char>(status), 0, 0, 0};
            return fcgi_record(s, 3, id, std::string(b, 8));
        }
        bool fcgi_length(const std::string &data, std::size_t &p, std::size_t &n)
        {
            if (p >= data.size())
                return false;
            unsigned int b = static_cast<unsigned char>(data[p++]);
            if (!(b & 128))
            {
                n = b;
                return true;
            }
            if (data.size() - p < 3)
                return false;
            n = ((b & 127U) << 24) | (static_cast<unsigned char>(data[p]) << 16) |
                (static_cast<unsigned char>(data[p + 1]) << 8) | static_cast<unsigned char>(data[p + 2]);
            p += 3;
            return true;
        }
        bool fcgi_params(const std::string &data, std::map<std::string, std::string> &params)
        {
            std::size_t p = 0, n, v;
            while (p < data.size())
            {
                if (!fcgi_length(data, p, n) || !fcgi_length(data, p, v) || n > data.size() - p || v > data.size() - p - n)
                    return false;
                std::string key = data.substr(p, n);
                p += n;
                params[key] = data.substr(p, v);
                p += v;
            }
            return true;
        }
        void fcgi_client(Socket client, const std::string &sessions)
        {
            std::map<unsigned int, FcgiState> requests;
            for (;;)
            {
                std::string h, body, padding;
                if (!read_exact(client, h, 8))
                    return;
                unsigned int type = static_cast<unsigned char>(h[1]), id = (static_cast<unsigned char>(h[2]) << 8) | static_cast<unsigned char>(h[3]);
                unsigned int len = (static_cast<unsigned char>(h[4]) << 8) | static_cast<unsigned char>(h[5]);
                if (!read_exact(client, body, len) || !read_exact(client, padding, static_cast<unsigned char>(h[6])))
                    return;
                if (static_cast<unsigned char>(h[0]) != 1)
                    continue;
                if (type == 9)
                {
                    std::map<std::string, std::string> keys;
                    fcgi_params(body, keys);
                    std::string out;
                    const char *names[] = {"FCGI_MAX_CONNS", "FCGI_MAX_REQS", "FCGI_MPXS_CONNS"};
                    for (int i = 0; i < 3; ++i)
                        if (keys.count(names[i]))
                        {
                            std::string k = names[i], v = i == 2 ? "0" : "100";
                            out += static_cast<char>(k.size());
                            out += static_cast<char>(v.size());
                            out += k;
                            out += v;
                        }
                    if (!fcgi_record(client, 10, 0, out))
                        return;
                }
                else if (type == 1 && id && body.size() >= 8)
                {
                    bool keep = (body[2] & 1) != 0;
                    if ((static_cast<unsigned char>(body[0]) << 8 | static_cast<unsigned char>(body[1])) != 1)
                    {
                        if (!fcgi_end(client, id, 3) || !keep)
                            return;
                    }
                    else if (!requests.empty())
                    {
                        if (!fcgi_end(client, id, 1))
                            return;
                    }
                    else
                    {
                        requests[id] = FcgiState();
                        requests[id].keep = keep;
                    }
                }
                else if (requests.count(id))
                {
                    FcgiState &state = requests[id];
                    if (type == 2)
                    {
                        bool keep = state.keep;
                        requests.erase(id);
                        if (!fcgi_end(client, id, 0) || !keep)
                            return;
                    }
                    else if (type == 4 || type == 5)
                    {
                        std::string &target = type == 4 ? state.params : state.body;
                        if (body.size() > max_request - target.size())
                            return;
                        target += body;
                        if (type == 5 && body.empty())
                        {
                            std::map<std::string, std::string> params;
                            if (!fcgi_params(state.params, params))
                                return;
                            WebRequest web;
                            web.path = params["DOCUMENT_URI"];
                            std::string uri = params["REQUEST_URI"];
                            if (web.path.empty())
                                web.path = uri.substr(0, uri.find('?'));
                            if (web.path.empty())
                                web.path = params["SCRIPT_NAME"];
                            web.query = params["QUERY_STRING"];
                            if (web.query.empty() && uri.find('?') != std::string::npos)
                                web.query = uri.substr(uri.find('?') + 1);
                            web.method = params["REQUEST_METHOD"];
                            web.host = params["HTTP_HOST"];
                            if (web.host.empty())
                                web.host = params["SERVER_NAME"];
                            web.user_agent = params["HTTP_USER_AGENT"];
                            web.content_type = params["CONTENT_TYPE"];
                            web.cookie = params["HTTP_COOKIE"];
                            web.body = state.body;
                            web.document_root = params["DOCUMENT_ROOT"];
                            web.script_filename = params["SCRIPT_FILENAME"];
                            const std::string proxy = "proxy:fcgi://";
#ifdef __WATCOMC__
                            if (web.script_filename.find(proxy) == 0)
#else
                            if (web.script_filename.compare(0, proxy.size(), proxy) == 0)
#endif
                            {
                                std::size_t p = web.script_filename.find('/', proxy.size());
                                if (p != std::string::npos)
                                    web.script_filename = web.script_filename.substr(p);
                            }
                            web.session_directory = sessions;
                            WebResponse response;
                            if (web.document_root.empty() || web.document_root[0] != '/' ||
                                (!web.script_filename.empty() && web.script_filename[0] != '/'))
                            {
                                response.status = 500;
                                response.body = "FastCGI paths must be absolute";
                            }
                            else
                                process_safely(web, response);
                            std::string output = headers(response, true) + response.body;
                            for (std::size_t p = 0; p < output.size(); p += 65535)
                                if (!fcgi_record(client, 6, id, output.substr(p, 65535)))
                                    return;
                            if (!fcgi_record(client, 6, id, ""))
                                return;
                            bool keep = state.keep;
                            requests.erase(id);
                            if (!fcgi_end(client, id, 0) || !keep)
                                return;
                        }
                    }
                }
                else if (type != 9)
                {
                    std::string unknown(8, '\0');
                    unknown[0] = static_cast<char>(type);
                    if (!fcgi_record(client, 11, 0, unknown))
                        return;
                }
            }
        }
#endif
    }

    // Create a Http server and start listening for incoming connections
    int serve_http(const std::string &url, const std::string &sessions)
    {
#ifdef __WATCOMC__
        if (url.find("http://") != 0)
#else
        if (url.compare(0, 7, "http://") != 0)
#endif
        {
            std::cerr << "Only http:// server URLs are supported; TLS server support is unavailable\n";
            return 1;
        }
        std::string address = url.substr(7);
        std::string::size_type slash = address.find('/');
        if (slash != std::string::npos && address.substr(slash) != "/")
        {
            std::cerr << "HTTP URL path prefixes are unsupported\n";
            return 1;
        }
        if (slash != std::string::npos)
            address.erase(slash);
        std::string::size_type colon = address.rfind(':');
        if (colon == std::string::npos)
        {
            std::cerr << "HTTP URL must specify a port\n";
            return 1;
        }
        std::string host = address.substr(0, colon), porttext = address.substr(colon + 1);
        char *tail = 0;
        long port = std::strtol(porttext.c_str(), &tail, 10);
        if (!tail || *tail || port < 1 || port > 65535 || !sockets_init())
        {
            std::cerr << "Invalid URL or socket initialization failed\n";
            return 1;
        }
        Socket listener = socket(AF_INET, SOCK_STREAM, 0);
        if (listener == bad_socket)
        {
            std::cerr << "Socket creation failed\n";
            return 1;
        }
        int reuse = 1;
        setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char *>(&reuse), sizeof(reuse));
        sockaddr_in addr;
        std::memset(&addr, 0, sizeof(addr));
        addr.sin_family = AF_INET;
        addr.sin_port = htons(static_cast<unsigned short>(port));
        if (host == "*" || host == "+" || host.empty())
            addr.sin_addr.s_addr = htonl(INADDR_ANY);
        else
        {
            hostent *ent = gethostbyname(host.c_str());
            if (!ent || ent->h_addrtype != AF_INET)
            {
                std::cerr << "Cannot resolve listen address\n";
                socket_close(listener);
                return 1;
            }
            std::memcpy(&addr.sin_addr, ent->h_addr_list[0], sizeof(addr.sin_addr));
        }
        if (bind(listener, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) || listen(listener, 16))
        {
            std::cerr << "Cannot bind or listen\n";
            socket_close(listener);
            return 1;
        }
#ifdef __WATCOMC__
        printf("Waiting for connections on %s\n", url.c_str());
#else
        std::cout << "Waiting for connections on " << url << std::endl;
#endif
        // Handle requests
        for (;;)
        {
            Socket client = accept(listener, 0, 0);
            if (client == bad_socket)
            {
                std::cerr << "Accept failed\n";
                break;
            }
            http_client(client, sessions);
            socket_close(client);
        }
        // Close the listener
        socket_close(listener);
        return 1;
    }
    // Must be unix
    int serve_fastcgi(const std::string &path, const std::string &sessions)
    {
#if !defined(_WIN32) && defined(PERCENTCOOL_FASTCGI)
        if (!sockets_init())
            return 1;
        sockaddr_un addr;
        std::memset(&addr, 0, sizeof(addr));
        addr.sun_family = AF_UNIX;
        if (path.size() >= sizeof(addr.sun_path))
        {
            std::cerr << "FastCGI socket path too long\n";
            return 1;
        }
        std::memcpy(addr.sun_path, path.c_str(), path.size() + 1);
        struct stat existing;
        if (lstat(path.c_str(), &existing) == 0)
        {
            if (!S_ISSOCK(existing.st_mode) || unlink(path.c_str()) != 0)
            {
                std::cerr << "Cannot replace FastCGI socket\n";
                return 1;
            }
        }
        Socket listener = socket(AF_UNIX, SOCK_STREAM, 0);
        if (listener == bad_socket || bind(listener, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) || listen(listener, 16))
        {
            std::cerr << "Cannot bind FastCGI socket " << path << "\n";
            if (listener != bad_socket)
                socket_close(listener);
            return 1;
        }
        if (chmod(path.c_str(), 0660) != 0)
        {
            std::cerr << "Cannot set FastCGI socket permissions\n";
            socket_close(listener);
            unlink(path.c_str());
            return 1;
        }
        std::cout << "FastCGI server listening on " << path << std::endl;
        for (;;)
        {
            Socket client = accept(listener, 0, 0);
            if (client == bad_socket)
                break;
            fcgi_client(client, sessions);
            socket_close(client);
        }
        socket_close(listener);
        unlink(path.c_str());
        return 1;
#else
        (void)path;
        (void)sessions;
        std::cerr << "FastCGI support is not compiled in (Unix only)\n";
        return 1;
#endif
    }
}
