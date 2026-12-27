// copyright (c) 2023 Novixx Systems


using MySql.Data.MySqlClient;
using Org.BouncyCastle.Ocsp;
using percentCool.Utilities;
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Net;
using System.Net.Sockets;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Threading.Tasks;
using System.Web;

namespace percentCool
{
    internal static class Program
    {
        public static Random random = Random.Shared;
        public static string sessionpath;
        public static readonly object fileLock = new();

        public static string version = "1.4-dev";
        public static HttpListener listener;
        public static string url = "http://*:8000/";
        public static long requestCount = 0;

        private const string notFoundPage =
            "<!DOCTYPE>" +
            "<html>" +
            "  <body>" +
            "    <p>HTTP 404 NOT Found</p>" +
            "  </body>" +
            "</html>";
        /// <summary>
        /// Generate a random string
        /// </summary>
        /// <param name="length">The length of the new string</param>
        /// <returns></returns>
        public static string NewString(int length)
        {
            const string chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklm";
            return new string(Enumerable.Repeat(chars, length)
                .Select(s => s[random.Next(s.Length)]).ToArray());
        }
        /// <summary>
        /// Makes a secure string for MySQL
        /// </summary>
        /// <param name="str">The string to make secure</param>
        /// <returns></returns>
        public static string SafeEscape(string str)
        {
            return Regex.Replace(str, @"[\x00'""\b\n\r\t\cZ\\%_]",
                delegate (Match match)
                {
                    return match.Value switch
                    {
                        // ASCII NUL (0x00) character
                        "\x00" => "\\0",
                        
                        // BACKSPACE character
                        "\b" => "\\b",
                        
                        // NEWLINE (linefeed) character
                        "\n" => "\\n",
                        
                        // CARRIAGE RETURN character
                        "\r" => "\\r",
                        
                        // TAB
                        "\t" => "\\t",
                        
                        // Ctrl-Z
                        "\u001A" => "\\Z",
                        
                        _ => "\\" + match.Value,
                    };
                });
        }
        // Function from my old programming language GOOMBAServer
        public static void InitializeSQL(string host, string db, string user, string pass, Request requ)
        {
            requ.server = host;
            requ.database = db;
            requ.uid = user;
            requ.password = pass;
            string connectionString;
            connectionString = "SERVER=" + requ.server + ";" + "DATABASE=" +
            requ.database + ";" + "UID=" + requ.uid + ";" + "PASSWORD=" + requ.password + ";";
            requ.connection = new MySqlConnection(connectionString);
        }
        /// <summary>
        /// Check if source is a multiple of multiple
        /// </summary>
        /// <param name="source">The number to check</param>
        /// <param name="multiple">The multiple of</param>
        /// <returns></returns>
        public static bool IsMultipleOf(int source, int multiple)
        {
            return (source % multiple) == 0;
        }
        public static byte[] GetRequestPostData(HttpListenerRequest request)
        {
            // https://stackoverflow.com/questions/5197579/getting-form-data-from-httplistenerrequest
            if (!request.HasEntityBody)
            {
                return null;
            }
            using Stream body = request.InputStream; // here we have data
            using var reader = new StreamReader(body, request.ContentEncoding);
            return request.ContentEncoding.GetBytes(reader.ReadToEnd());
        }
        //open connection to database
        private static bool OpenConnection(Request requ)
        {
            try
            {
                requ.connection.Open();
                return true;
            }
            catch (MySqlException ex)
            {
                switch (ex.Number)
                {
                    case 0:
                        Console.WriteLine("SQL #0: Cannot connect to server.");
                        Error("SQL #0: Cannot connect to server.", requ);
                        break;

                    case 1045:
                        Console.WriteLine("SQL #1045: Invalid user name and/or password.");
                        Error("SQL #1045: Incorrect username/password", requ);
                        break;
                }
                Console.WriteLine(ex.Message);
                Error(ex.Message, requ);
                return false;
            }
        }
        //Close connection
        public static bool CloseConnection(Request requ)
        {
            try
            {
                requ.connection.Close();
                return true;
            }
            catch
            {
                return false;
            }
        }
        //Query
        public static string[] Query(string cmad, Request requ)
        {

            Console.WriteLine("Query Started.");
            string query = cmad;
            for (int i = 0; i < requ.variables.Values.Count; i++)
            {
                query = query.Replace("$" + requ.variables.ElementAt(i).Key, requ.variables.ElementAt(i).Value);
            }

            if (query.ToUpper().StartsWith("SELECT"))
            {
                //Open connection
                if (OpenConnection(requ) == true)
                {
                    string[] forSelect = query.Split(' ');
                    Console.WriteLine("Open");
                    //create mysql command
                    MySqlCommand cmd = new()
                    {
                        //Assign the query using CommandText
                        CommandText = query,
                        //Assign the connection using Connection
                        Connection = requ.connection
                    };

                    //Execute query
                    var ret = cmd.ExecuteReader();
                    var i = -1;
                    requ.vs1.Clear();
                    if (forSelect[1] != "*")        // Check if its a wildcard
                    {
                        while (ret.Read())
                        {
                            i++;
                            requ.vs1.Add(ret[forSelect[1]].ToString());
                        }
                    }
                    else
                    {
                        while (ret.Read())
                        {
                            for (var f = 0; f < ret.FieldCount; f++)
                            {
                                i++;
                                requ.vs1.Add(ret[ret.GetName(f)].ToString());
                            }
                        }
                    }
                    ret.Close();

                    if (IsArray("sqlresult", requ))
                    {
                        requ.arrays.Remove("sqlresult");
                    }
                    requ.arrays.Add("sqlresult", requ.vs1);
                    requ.connection.Close();
                    return null;
                }
            }
            else
            {
                //Open connection
                if (OpenConnection(requ) == true)
                {
                    Console.WriteLine("Open");
                    //create mysql command
                    MySqlCommand cmd = new()
                    {
                        //Assign the query using CommandText
                        CommandText = query,
                        //Assign the connection using Connection
                        Connection = requ.connection
                    };

                    //Execute query
                    try
                    {
                        cmd.ExecuteNonQuery();
                    }
                    catch
                    {
                        Error("An error occured with the SQL statement", requ);

                    }
                    requ.connection.Close();
                    return null;

                }
                return null;
            }
            return null;



        }
        /// <summary>
        /// Display error message
        /// </summary>
        /// <param name="errorReason">The error message</param>
        public static void Error(string errorReason, Request requ)    // Error
        {
            string errorContent = "percentCool error: " + errorReason + " at line " + requ.lineNumber.ToString();
            requ.pageData = errorContent;
            lock (fileLock)
            {
                File.AppendAllText("error_log", errorContent + "\n");
            }
            Console.ForegroundColor = ConsoleColor.Red;
            Console.WriteLine(errorContent);
            Console.ForegroundColor = ConsoleColor.White;
        }

