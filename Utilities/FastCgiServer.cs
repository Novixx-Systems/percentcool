using System;
using System.Buffers.Binary;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Net;
using System.Net.Sockets;
using System.Text;
using System.Threading;
using System.Threading.Tasks;

namespace percentCool.Utilities
{
    internal static class FastCgiServer
    {
        private const byte FcgiVersion1 = 1;

        private const byte FcgiBeginRequest = 1;
        private const byte FcgiAbortRequest = 2;
        private const byte FcgiEndRequest = 3;
        private const byte FcgiParams = 4;
        private const byte FcgiStdin = 5;
        private const byte FcgiStdout = 6;
        private const byte FcgiGetValues = 9;
        private const byte FcgiGetValuesResult = 10;
        private const byte FcgiUnknownType = 11;

        private const ushort FcgiResponder = 1;
        private const byte FcgiKeepConn = 1;

        private const byte FcgiRequestComplete = 0;
        private const byte FcgiUnknownRole = 3;

        private const int MaxRecordContentLength = 65535;

        private sealed class FastCgiRequestState
        {
            public ushort Role { get; init; }
            public bool KeepConn { get; init; }
            public MemoryStream ParamsStream { get; } = new();
            public MemoryStream StdinStream { get; } = new();
            public bool ParamsDone { get; set; }
        }

        public static async Task RunAsync(Socket listenSocket, Func<WebContext, byte[]> requestHandler, CancellationToken cancellationToken = default)
        {
            while (!cancellationToken.IsCancellationRequested)
            {
                Socket clientSocket;
                try
                {
                    clientSocket = await listenSocket.AcceptAsync(cancellationToken);
                }
                catch (OperationCanceledException)
                {
                    break;
                }

                _ = Task.Run(() => HandleConnectionAsync(clientSocket, requestHandler, cancellationToken), cancellationToken);
            }
        }

