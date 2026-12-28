#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#endif
#include "parser.h"
#include "platform.h"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <stdexcept>
#include <sys/stat.h>

#ifdef __WATCOMC__
#include <strstream.h>
#else
#include <sstream> 
#endif

#ifdef PERCENTCOOL_MYSQL
#include <mysql.h>
#endif
#ifdef PERCENTCOOL_OPENSSL
#include <openssl/evp.h>
#endif
#ifdef PERCENTCOOL_CRYPT
#include <crypt.h>
#endif
#ifdef PERCENTCOOL_CURL
#include <curl/curl.h>
#endif

namespace percentcool {
namespace {
std::string num(double d) {
    if (d != d) return "NaN";
    if (d > DBL_MAX) return "Infinity";
    if (d < -DBL_MAX) return "-Infinity";
#ifdef __WATCOMC__
    std::ostrstream s;
#else
    std::ostringstream s;
#endif
    s << std::setprecision(15) << d;
#ifdef __WATCOMC__
    return std::string(s.str(), s.pcount());
#else
    return s.str();
#endif
}
double parse_number(const std::string& text) {
    char* end = 0;
    double value = std::strtod(text.c_str(), &end);
    if (end == text.c_str()) return 0;
    while (*end && std::isspace(static_cast<unsigned char>(*end))) ++end;
    return *end ? 0 : value;
}
std::string integer(unsigned long n) {
#ifdef __WATCOMC__
    std::ostrstream s;
#else
    std::ostringstream s;
#endif

    s << n;
#ifdef __WATCOMC__
    return std::string(s.str(), s.pcount());
#else
    return s.str();
#endif
}
void replace_all(std::string& s, const std::string& from, const std::string& to) {
    if (from.empty()) return;
    std::string::size_type p = 0;
    while ((p = s.find(from, p)) != std::string::npos) {
        s.replace(p, from.size(), to);
        p += to.size();
    }
}
std::string path_join(const std::string& a, const std::string& b) {
    if (a.empty()) return b;
    return a + (a[a.size()-1] == '/' || a[a.size()-1] == '\\' ? "" : "/") + b;
}
bool write_file(const std::string& path, const std::string& data, bool append) {
    std::ofstream out(path.c_str(), std::ios::binary | (append ? std::ios::app : std::ios::trunc));
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
    return out.good();
}
std::string utc(const char* fmt) {
    std::time_t now = std::time(0);
    std::tm* t = std::gmtime(&now);
    char buf[64];
    if (!t || !std::strftime(buf, sizeof(buf), fmt, t)) return "";
    return buf;
}
std::string encode_url(const std::string& text) {
    static const char hex[] = "0123456789ABCDEF";
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(text[i]);
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '*') out += static_cast<char>(c);
        else if (c == ' ') out += '+';
        else { out += '%'; out += hex[c >> 4]; out += hex[c & 15]; }
    }
    return out;
}
int hex_value(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
std::string html_encode(const std::string& s) {
    std::string out;
    for (std::size_t i=0; i<s.size(); ++i) {
        switch (s[i]) {
        case '&': out += "&amp;"; break;
        case '<': out += "&lt;"; break;
        case '>': out += "&gt;"; break;
        case '"': out += "&quot;"; break;
        case '\'': out += "&#39;"; break;
        default: out += s[i];
        }
    }
    return out;
}
bool session_path(Request& r, std::string& path) {
    if (r.session_id.empty()) return error(r, "Session not set. Use newsession to create a session");
    for (std::size_t i=0; i<r.session_id.size(); ++i)
        if (!std::isalnum(static_cast<unsigned char>(r.session_id[i])))
            return error(r, "Invalid session identifier");
    path = path_join(r.session_directory, r.session_id);
    return true;
}
#ifdef PERCENTCOOL_CURL
std::size_t curl_write(char* data, std::size_t size, std::size_t count, void* target) {
    std::size_t n = size * count;
    static_cast<std::string*>(target)->append(data, n);
    return n;
}
struct MailData {
    std::string text;
    std::size_t offset;
    MailData() : offset(0) {}
};

    /// <summary>
    /// Check if source is a multiple of multiple
    /// </summary>
    /// <param name="source">The number to check</param>
    /// <param name="multiple">The multiple of</param>
    /// <returns></returns>
    bool is_multiple_of(int source, int multiple) {
        if (multiple == 0) throw std::domain_error("multiple must not be zero");
        return (source % multiple) == 0;
    };
std::size_t mail_read(char* target, std::size_t size, std::size_t count, void* source) {
    MailData* data = static_cast<MailData*>(source);
    std::size_t n = std::min(size * count, data->text.size() - data->offset);
    data->text.copy(target, n, data->offset);
    data->offset += n;
    return n;
}
#endif
}