        // Check if a string is a variable name
        public static bool IsVariable(string name, Request requ)
        {
            if (requ.variables.ContainsKey(name))
            {
                return true;
            }
            return false;
        }
        
        public static bool IsArray(string name, Request requ)
        {
            if (requ.arrays.ContainsKey(name))
            {
                return true;
            }
            return false;
        }

        public static void FormattedPrint(string toPrint, Request requ)
        {
            requ.pageData += Format(toPrint, requ);
        }
        /// <summary>
        /// Formats a string using a weird formatting thing
        /// </summary>
        /// <param name="toFormat">The string to format</param>
        /// <returns></returns>
        public static string Format(string toFormat, Request requ)
        {
            bool isEscaper = false; // Bool for checking if the escape character appeared
            StringBuilder Output = new(new string(' ', 32768));
            int q = 0;
            foreach(char c in toFormat)
            {
                if (isEscaper)
                {
                    isEscaper = false;
                    Output[q] = c;
                }
                else
                {
                    if (c == '$')
                    {
                        Output = Output.Insert(q, requ.pageData);
                    }
                    else if (c == '%')
                    {
                        Output = Output.Insert(q, version);
                    }
                    else if (c == '~')
                    {
                        Output = Output.Insert(q, random.Next(0, requ.randMax));
                    }
                    else if (c != '\\')
                    {
                        Output[q] = c;
                    }
                }
                if (c == Special.specialChars[(int)Special.SpecialCharacters.escape].ToCharArray()[0])
                {
                    isEscaper = true;
                }
                q++;
            }
            return Output.ToString().Trim();
        }
        // Parse COOL code
        public static void ParseCOOL(string code, WebContext ctx, bool included, Request requ)
        {
            if (!included)
            {
                foreach (Cookie cookie in requ.cookies.Values)
                {
                    if (cookie.Expires <= DateTime.Now)
                    {
                        foreach (var item in requ.cookies.Where(kvp => kvp.Value == cookie).ToList())
                        {
                            requ.cookies.Remove(item.Key);
                            continue;
                        }
                    }
                    foreach (var item in requ.cookies.Where(kvp => kvp.Value == cookie).ToList())
                    {
                        if (ctx.RemoteEndPoint == item.Key)
                        {
                            ctx.ResponseCookies.Add(cookie);
                        }
                    }
                }
                requ.variables.Add("_TIME", DateTime.UtcNow.ToString("hh:mm:ss"));
                requ.variables.Add("_DATE", DateTime.UtcNow.ToString("yyyy-MM-dd"));
                requ.doingPercent = false;
                byte[] reqs = ctx.Body;
                foreach (string item in ctx.QueryString)
                {
                    if (IsVariable("url." + item, requ))
                    {
                        requ.variables.Remove("url." + item);
                    }
                    requ.variables.Add("url." + item, HttpUtility.UrlDecode(ctx.QueryString[item]));
                }
                if (reqs != null && reqs.Length > 0)                       // Get post request into variable
                {
                    bool isMultipartFormdata = false;
                    if (ctx.ContentType != null)
                    {
                        if (ctx.ContentType.Contains("multipart/form-data;"))
                        {
                            isMultipartFormdata = true;
                        }
                    }
                    if (isMultipartFormdata)
                    {
                        string[] reqsArr = ctx.ContentEncoding.GetString(reqs).Split(new string[] { "\r\n" }, StringSplitOptions.None);
                        foreach (string reqsItem in reqsArr)
                        {
                            if (reqsItem.Contains("name=\""))
                            {
                                string[] reqsItemArr = reqsItem.Split(new char[] { ';' });
                                string[] reqsItemArr2 = reqsItemArr[1].Split(new char[] { '=' });
                                string name = reqsItemArr2[1].Replace("\"", "");
                                string type = reqsArr[Array.IndexOf(reqsArr, reqsItem) + 1];
                                if (type != "")
                                {
                                    // Upload file
                                    Console.ForegroundColor = ConsoleColor.Yellow;
                                    Console.ForegroundColor = ConsoleColor.White;
                                    string tempFileName = "atm_" + random.NextInt64(10101010101010, 99999999999999).ToString() + ".aks";
                                    Utils.SaveFile(reqs, tempFileName); // Save it
                                    if (IsVariable("post." + name, requ))
                                    {
                                        requ.variables.Remove("post." + name);
                                    }
                                    requ.variables.Add("post." + name, tempFileName);
                                }
                                else
                                {
                                    string value = reqsArr[Array.IndexOf(reqsArr, reqsItem) + 2];
                                    if (IsVariable("post." + name, requ))
                                    {
                                        requ.variables.Remove("post." + name);
                                    }
                                    requ.variables.Add("post." + name, value);
                                }
                            }
                        }
                    }
                    else
                    {
                        string[] eq = ctx.ContentEncoding.GetString(reqs).Split(new string[] { "&" }, StringSplitOptions.None);
                        foreach (string eqStr in eq)
                        {
                            string[] nd = eqStr.Split("=");
                            if (nd != null && nd.Length >= 2)
                            {
                                if (IsVariable("post." + nd[0], requ))
                                {
                                    requ.variables.Remove("post." + nd[0]);
                                }
                                requ.variables.Add("post." + nd[0], HttpUtility.UrlDecode(nd[1]));
                            }
                        }
                    }
                }
            }
            var branches = new Stack<(bool ParentActive, bool Matched)>();
            bool active = true;
            for (var j = 0; j < code.Split(new char[] { '\n' }).Length; j++)
            {
                requ.lineNumber++;
                string line = code.Split(new char[] { '\n' })[j].Replace("\r", "").Replace("\t", " ").Trim();
                line = Regex.Replace(line, @"\s+", " ");
                if (requ.inLoop)
                {
                    if (requ.doingPercent)
                    {
                        if (line == "stoploop")
                        {
                            if (requ.loopCount >= requ.arrays[requ.loopThrough[1..]].Count - 1)
                            {
                                requ.inLoop = false;
                                requ.savedLoopInt = 0;
                            }
                            else
                            {
                                requ.loopCount++;
                                j -= requ.savedLoopInt;
                                j--;
                                requ.savedLoopInt = 0;
                                if (IsVariable("i", requ))
                                {
                                    requ.variables.Remove("i");
                                }
                                requ.variables.Add("i", requ.arrays[requ.loopThrough[1..]][requ.loopCount]);
                            }
                        }
                        else
                        {
                            requ.savedLoopInt++;
                        }
                    }
                }
                if (string.IsNullOrEmpty(line)) continue;
                if (line.StartsWith("<%cool"))
                {
                    requ.doingPercent = true;
                    continue;
                }
                if (!requ.doingPercent)
                {
                    if (active) requ.pageData += line + "\n";
                    continue;
                }
                if (line.StartsWith("%>"))
                {
                    requ.doingPercent = false;
                    continue;
                }

                // Consume structural tokens even inside an inactive branch.
                if (line.StartsWith("if "))
                {
                    bool matched = active && Parser.EvaluateCondition(line, requ);
                    branches.Push((active, matched));
                    active = matched;
                    continue;
                }
                if (line == "else")
                {
                    if (branches.TryPeek(out var branch))
                        active = branch.ParentActive && !branch.Matched;
                    continue;
                }
                if (line == "stopif")
                {
                    if (branches.TryPop(out var branch))
                        active = branch.ParentActive;
                    continue;
                }
                if (!active || line.StartsWith("//") || line == "stoploop") continue;

                if (line.StartsWith("include "))
                {
                    string includePath = line[8..];
                    if (!string.IsNullOrEmpty(ctx.DocumentRoot) && !Path.IsPathRooted(includePath))
                    {
                        includePath = Path.Combine(ctx.DocumentRoot, includePath);
                    }
                    if (File.Exists(includePath))
                    {
                        ParseCOOL(File.ReadAllText(includePath), ctx, true, requ);
                        requ.doingPercent = true;
                    }
                    else
                    {
                        Error("Cannot open " + line[8..], requ);
                    }
                }
                else if (requ.parser.Parse(line, ctx, requ) == 2)
                {
                    Error("Unknown statement " + line, requ);
                    return;
                }
            }
        }