        private static async Task HandleConnectionAsync(Socket clientSocket, Func<WebContext, byte[]> requestHandler, CancellationToken cancellationToken)
        {
            using (clientSocket)
            using (var stream = new NetworkStream(clientSocket, ownsSocket: false))
            {
                var requests = new Dictionary<ushort, FastCgiRequestState>();
                var header = new byte[8];

                while (!cancellationToken.IsCancellationRequested)
                {
                    try
                    {
                        await stream.ReadExactlyAsync(header, cancellationToken);
                    }
                    catch (EndOfStreamException)
                    {
                        break;
                    }
                    catch (IOException)
                    {
                        break;
                    }
                    catch (OperationCanceledException)
                    {
                        break;
                    }

                    byte version = header[0];
                    byte type = header[1];
                    ushort requestId = BinaryPrimitives.ReadUInt16BigEndian(header.AsSpan(2, 2));
                    ushort contentLength = BinaryPrimitives.ReadUInt16BigEndian(header.AsSpan(4, 2));
                    byte paddingLength = header[6];

                    byte[] content = contentLength > 0 ? new byte[contentLength] : Array.Empty<byte>();
                    if (contentLength > 0)
                    {
                        await stream.ReadExactlyAsync(content, cancellationToken);
                    }

                    if (paddingLength > 0)
                    {
                        byte[] padding = new byte[paddingLength];
                        await stream.ReadExactlyAsync(padding, cancellationToken);
                    }

                    if (version != FcgiVersion1)
                    {
                        continue;
                    }

                    if (type == FcgiGetValues)
                    {
                        var requested = ParseNameValuePairs(content);
                        var result = new Dictionary<string, string>();
                        foreach (string key in requested.Keys)
                        {
                            switch (key)
                            {
                                case "FCGI_MAX_CONNS":
                                    result[key] = "100";
                                    break;
                                case "FCGI_MAX_REQS":
                                    result[key] = "100";
                                    break;
                                case "FCGI_MPXS_CONNS":
                                    result[key] = "0";
                                    break;
                            }
                        }
                        await WriteRecordAsync(stream, FcgiGetValuesResult, 0, EncodeNameValuePairs(result), cancellationToken);
                        continue;
                    }

                    if (type == FcgiBeginRequest)
                    {
                        if (content.Length < 8) continue;
                        ushort role = BinaryPrimitives.ReadUInt16BigEndian(content.AsSpan(0, 2));
                        bool keepConn = (content[2] & FcgiKeepConn) != 0;

                        if (role != FcgiResponder)
                        {
                            await WriteEndRequestAsync(stream, requestId, 0, FcgiUnknownRole, cancellationToken);
                            if (!keepConn) break;
                            continue;
                        }

                        requests[requestId] = new FastCgiRequestState
                        {
                            Role = role,
                            KeepConn = keepConn
                        };
                        continue;
                    }

                    if (!requests.TryGetValue(requestId, out FastCgiRequestState state))
                    {
                        byte[] unknownBody = new byte[8];
                        unknownBody[0] = type;
                        await WriteRecordAsync(stream, FcgiUnknownType, 0, unknownBody, cancellationToken);
                        continue;
                    }

                    switch (type)
                    {
                        case FcgiAbortRequest:
                            requests.Remove(requestId);
                            await WriteEndRequestAsync(stream, requestId, 0, FcgiRequestComplete, cancellationToken);
                            if (!state.KeepConn) return;
                            break;

                        case FcgiParams:
                            if (contentLength > 0)
                            {
                                state.ParamsStream.Write(content, 0, content.Length);
                            }
                            else
                            {
                                state.ParamsDone = true;
                            }
                            break;

                        case FcgiStdin:
                            if (contentLength > 0)
                            {
                                state.StdinStream.Write(content, 0, content.Length);
                            }
                            else
                            {
                                requests.Remove(requestId);
                                var fcgiParams = ParseNameValuePairs(state.ParamsStream.ToArray());
                                byte[] stdin = state.StdinStream.ToArray();

                                WebContext webCtx = WebContext.FromFastCgi(fcgiParams, stdin);
                                byte[] body = requestHandler(webCtx);

                                byte[] responsePayload = BuildCgiResponse(webCtx, body);
                                await WriteStdoutAsync(stream, requestId, responsePayload, cancellationToken);
                                await WriteEndRequestAsync(stream, requestId, 0, FcgiRequestComplete, cancellationToken);

                                if (!state.KeepConn)
                                {
                                    return;
                                }
                            }
                            break;
                    }
                }
            }
        }

        private static byte[] BuildCgiResponse(WebContext ctx, byte[] body)
        {
            body ??= Array.Empty<byte>();
            var headers = new StringBuilder();
            headers.Append("Status: ").Append(ctx.StatusCode).Append(' ').Append(GetReasonPhrase(ctx.StatusCode)).Append("\r\n");
            headers.Append("Content-Type: ").Append(ctx.ResponseContentType);
            if (ctx.ResponseContentType.StartsWith("text/", StringComparison.OrdinalIgnoreCase) && ctx.ResponseContentEncoding != null)
            {
                headers.Append("; charset=").Append(ctx.ResponseContentEncoding.WebName);
            }
            headers.Append("\r\n");
            headers.Append("Content-Length: ").Append(body.Length).Append("\r\n");

            foreach (Cookie cookie in ctx.ResponseCookies)
            {
                headers.Append("Set-Cookie: ").Append(cookie.Name).Append('=').Append(cookie.Value);
                if (!string.IsNullOrEmpty(cookie.Path))
                {
                    headers.Append("; Path=").Append(cookie.Path);
                }
                if (cookie.Expires != DateTime.MinValue)
                {
                    headers.Append("; Expires=").Append(cookie.Expires.ToUniversalTime().ToString("R", CultureInfo.InvariantCulture));
                }
                headers.Append("\r\n");
            }

            headers.Append("\r\n");
            byte[] headerBytes = Encoding.ASCII.GetBytes(headers.ToString());
            byte[] result = new byte[headerBytes.Length + body.Length];
            Buffer.BlockCopy(headerBytes, 0, result, 0, headerBytes.Length);
            Buffer.BlockCopy(body, 0, result, headerBytes.Length, body.Length);
            return result;
        }