bool read_file(const std::string& path, std::string& data) {
#ifdef _WIN32
#ifndef __WATCOMC__
    struct _stat info;
    if (_stat(path.c_str(), &info) != 0 || (info.st_mode & _S_IFMT) != _S_IFREG) return false;
#endif
#else
    struct stat info;
    if (stat(path.c_str(), &info) != 0 || !S_ISREG(info.st_mode)) return false;
#endif
    std::ifstream in(path.c_str(), std::ios::binary);
    if (!in) return false;
    // std::ostringstream out;
#ifdef __WATCOMC__
    std::ostrstream out;
#else
    std::ostringstream out;
#endif

    out << in.rdbuf();
    if (in.bad()) return false;
#ifdef __WATCOMC__
    data = std::string(out.str(), out.pcount());
#else
    data = out.str();
#endif
    return true;
}

std::string url_decode(const std::string& text) {
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '+') out += ' ';
        else if (text[i] == '%' && i + 2 < text.size() &&
                 hex_value(text[i+1]) >= 0 && hex_value(text[i+2]) >= 0) {
            out += static_cast<char>(hex_value(text[i+1]) * 16 + hex_value(text[i+2]));
            i += 2;
        } else out += text[i];
    }
    return out;
}

// All keywords
//
// NOTE: Most keywords MUST end with a space, operators
// must NOT end with a space. Keywords that have no arguments
// should also NOT end with a space.
bool execute_keyword(const std::string& line, const std::vector<std::string>& a, Request& r) {
    std::string k = a[0];
    if (line == "random") k = "random";
    else if (line == "newsession") k = "newsession";
    else if (line.find(' ') == std::string::npos) return error(r, "Unknown statement " + line);
    std::string x = argument(a, 1, r), y = argument(a, 2, r), z = argument(a, 3, r);
    if (k == "rndmax") {
        r.random_max = std::atoi(x.c_str());
    } else if (k == "random") {
        if (r.random_max < 0) return error(r, "Invalid random maximum");
        r.variables["_RANDOM"] = integer(r.random_max ? std::rand() % r.random_max : 0);
    // Add, Subtract, Multiply, Divide Keywords
    } else if (k == "add" || k == "subtract" || k == "multiply" || k == "divide") {
        double v = parse_number(x), w = parse_number(y);
        if (k == "add") r.variables["_RESULT"] = num(v + w);
        else if (k == "subtract") r.variables["_RESULT"] = num(v - w);
        else if (k == "multiply") r.variables["_RESULT"] = num(v * w);
        else r.variables["_RESULT"] = num(v / w);
    } else if (k == "containing") {
        // for arrays, checks if a value exists in the array and stores the result in a variable
        // for strings, checks if the substring exists in the string and stores the result in a variable
        if (a.size() < 3 || a[1].empty() || a[1][0] != '$') return error(r, "Invalid target for containing");
        std::string name = a[1].substr(1);
        bool found = false;
        if (r.arrays.count(name)) found = std::find(r.arrays[name].begin(), r.arrays[name].end(), y) != r.arrays[name].end(); // If it's an array
        else if (r.variables.count(name)) found = r.variables[name].find(y) != std::string::npos;
        r.variables["_CONTAINS"] = found ? "true" : "false";
    } else if (k == "escape" || k == "replace") {
        /// <summary>
        /// Makes a secure string for MySQL
        /// </summary>
        /// <param name="str">The string to make secure</param>
        /// <returns></returns>
        if (a.size() < (k == "escape" ? 2U : 4U) || a[1].empty() || a[1][0] != '$') return error(r, "Variable expected");
        std::string name = a[1].substr(1);
        if (k == "replace") {
            if (r.variables.count(name)) replace_all(r.variables[name], a[2], a[3]);
        } else {
            std::string in = r.variables[name], out;
            for (std::size_t i=0; i<in.size(); ++i) {
                char c = in[i];
                switch (c) {
                // ASCII NUL (0x00) character
                case '\0': out += "\\0"; break;
                // BACKSPACE character
                case '\b': out += "\\b"; break;
                // NEWLINE (linefeed) character
                case '\n': out += "\\n"; break;
                // CARRIAGE RETURN character
                case '\r': out += "\\r"; break;
                // TAB
                case '\t': out += "\\t"; break;
                // Ctrl-Z
                case '\032': out += "\\Z"; break;
                case '\'': case '"': case '\\': case '%': case '_': out += '\\'; out += c; break;
                default: out += c;
                }
            }
            r.variables[name] = out;
        }
    // Urldecode and urlencode take a variable name and a value
    // and encode/decode the value and store it in the variable
    } else if (k == "sanitize" || k == "urlencode" || k == "urldecode") {
        if (a.size() >= 3 && !a[1].empty() && a[1][0] == '$' && !y.empty())
            r.variables[a[1].substr(1)] = k == "sanitize" ? html_encode(y) : k == "urlencode" ? encode_url(y) : url_decode(y);
    } else if (k == "splitlines") {
        if (a.size() >= 3 && !a[2].empty() && a[2][0] == '$' && !x.empty()) {
            std::vector<std::string>& out = r.arrays[a[2].substr(1)];
            out.clear();
            std::string::size_type p = 0;
            for (;;) {
                std::string::size_type n = x.find_first_of("\r\n", p);
                out.push_back(x.substr(p, n == std::string::npos ? n : n - p));
                if (n == std::string::npos) break;
                p = n + 1;
                if (x[n] == '\r' && p < x.size() && x[p] == '\n') ++p;
            }
        }
    // Convert arrays to variables, an array containing "abc, a" will
    // make two variables called $a1 and $a2, $a1 contains abc and $a2 contains a
    } else if (k == "arraytovars") {
        if (a.size() < 2 || a[1].empty() || a[1][0] != '$') return error(r, "Variable expected");
        std::string name = a[1].substr(1);
        if (!r.arrays.count(name)) return error(r, "Cannot find variable " + name + ", or not an array");
        for (std::size_t i=0; i<r.arrays[name].size(); ++i) {
            std::string var = "a" + integer(i+1);
            r.variables.erase(var);
            r.variables[var] = r.arrays[name][i];
        }
    } else if (k == "getdate") {
        if (a.size() > 1) r.variables[a[1]] = utc("%Y-%m-%d");
    } else if (k == "writefile" || k == "appendfile") {
        if (!x.empty() && !y.empty() && !write_file(x, y, k == "appendfile")) return error(r, "Cannot write " + x);
    } else if (k == "readfile") {
        std::string contents;
        if (!x.empty() && read_file(x, contents)) r.variables["_FILE"] = contents;
    } else if (k == "fileexists") {
        std::string contents;
        if (!x.empty()) r.variables["_EXISTS"] = read_file(x, contents) ? "true" : "false";
    } else if (k == "rmfile" || k == "deletefile") { // Alias for rmfile
        if (!x.empty()) std::remove(x.c_str());
    } else if (k == "ls") {
        if (x.empty() || a.size() < 3 || a[2].empty() || a[2][0] != '$') return error(r, "Invalid arguments for ls");
        std::vector<std::string> entries;
        if (!directory_entries(x, entries)) return error(r, "Path does not exist for ls");
        r.arrays[a[2].substr(1)] = entries;
    } else if (k == "numleadingzerobits") {
        // Count the number of zero bits in the value (first convert from hex to binary)
        // check if value is a valid hex string
        if (a.size() >= 3 && !a[1].empty() && a[1][0] == '$' && !y.empty()) {
            unsigned long count = 0;
            bool valid = y.size() % 2 == 0, leading = true;
            for (std::size_t i=0; i<y.size(); ++i) {
                int v = hex_value(y[i]);
                if (v < 0) { valid = false; break; }
                for (int bit=3; bit>=0; --bit) {
                    if (v & (1 << bit)) leading = false;
                    else if (leading) ++count;
                }
            }
            r.variables["_NUMZEROBITS"] = integer(valid ? count : 0);
        }
    } else if (k == "newsession") {
        /// <summary>
        /// Generate a random string
        /// </summary>
        /// <param name="length">The length of the new string</param>
        /// <returns></returns>
        std::string path, previous;
        if (!r.session_id.empty()) {
            if (!session_path(r, path)) return false;
            if (read_file(path, previous)) return true;
        }
        unsigned char random[32];
        if (!random_bytes(random, sizeof(random))) return error(r, "Secure session randomness unavailable");
        const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklm";
        r.session_id.clear();
        for (std::size_t i=0; i<sizeof(random); ++i) r.session_id += alphabet[random[i] % (sizeof(alphabet)-1)];
        path = path_join(r.session_directory, r.session_id);
        if (!write_new_file(path, "")) return error(r, "Cannot create session");
        std::time_t expires = std::time(0) + 2 * 24 * 60 * 60;
        std::tm* expires_utc = std::gmtime(&expires);
        char expiry[64];
        if (!expires_utc || !std::strftime(expiry, sizeof(expiry), "%a, %d %b %Y %H:%M:%S GMT", expires_utc))
            return error(r, "Cannot format session expiration");
        r.response_cookie = "session=" + r.session_id + "; Path=/; Expires=" + expiry;
        r.variables["_ISSESSION"] = "yes";
    } else if (k == "sessionget" || k == "sessionset") {
        if (a.size() < (k == "sessionget" ? 2U : 3U)) return true;
        std::string path, data;
        if (!session_path(r, path)) return false;
        if (!read_file(path, data)) return error(r, "Cannot read session");
        std::string item, output, prefix = a[1] + ":", found;
        std::string::size_type pos = 0;

        while (pos < data.size()) {
            std::string::size_type end = data.find('\n', pos);
            item = data.substr(pos, end == std::string::npos ? end : end - pos);
            pos = end == std::string::npos ? data.size() : end + 1;if (item.find(prefix) == 0) found = item.substr(prefix.size());
            else output += item + "\n";
        }
        if (k == "sessionget") r.variables["_SESSIONGET"] = found;
        else if (!write_file(path, output + prefix + y + "\n", false)) return error(r, "Cannot write session");
    // Function from my old programming language GOOMBAServer
    } else if (k == "sqlconnect") {  // Create a new connection
#ifdef PERCENTCOOL_MYSQL
        if (a.size() != 5) return error(r, "Expected 4 arguments (sqlconnect)");
        r.database_host = a[1]; r.database_name = a[2]; r.database_user = a[3]; r.database_password = a[4];
#else
        return error(r, "MySQL support is not compiled in");
#endif
    //Query
    } else if (k == "sqlquery") {
#ifdef PERCENTCOOL_MYSQL
        if (r.database_name.empty()) return error(r, "Use sqlconnect before sqlquery");
        // If connected
        std::string q = line.substr(9);
        for (std::size_t i=0; i<r.variables.slots.size(); ++i) {
            if (!r.variables.occupied[i]) continue;
            Variables::const_iterator it = r.variables.find(r.variables.slots[i]);
            if (it != r.variables.end()) replace_all(q, "$"+it->first, it->second);
        }
        //open connection to database
        //Open connection
        MYSQL* db = mysql_init(0);
        if (!db) return error(r, "MySQL initialization failed");
        //create mysql command
        //Assign the query using CommandText
        //Assign the connection using Connection
        //Execute query
        if (!mysql_real_connect(db, r.database_host.c_str(), r.database_user.c_str(), r.database_password.c_str(), r.database_name.c_str(), 0, 0, 0) ||
            mysql_real_query(db, q.data(), static_cast<unsigned long>(q.size()))) {
            std::string message = mysql_error(db);
            mysql_close(db);
            //Close connection
            return error(r, message);
        }
        MYSQL_RES* result = mysql_store_result(db);
        if (!result && mysql_field_count(db) != 0) {
            std::string message = mysql_error(db);
            mysql_close(db);
            return error(r, message);
        }
        if (result) {
            std::vector<std::string>& rows = r.arrays["sqlresult"];
            rows.clear();
            MYSQL_ROW row;
            unsigned int fields = mysql_num_fields(result);
            while ((row = mysql_fetch_row(result)) != 0) {
                unsigned long* lengths = mysql_fetch_lengths(result);
                for (unsigned int i=0; i<fields; ++i) rows.push_back(row[i] ? std::string(row[i], lengths[i]) : "");
            }
            mysql_free_result(result);
        }
        mysql_close(db);
#else
        return error(r, "MySQL support is not compiled in");
#endif
    } else if (k == "md5hash" || k == "sha1hash" || k == "sha256hash") {
#ifdef PERCENTCOOL_OPENSSL
        const EVP_MD* md = k == "md5hash" ? EVP_md5() : k == "sha1hash" ? EVP_sha1() : EVP_sha256();
        unsigned char digest[EVP_MAX_MD_SIZE]; unsigned int len = 0;
        if (!EVP_Digest(x.data(), x.size(), digest, &len, md, 0)) return error(r, "Digest failed");
        static const char hex[] = "0123456789abcdef";
        std::string out;
        for (unsigned int i=0; i<len; ++i) { out += hex[digest[i] >> 4]; out += hex[digest[i] & 15]; }
        r.variables["_HASH"] = out;
#else
        return error(r, "Digest support is not compiled in");
#endif
    } else if (k == "hash" || k == "bcrypthash" || k == "hashcompare") {
#ifdef PERCENTCOOL_CRYPT
        if (k == "hashcompare") {
            char* hashed = crypt(y.c_str(), x.c_str());
            if (!hashed || hashed[0] == '*') return error(r, "BCrypt verification failed");
            r.variables["_HASHVALID"] = x == hashed ? "true" : "false";
        } else {
            unsigned char random[16];
            if (!random_bytes(random, sizeof(random))) return error(r, "Secure BCrypt randomness unavailable");
            char* salt = crypt_gensalt("$2b$", 11, reinterpret_cast<const char*>(random), sizeof(random));
            if (!salt) return error(r, "BCrypt salt generation failed");
            char* hashed = crypt(x.c_str(), salt);
            if (!hashed || hashed[0] == '*') return error(r, "BCrypt hashing failed");
            r.variables["_HASH"] = hashed;
        }
#else
        return error(r, "BCrypt support is not compiled in");
#endif
    } else if (k == "httpget" || k == "httppost") {
#ifdef PERCENTCOOL_CURL
        if (a.size() < (k == "httpget" ? 3U : 4U)) return error(r, "Invalid HTTP arguments");
        const std::string& destination = a[k == "httpget" ? 2 : 3];
        if (x.empty() || destination.empty() || destination[0] != '$' ||
            (k == "httppost" && y.empty())) return error(r, "Invalid arguments for " + k);
        std::string out;
        CURL* curl = curl_easy_init();
        if (!curl) return error(r, "HTTP client initialization failed");
        curl_easy_setopt(curl, CURLOPT_URL, x.c_str());
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curl_write);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &out);
        curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);
        if (k == "httppost") {
            curl_easy_setopt(curl, CURLOPT_POSTFIELDS, y.c_str());
            curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, static_cast<long>(y.size()));
        }
        CURLcode code = curl_easy_perform(curl);
        curl_easy_cleanup(curl);
        if (code != CURLE_OK) return error(r, std::string("HTTP client: ") + curl_easy_strerror(code));
        std::string dest_key = destination;
        if (!dest_key.empty() && dest_key[0] == '$') dest_key = dest_key.substr(1);
        r.variables[dest_key] = out;