        public static async Task HandleIncomingConnections()
        {
            while (true)
            {
                HttpListenerContext ctx = await listener.GetContextAsync();
                _ = Task.Run(() => HandleRequest(ctx));
            }
        }

        internal static byte[] ProcessRequest(WebContext ctx)
        {
            try
            {
                byte[] data = null;
                Request requ = new Request();
                requ.randMax = 0;

                // Print out some info about the request
                Console.WriteLine("Request #: {0}", Interlocked.Increment(ref requestCount));
                Console.WriteLine(ctx.RawUrl);
                Console.WriteLine(ctx.HttpMethod);
                Console.WriteLine(ctx.Host);
                Console.WriteLine(ctx.UserAgent);
                Console.WriteLine();
                requ.pageData = notFoundPage;

                string requestPath = ctx.Path.Length > 0 && ctx.Path[0] == '/' ? ctx.Path[1..] : ctx.Path;
                if (!string.IsNullOrEmpty(ctx.DocumentRoot) && !Path.IsPathFullyQualified(ctx.DocumentRoot))
                {
                    throw new InvalidOperationException("FastCGI DOCUMENT_ROOT must be an absolute path.");
                }
                if (!string.IsNullOrEmpty(ctx.ScriptFilename))
                {
                    if (!Path.IsPathFullyQualified(ctx.ScriptFilename))
                    {
                        throw new InvalidOperationException("FastCGI SCRIPT_FILENAME must be an absolute path.");
                    }
                    requestPath = ctx.ScriptFilename;
                }
                else if (!string.IsNullOrEmpty(ctx.DocumentRoot))
                {
                    string root = Path.GetFullPath(ctx.DocumentRoot);
                    requestPath = Path.GetFullPath(requestPath, root);
                    if (requestPath != root && !requestPath.StartsWith(Path.EndsInDirectorySeparator(root) ? root : root + Path.DirectorySeparatorChar, StringComparison.Ordinal))
                    {
                        throw new InvalidOperationException("FastCGI request path is outside DOCUMENT_ROOT.");
                    }
                }
                if (File.Exists(requestPath))
                {
                    requ.where = Path.GetExtension(requestPath).TrimStart('.');
                    if (requ.where == "html" || requ.where == "cool")
                    {
                        requ.pageData = "";
                        ParseCOOL(File.ReadAllText(requestPath), ctx, false, requ);
                    }
                    else
                    {
                        data = File.ReadAllBytes(requestPath);
                    }
                }
                else
                {
                    if (File.Exists(Path.Combine(requestPath, "index.cool")))
                    {
                        requ.pageData = "";
                        ParseCOOL(File.ReadAllText(Path.Combine(requestPath, "index.cool")), ctx, false, requ);
                        requ.where = "cool";
                    }
                    else if (File.Exists(Path.Combine(requestPath, "index.html")))
                    {
                        requ.pageData = "";
                        ParseCOOL(File.ReadAllText(Path.Combine(requestPath, "index.html")), ctx, false, requ);
                        requ.where = "html";
                    }
                }

                // Write the response info
                data ??= Encoding.UTF8.GetBytes(requ.pageData);

                if (requ.where == "html" || requ.where == "cool")
                {
                    ctx.ResponseContentType = "text/html";
                }
                else if (requ.where == "png")
                {
                    ctx.ResponseContentType = "image/png";
                }
                else if (requ.where == "jpg" || requ.where == "jpeg")
                {
                    ctx.ResponseContentType = "image/jpeg";
                }
                else if (requ.where == "mp3")
                {
                    ctx.ResponseContentType = "audio/mpeg";
                }
                else if (requ.where == "exe" || requ.where == "zip" || requ.where == "7z" || requ.where == "rar" || requ.where == "apk" || requ.where == "dll")
                {
                    ctx.ResponseContentType = "application/octet-stream";
                }
                else
                {
                    ctx.ResponseContentType = "text/plain";
                }
                ctx.ResponseContentEncoding = Encoding.UTF8;
                return data;
            }
            catch (Exception ex)
            {
                Console.Error.WriteLine("Request failed: " + ex);
                ctx.StatusCode = 500;
                ctx.ResponseContentType = "text/plain";
                ctx.ResponseContentEncoding = Encoding.UTF8;
                return Encoding.UTF8.GetBytes("Internal Server Error");
            }
        }