        private static string GetReasonPhrase(int statusCode) => statusCode switch
        {
            200 => "OK",
            404 => "Not Found",
            500 => "Internal Server Error",
            _ => "OK"
        };

        private static async Task WriteStdoutAsync(Stream stream, ushort requestId, byte[] data, CancellationToken cancellationToken)
        {
            int offset = 0;
            while (offset < data.Length)
            {
                int chunk = Math.Min(MaxRecordContentLength, data.Length - offset);
                await WriteRecordAsync(stream, FcgiStdout, requestId, data.AsMemory(offset, chunk), cancellationToken);
                offset += chunk;
            }
            await WriteRecordAsync(stream, FcgiStdout, requestId, ReadOnlyMemory<byte>.Empty, cancellationToken);
        }

        private static Task WriteEndRequestAsync(Stream stream, ushort requestId, int appStatus, byte protocolStatus, CancellationToken cancellationToken)
        {
            byte[] content = new byte[8];
            BinaryPrimitives.WriteInt32BigEndian(content.AsSpan(0, 4), appStatus);
            content[4] = protocolStatus;
            return WriteRecordAsync(stream, FcgiEndRequest, requestId, content, cancellationToken);
        }

        private static async Task WriteRecordAsync(Stream stream, byte type, ushort requestId, ReadOnlyMemory<byte> content, CancellationToken cancellationToken)
        {
            byte[] header = new byte[8];
            header[0] = FcgiVersion1;
            header[1] = type;
            BinaryPrimitives.WriteUInt16BigEndian(header.AsSpan(2, 2), requestId);
            BinaryPrimitives.WriteUInt16BigEndian(header.AsSpan(4, 2), (ushort)content.Length);
            header[6] = 0;
            header[7] = 0;

            await stream.WriteAsync(header, cancellationToken);
            if (!content.IsEmpty)
            {
                await stream.WriteAsync(content, cancellationToken);
            }
            await stream.FlushAsync(cancellationToken);
        }

        private static Dictionary<string, string> ParseNameValuePairs(ReadOnlySpan<byte> data)
        {
            var result = new Dictionary<string, string>(StringComparer.Ordinal);
            int offset = 0;
            while (offset < data.Length)
            {
                if (!TryReadLength(data, ref offset, out int nameLen)) break;
                if (!TryReadLength(data, ref offset, out int valueLen)) break;
                if (offset + nameLen + valueLen > data.Length) break;

                string name = Encoding.UTF8.GetString(data.Slice(offset, nameLen));
                offset += nameLen;
                string value = Encoding.UTF8.GetString(data.Slice(offset, valueLen));
                offset += valueLen;

                result[name] = value;
            }
            return result;
        }

        private static bool TryReadLength(ReadOnlySpan<byte> data, ref int offset, out int length)
        {
            length = 0;
            if (offset >= data.Length) return false;
            byte b0 = data[offset++];
            if ((b0 & 0x80) == 0)
            {
                length = b0;
                return true;
            }

            if (offset + 3 > data.Length) return false;
            length = ((b0 & 0x7F) << 24)
                | (data[offset] << 16)
                | (data[offset + 1] << 8)
                | data[offset + 2];
            offset += 3;
            return true;
        }

        private static byte[] EncodeNameValuePairs(Dictionary<string, string> pairs)
        {
            using var ms = new MemoryStream();
            foreach (var kvp in pairs)
            {
                byte[] nameBytes = Encoding.UTF8.GetBytes(kvp.Key);
                byte[] valueBytes = Encoding.UTF8.GetBytes(kvp.Value);
                WriteLength(ms, nameBytes.Length);
                WriteLength(ms, valueBytes.Length);
                ms.Write(nameBytes, 0, nameBytes.Length);
                ms.Write(valueBytes, 0, valueBytes.Length);
            }
            return ms.ToArray();
        }

        private static void WriteLength(Stream stream, int length)
        {
            if (length < 128)
            {
                stream.WriteByte((byte)length);
            }
            else
            {
                byte[] buf = new byte[4];
                BinaryPrimitives.WriteInt32BigEndian(buf, length | unchecked((int)0x80000000));
                stream.Write(buf, 0, 4);
            }
        }
    }
}