#else
        return error(r, "HTTP client support is not compiled in");
#endif
    } else if (k == "mail") {
#ifdef PERCENTCOOL_CURL
        if (a.size() < 7) return error(r, "Invalid mail arguments");
        std::string from = argument(a,4,r), password = argument(a,5,r), server = argument(a,6,r);
        if (x.find_first_of("\r\n") != std::string::npos || y.find_first_of("\r\n") != std::string::npos ||
            from.find_first_of("\r\n") != std::string::npos || server.find_first_of("\r\n") != std::string::npos)
            return error(r, "Invalid mail header");
        CURL* curl = curl_easy_init();
        if (!curl) return error(r, "SMTP client initialization failed");
        struct curl_slist* recipients = 0;
        recipients = curl_slist_append(recipients, x.c_str());
        MailData mail;
        mail.text = "From: " + from + "\r\nTo: " + x + "\r\nSubject: " + y + "\r\n\r\n" + z + "\r\n";
        std::string server_url = "smtp://" + server;
        if (server.find(':') == std::string::npos) server_url += ":25";
        curl_easy_setopt(curl, CURLOPT_URL, server_url.c_str());
        curl_easy_setopt(curl, CURLOPT_USERNAME, from.c_str());
        curl_easy_setopt(curl, CURLOPT_PASSWORD, password.c_str());
        curl_easy_setopt(curl, CURLOPT_MAIL_FROM, from.c_str());
        curl_easy_setopt(curl, CURLOPT_MAIL_RCPT, recipients);
        curl_easy_setopt(curl, CURLOPT_READFUNCTION, mail_read);
        curl_easy_setopt(curl, CURLOPT_READDATA, &mail);
        curl_easy_setopt(curl, CURLOPT_UPLOAD, 1L);
        CURLcode code = curl_easy_perform(curl);
        curl_slist_free_all(recipients);
        curl_easy_cleanup(curl);
        if (code != CURLE_OK) return error(r, std::string("SMTP client: ") + curl_easy_strerror(code));
#else
        return error(r, "SMTP mail support is not compiled in");
#endif
    } else {
        return error(r, "Unknown statement " + line);
    }
    return true;
}
}