        private static async Task HandleRequest(HttpListenerContext ctx)
        {
            HttpListenerResponse resp = ctx.Response;
            try
            {
                WebContext webCtx = WebContext.FromHttpListener(ctx);
                byte[] data = ProcessRequest(webCtx);

                resp.StatusCode = webCtx.StatusCode;
                resp.ContentType = webCtx.ResponseContentType;
                resp.ContentEncoding = webCtx.ResponseContentEncoding;
                resp.ContentLength64 = data.LongLength;

                // Write out to the response stream (asynchronously), then close it
                await resp.OutputStream.WriteAsync(data);
            }
            catch (Exception responseError) when (responseError is HttpListenerException || responseError is IOException || responseError is ObjectDisposedException || responseError is InvalidOperationException)
            {
                Console.Error.WriteLine("Could not send error response: " + responseError.Message);
            }
            finally
            {
                resp.Close();
            }
        }


        public static void Main()
        {
            if (Environment.GetCommandLineArgs().Length > 1)
            {
                string scriptPath = Environment.GetCommandLineArgs()[1];
                if (File.Exists(scriptPath))
                {
                    Request requ = new Request();
                    requ.randMax = 0;
                    requ.pageData = "";
                    ParseCOOL(File.ReadAllText(scriptPath), new WebContext(), false, requ);
                    Console.WriteLine(requ.pageData);
                    return;
                }
            }
            bool startAsFastcgi = false;
            // Check for file .cfg
            if (File.Exists(Path.Combine(Environment.CurrentDirectory, "cool.cfg")))
            {
                string[] lines = File.ReadAllLines(Path.Combine(Environment.CurrentDirectory, "cool.cfg"));
                foreach (string line in lines)
                {
                    if (line.StartsWith("url="))
                    {
                        url = line[4..];
                    }
                    if (line.StartsWith("fastcgi="))
                    {
                        startAsFastcgi = line[8..].ToLower() == "true";
                    }
                    if (line.StartsWith("cwd="))
                    {
                        Environment.CurrentDirectory = line[4..];
                    }
                }
            }
            Console.WriteLine("percentCool version " + version);
            if (!Directory.Exists(Path.Combine(Environment.CurrentDirectory, "www")))
            {
                Directory.CreateDirectory(Path.Combine(Environment.CurrentDirectory, "www"));
            }
            if (!Directory.Exists(Path.Combine(Environment.CurrentDirectory, "sessions")))
            {
                Directory.CreateDirectory(Path.Combine(Environment.CurrentDirectory, "sessions"));
            }
            sessionpath = Path.Combine(Environment.CurrentDirectory, "sessions");
            Environment.CurrentDirectory = Path.Combine(Environment.CurrentDirectory, "www");

            if (startAsFastcgi)
            {
                // Must be unix
                if (Environment.OSVersion.Platform != PlatformID.Unix)
                {
                    Console.WriteLine("FastCGI mode is only supported on Unix systems.");
                    return;
                }
                const string socketPath = "/run/percentcool/percentcool.sock";
                if (!Directory.Exists("/run/percentcool"))
                {
                    Directory.CreateDirectory("/run/percentcool");
                }
                if (File.Exists(socketPath))
                {
                    File.Delete(socketPath);
                }
                UnixDomainSocketEndPoint endPoint = new UnixDomainSocketEndPoint(socketPath);
                using Socket fastcgiSocket = new Socket(AddressFamily.Unix, SocketType.Stream, ProtocolType.Unspecified);
                fastcgiSocket.Bind(endPoint);
                fastcgiSocket.Listen(128);
#pragma warning disable CA1416 // Validate platform compatibility
                File.SetUnixFileMode(socketPath,
                    UnixFileMode.UserRead | UnixFileMode.UserWrite |
                    UnixFileMode.GroupRead | UnixFileMode.GroupWrite);
#pragma warning restore CA1416 // Validate platform compatibility
                Console.WriteLine("FastCGI server listening on " + socketPath);
                FastCgiServer.RunAsync(fastcgiSocket, ProcessRequest).GetAwaiter().GetResult();
                return;
            }

            // Create a Http server and start listening for incoming connections
            listener = new HttpListener();
            listener.Prefixes.Add(url);
            listener.Start();
            Console.WriteLine("Waiting for connections on {0}", url);

            // Handle requests
            Task listenTask = HandleIncomingConnections();
            listenTask.GetAwaiter().GetResult();

            // Close the listener
            listener.Close();
        }
    }
}
