using System;
using System.Collections.Generic;
using System.Collections.Specialized;
using System.IO;
using System.Net;
using System.Text;
using System.Web;

namespace percentCool.Utilities
{
    internal class WebContext
    {
        public string Path { get; init; } = "/";
        public string ScriptFilename { get; init; }
        public string DocumentRoot { get; init; }
        public string RawUrl { get; init; } = "/";
        public string HttpMethod { get; init; } = "GET";
        public string Host { get; init; } = "";
        public string UserAgent { get; init; } = "";
        public string RemoteEndPoint { get; init; } = "";
        public NameValueCollection QueryString { get; init; } = new();
        public string ContentType { get; init; }
        public Encoding ContentEncoding { get; init; } = Encoding.UTF8;
        public byte[] Body { get; init; }
        public CookieCollection RequestCookies { get; init; } = new();
        public CookieCollection ResponseCookies { get; init; } = new();

        public int StatusCode { get; set; } = 200;
        public string ResponseContentType { get; set; } = "text/plain";
        public Encoding ResponseContentEncoding { get; set; } = Encoding.UTF8;

        public static WebContext FromHttpListener(HttpListenerContext ctx)
        {
            HttpListenerRequest req = ctx.Request;
            byte[] body = null;
            if (req.HasEntityBody)
            {
                using Stream stream = req.InputStream;
                using var ms = new MemoryStream();
                stream.CopyTo(ms);
                body = ms.ToArray();
            }

            return new WebContext
            {
                Path = req.Url?.AbsolutePath ?? "/",
                RawUrl = req.Url?.ToString() ?? "/",
                HttpMethod = req.HttpMethod ?? "GET",
                Host = req.UserHostName ?? "",
                UserAgent = req.UserAgent ?? "",
                RemoteEndPoint = req.RemoteEndPoint?.ToString() ?? "",
                QueryString = req.QueryString,
                ContentType = req.ContentType,
                ContentEncoding = req.ContentEncoding ?? Encoding.UTF8,
                Body = body,
                RequestCookies = req.Cookies,
                ResponseCookies = ctx.Response.Cookies
            };
        }

        public static WebContext FromFastCgi(Dictionary<string, string> fcgiParams, byte[] stdin)
        {
            fcgiParams.TryGetValue("REQUEST_URI", out string requestUri);
            fcgiParams.TryGetValue("DOCUMENT_URI", out string documentUri);
            fcgiParams.TryGetValue("SCRIPT_NAME", out string scriptName);
            fcgiParams.TryGetValue("SCRIPT_FILENAME", out string scriptFilename);
            fcgiParams.TryGetValue("DOCUMENT_ROOT", out string documentRoot);
            fcgiParams.TryGetValue("QUERY_STRING", out string queryString);
            const string proxyPrefix = "proxy:fcgi://";
            if (scriptFilename != null && scriptFilename.StartsWith(proxyPrefix, StringComparison.OrdinalIgnoreCase))
            {
                int pathStart = scriptFilename.IndexOf('/', proxyPrefix.Length);
                scriptFilename = pathStart > proxyPrefix.Length ? scriptFilename[pathStart..] : scriptFilename;
            }

            string path = documentUri;
            if (string.IsNullOrEmpty(path) && !string.IsNullOrEmpty(requestUri))
            {
                int qIndex = requestUri.IndexOf('?');
                path = qIndex >= 0 ? requestUri[..qIndex] : requestUri;
            }
            if (string.IsNullOrEmpty(path))
            {
                path = scriptName;
            }
            if (string.IsNullOrEmpty(path))
            {
                path = "/";
            }
            else if (!path.StartsWith('/'))
            {
                path = "/" + path;
            }

            if (string.IsNullOrEmpty(queryString) && !string.IsNullOrEmpty(requestUri))
            {
                int qIndex = requestUri.IndexOf('?');
                if (qIndex >= 0 && qIndex + 1 < requestUri.Length)
                {
                    queryString = requestUri[(qIndex + 1)..];
                }
            }

            fcgiParams.TryGetValue("REQUEST_METHOD", out string method);
            fcgiParams.TryGetValue("HTTP_HOST", out string host);
            if (string.IsNullOrEmpty(host))
            {
                fcgiParams.TryGetValue("SERVER_NAME", out host);
            }
            fcgiParams.TryGetValue("HTTP_USER_AGENT", out string userAgent);
            fcgiParams.TryGetValue("REMOTE_ADDR", out string remoteAddr);
            fcgiParams.TryGetValue("REMOTE_PORT", out string remotePort);
            string remoteEndPoint = string.IsNullOrEmpty(remotePort)
                ? (remoteAddr ?? "")
                : $"{remoteAddr}:{remotePort}";

            fcgiParams.TryGetValue("CONTENT_TYPE", out string contentType);
            if (string.IsNullOrEmpty(contentType))
            {
                contentType = null;
            }

            Encoding contentEncoding = ParseCharset(contentType) ?? Encoding.UTF8;

            var requestCookies = new CookieCollection();
            if (fcgiParams.TryGetValue("HTTP_COOKIE", out string cookieHeader) && !string.IsNullOrEmpty(cookieHeader))
            {
                foreach (string pair in cookieHeader.Split(';', StringSplitOptions.RemoveEmptyEntries))
                {
                    int eqIdx = pair.IndexOf('=');
                    if (eqIdx <= 0) continue;
                    string name = pair[..eqIdx].Trim();
                    string value = pair[(eqIdx + 1)..].Trim();
                    try
                    {
                        requestCookies.Add(new Cookie(name, value));
                    }
                    catch
                    {
                        // Ignore malformed cookies
                    }
                }
            }

            return new WebContext
            {
                Path = path,
                ScriptFilename = scriptFilename,
                DocumentRoot = documentRoot,
                RawUrl = string.IsNullOrEmpty(requestUri) ? path : requestUri,
                HttpMethod = string.IsNullOrEmpty(method) ? "GET" : method,
                Host = host ?? "",
                UserAgent = userAgent ?? "",
                RemoteEndPoint = remoteEndPoint,
                QueryString = HttpUtility.ParseQueryString(queryString ?? ""),
                ContentType = contentType,
                ContentEncoding = contentEncoding,
                Body = stdin is { Length: > 0 } ? stdin : null,
                RequestCookies = requestCookies,
                ResponseCookies = new CookieCollection()
            };
        }

        private static Encoding ParseCharset(string contentType)
        {
            if (string.IsNullOrEmpty(contentType)) return null;
            foreach (string part in contentType.Split(';'))
            {
                string trimmed = part.Trim();
                if (trimmed.StartsWith("charset=", StringComparison.OrdinalIgnoreCase))
                {
                    string charset = trimmed[8..].Trim().Trim('"');
                    try
                    {
                        return Encoding.GetEncoding(charset);
                    }
                    catch
                    {
                        return null;
                    }
                }
            }
            return null;
        }
    }
}
