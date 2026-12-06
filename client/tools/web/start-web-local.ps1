param(
    [int]$Port = 8080,
    [string]$ServerHost = "127.0.0.1",
    [string]$AllowedPorts = "44405,55901,55903,55919",
    [switch]$RebuildIndex,
    [switch]$NoBrowser
)

$ErrorActionPreference = "Stop"

$scriptDir = $PSScriptRoot
$repoRoot  = Split-Path (Split-Path (Split-Path $scriptDir -Parent) -Parent) -Parent
$webDir    = Join-Path $repoRoot "client\bin\Web"
$clientDir = Join-Path $repoRoot "client\bin\Client"
$bootList  = Join-Path $scriptDir "boot-files.txt"
$filesTxt  = Join-Path $clientDir "files.txt"

if ($env:MU_WEB_SERVER_HOST) { $ServerHost = $env:MU_WEB_SERVER_HOST }
if ($env:MU_WEB_PORT)        { $Port = [int]$env:MU_WEB_PORT }

if (-not (Test-Path (Join-Path $webDir "main.html"))) {
    throw "Khong tim thay $webDir\main.html. Hay tai artifact mu97k-web-client va giai nen vao client\bin\Web."
}

# 1. Generate client/bin/Client/files.txt if missing or requested (pure .NET, zero Python/Node needed)
if ($RebuildIndex -or -not (Test-Path $filesTxt)) {
    Write-Host "[1/2] Dang tao chi muc tai nguyen game (files.txt)..." -ForegroundColor Cyan
    $bootSet = New-Object 'System.Collections.Generic.HashSet[string]' ([System.StringComparer]::OrdinalIgnoreCase)
    if (Test-Path $bootList) {
        foreach ($line in [System.IO.File]::ReadAllLines($bootList)) {
            $t = $line.Trim()
            if ($t -and -not $t.StartsWith('#')) { [void]$bootSet.Add($t) }
        }
    }
    $entries = New-Object 'System.Collections.Generic.List[string]'
    $sha1 = [System.Security.Cryptography.SHA1]::Create()
    try {
        foreach ($folder in @("Content", "System")) {
            $base = Join-Path $clientDir $folder
            if (-not (Test-Path $base)) { continue }
            foreach ($file in [System.IO.Directory]::EnumerateFiles($base, "*", [System.IO.SearchOption]::AllDirectories)) {
                $rel = $file.Substring($clientDir.Length + 1).Replace('\', '/')
                if ($rel.ToLowerInvariant().StartsWith("content/audio/sound/dances/")) { continue }
                $info = New-Object System.IO.FileInfo($file)
                $stream = [System.IO.File]::OpenRead($file)
                try {
                    $hashBytes = $sha1.ComputeHash($stream)
                } finally {
                    $stream.Dispose()
                }
                $ver = ([System.BitConverter]::ToString($hashBytes) -replace '-', '').ToLowerInvariant().Substring(0, 10)
                $flag = if ($bootSet.Contains($rel)) { "b" } else { "" }
                $entries.Add("$rel`t$($info.Length)`t$flag`t$ver")
            }
        }
    } finally {
        $sha1.Dispose()
    }
    $entries.Sort([System.StringComparer]::OrdinalIgnoreCase)
    [System.IO.File]::WriteAllText($filesTxt, ($entries -join "`n") + "`n", (New-Object System.Text.UTF8Encoding($false)))
    Write-Host "      Da tao $($entries.Count) muc -> $filesTxt" -ForegroundColor Green
} else {
    Write-Host "[1/2] Da co chi muc $filesTxt (bo qua tao lai)." -ForegroundColor DarkGray
}

# 2. Inline C# HTTP + RFC 6455 WebSocket <-> TCP Server (COOP/COEP + Range + /play/ws)
$csCode = @'
using System;
using System.Collections.Generic;
using System.IO;
using System.Net;
using System.Net.Sockets;
using System.Security.Cryptography;
using System.Text;
using System.Threading;

public sealed class MuWebLocalServer
{
    private readonly string _webDir;
    private readonly string _clientDir;
    private readonly string _serverHost;
    private readonly HashSet<int> _allowedPorts;
    private readonly TcpListener _listener;
    private volatile bool _running;

    public MuWebLocalServer(string webDir, string clientDir, int port, string serverHost, int[] allowedPorts)
    {
        _webDir = Path.GetFullPath(webDir);
        _clientDir = Path.GetFullPath(clientDir);
        _serverHost = serverHost;
        _allowedPorts = new HashSet<int>(allowedPorts);
        _listener = new TcpListener(IPAddress.Any, port);
    }

    public void Start()
    {
        _running = true;
        _listener.Start();
        while (_running)
        {
            TcpClient client;
            try { client = _listener.AcceptTcpClient(); }
            catch { break; }
            client.NoDelay = true;
            ThreadPool.QueueUserWorkItem(_ => HandleClient(client));
        }
    }

    public void Stop()
    {
        _running = false;
        try { _listener.Stop(); } catch { }
    }

    private static string ReadHeaderBlock(NetworkStream stream, out byte[] leftover)
    {
        var ms = new MemoryStream();
        var buf = new byte[4096];
        int headerEnd = -1;
        while (ms.Length < 65536)
        {
            int n = stream.Read(buf, 0, buf.Length);
            if (n <= 0) { leftover = new byte[0]; return null; }
            ms.Write(buf, 0, n);
            var arr = ms.ToArray();
            for (int i = 0; i <= arr.Length - 4; i++)
            {
                if (arr[i] == 13 && arr[i + 1] == 10 && arr[i + 2] == 13 && arr[i + 3] == 10)
                {
                    headerEnd = i + 4;
                    break;
                }
            }
            if (headerEnd >= 0)
            {
                int rem = arr.Length - headerEnd;
                leftover = new byte[rem];
                if (rem > 0) Buffer.BlockCopy(arr, headerEnd, leftover, 0, rem);
                return Encoding.ASCII.GetString(arr, 0, headerEnd - 4);
            }
        }
        leftover = new byte[0];
        return null;
    }

    private void HandleClient(TcpClient client)
    {
        try
        {
            using (client)
            using (var stream = client.GetStream())
            {
                stream.ReadTimeout = 15000;
                byte[] leftover;
                string headerText = ReadHeaderBlock(stream, out leftover);
                if (string.IsNullOrEmpty(headerText)) return;

                var lines = headerText.Split(new[] { "\r\n" }, StringSplitOptions.None);
                if (lines.Length == 0) return;
                var reqParts = lines[0].Split(' ');
                if (reqParts.Length < 2) return;
                string method = reqParts[0].ToUpperInvariant();
                string rawUrl = reqParts[1];

                var headers = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
                for (int i = 1; i < lines.Length; i++)
                {
                    int colon = lines[i].IndexOf(':');
                    if (colon > 0)
                    {
                        headers[lines[i].Substring(0, colon).Trim()] = lines[i].Substring(colon + 1).Trim();
                    }
                }

                string pathOnly = rawUrl;
                string query = "";
                int qIdx = rawUrl.IndexOf('?');
                if (qIdx >= 0)
                {
                    pathOnly = rawUrl.Substring(0, qIdx);
                    query = rawUrl.Substring(qIdx + 1);
                }

                // WebSocket bridge: /play/ws?port=44405
                if (pathOnly.Equals("/play/ws", StringComparison.OrdinalIgnoreCase) &&
                    headers.ContainsKey("Upgrade") &&
                    headers["Upgrade"].IndexOf("websocket", StringComparison.OrdinalIgnoreCase) >= 0)
                {
                    stream.ReadTimeout = Timeout.Infinite;
                    HandleWebSocket(client, stream, query, headers, leftover);
                    return;
                }

                // Static file serving with COOP/COEP/CORP + Range
                ServeStatic(stream, method, pathOnly, headers);
            }
        }
        catch { }
    }

    private static string GetMimeType(string filePath)
    {
        string ext = Path.GetExtension(filePath).ToLowerInvariant();
        switch (ext)
        {
            case ".html": return "text/html; charset=utf-8";
            case ".js":   return "text/javascript; charset=utf-8";
            case ".wasm": return "application/wasm";
            case ".css":  return "text/css; charset=utf-8";
            case ".png":  return "image/png";
            case ".jpg":
            case ".jpeg": return "image/jpeg";
            case ".ico":  return "image/x-icon";
            case ".json": return "application/json; charset=utf-8";
            case ".txt":  return "text/plain; charset=utf-8";
            case ".mp3":  return "audio/mpeg";
            case ".wav":  return "audio/wav";
            default:      return "application/octet-stream";
        }
    }

    private void ServeStatic(NetworkStream stream, string method, string pathOnly, Dictionary<string, string> headers)
    {
        string clean = Uri.UnescapeDataString(pathOnly);
        string baseDir, rel;
        if (clean.StartsWith("/game/", StringComparison.OrdinalIgnoreCase))
        {
            baseDir = _clientDir;
            rel = clean.Substring(6).Replace('/', Path.DirectorySeparatorChar);
        }
        else if (clean.StartsWith("/jugar/", StringComparison.OrdinalIgnoreCase))
        {
            string sub = clean.Substring(7);
            if (sub.StartsWith("game/", StringComparison.OrdinalIgnoreCase))
            {
                baseDir = _clientDir;
                rel = sub.Substring(5).Replace('/', Path.DirectorySeparatorChar);
            }
            else
            {
                baseDir = _webDir;
                rel = string.IsNullOrEmpty(sub) ? "main.html" : sub.Replace('/', Path.DirectorySeparatorChar);
            }
        }
        else
        {
            baseDir = _webDir;
            rel = (clean == "/" || clean == "/play" || clean == "/jugar") ? "main.html" : clean.TrimStart('/').Replace('/', Path.DirectorySeparatorChar);
        }

        string full = Path.GetFullPath(Path.Combine(baseDir, rel));
        if (!full.StartsWith(baseDir, StringComparison.OrdinalIgnoreCase) || !File.Exists(full))
        {
            WriteSimpleResponse(stream, "404 Not Found", "text/plain", "Not Found");
            return;
        }

        var fi = new FileInfo(full);
        long totalLen = fi.Length;
        long start = 0;
        long end = totalLen - 1;
        bool isPartial = false;

        string rangeHeader;
        if (headers.TryGetValue("Range", out rangeHeader) && rangeHeader.StartsWith("bytes=", StringComparison.OrdinalIgnoreCase))
        {
            string spec = rangeHeader.Substring(6).Split(',')[0].Trim();
            var parts = spec.Split('-');
            if (parts.Length == 2 && long.TryParse(parts[0], out start))
            {
                if (!string.IsNullOrEmpty(parts[1]) && long.TryParse(parts[1], out end))
                {
                    if (end >= totalLen) end = totalLen - 1;
                }
                else
                {
                    end = totalLen - 1;
                }
                if (start >= 0 && start <= end) isPartial = true;
                else { start = 0; end = totalLen - 1; }
            }
        }

        long contentLen = Math.Max(0, end - start + 1);
        string mime = GetMimeType(full);
        var sb = new StringBuilder();
        sb.Append(isPartial ? "HTTP/1.1 206 Partial Content\r\n" : "HTTP/1.1 200 OK\r\n");
        sb.Append("Content-Type: ").Append(mime).Append("\r\n");
        sb.Append("Content-Length: ").Append(contentLen).Append("\r\n");
        sb.Append("Accept-Ranges: bytes\r\n");
        if (isPartial)
            sb.AppendFormat("Content-Range: bytes {0}-{1}/{2}\r\n", start, end, totalLen);
        sb.Append("Cross-Origin-Opener-Policy: same-origin\r\n");
        sb.Append("Cross-Origin-Embedder-Policy: require-corp\r\n");
        sb.Append("Cross-Origin-Resource-Policy: same-origin\r\n");
        sb.Append("Cache-Control: no-cache\r\n");
        sb.Append("Connection: close\r\n\r\n");

        byte[] hdrBytes = Encoding.ASCII.GetBytes(sb.ToString());
        stream.Write(hdrBytes, 0, hdrBytes.Length);
        if (method == "HEAD" || contentLen == 0) return;

        using (var fs = File.OpenRead(full))
        {
            if (start > 0) fs.Seek(start, SeekOrigin.Begin);
            var copyBuf = new byte[65536];
            long remaining = contentLen;
            while (remaining > 0)
            {
                int toRead = (int)Math.Min(copyBuf.Length, remaining);
                int read = fs.Read(copyBuf, 0, toRead);
                if (read <= 0) break;
                stream.Write(copyBuf, 0, read);
                remaining -= read;
            }
        }
    }

    private static void WriteSimpleResponse(NetworkStream stream, string status, string contentType, string body)
    {
        byte[] bodyBytes = Encoding.UTF8.GetBytes(body);
        string resp = "HTTP/1.1 " + status + "\r\nContent-Type: " + contentType +
                      "\r\nContent-Length: " + bodyBytes.Length +
                      "\r\nCross-Origin-Opener-Policy: same-origin\r\nCross-Origin-Embedder-Policy: require-corp\r\nConnection: close\r\n\r\n";
        byte[] hdr = Encoding.ASCII.GetBytes(resp);
        stream.Write(hdr, 0, hdr.Length);
        stream.Write(bodyBytes, 0, bodyBytes.Length);
    }

    private static int ParsePort(string query)
    {
        foreach (var pair in query.Split('&'))
        {
            var kv = pair.Split('=');
            if (kv.Length == 2 && kv[0].Equals("port", StringComparison.OrdinalIgnoreCase))
            {
                int p;
                if (int.TryParse(Uri.UnescapeDataString(kv[1]), out p)) return p;
            }
        }
        return 0;
    }

    private static byte[] EncodeWsFrame(byte opcode, byte[] data, int offset, int count)
    {
        int hdrLen = count < 126 ? 2 : (count < 65536 ? 4 : 10);
        var frame = new byte[hdrLen + count];
        frame[0] = (byte)(0x80 | (opcode & 0x0F));
        if (count < 126)
        {
            frame[1] = (byte)count;
        }
        else if (count < 65536)
        {
            frame[1] = 126;
            frame[2] = (byte)((count >> 8) & 0xFF);
            frame[3] = (byte)(count & 0xFF);
        }
        else
        {
            frame[1] = 127;
            long len64 = count;
            for (int i = 0; i < 8; i++) frame[9 - i] = (byte)((len64 >> (i * 8)) & 0xFF);
        }
        if (count > 0) Buffer.BlockCopy(data, offset, frame, hdrLen, count);
        return frame;
    }

    private static bool ReadExact(Stream s, byte[] buf, int offset, int count, ref byte[] leftover, ref int leftPos)
    {
        int got = 0;
        if (leftover != null && leftPos < leftover.Length)
        {
            int take = Math.Min(count, leftover.Length - leftPos);
            Buffer.BlockCopy(leftover, leftPos, buf, offset, take);
            leftPos += take;
            got += take;
        }
        while (got < count)
        {
            int n = s.Read(buf, offset + got, count - got);
            if (n <= 0) return false;
            got += n;
        }
        return true;
    }

    private void HandleWebSocket(TcpClient wsClient, NetworkStream wsStream, string query, Dictionary<string, string> headers, byte[] leftover)
    {
        int targetPort = ParsePort(query);
        string secKey;
        if (!headers.TryGetValue("Sec-WebSocket-Key", out secKey) || !_allowedPorts.Contains(targetPort))
        {
            WriteSimpleResponse(wsStream, "403 Forbidden", "text/plain", "Forbidden");
            return;
        }

        string accept;
        using (var sha1 = SHA1.Create())
        {
            accept = Convert.ToBase64String(sha1.ComputeHash(Encoding.ASCII.GetBytes(secKey + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11")));
        }

        string subProto = "";
        string reqProto;
        if (headers.TryGetValue("Sec-WebSocket-Protocol", out reqProto) && !string.IsNullOrEmpty(reqProto))
        {
            subProto = reqProto.Split(',')[0].Trim();
        }

        var sb = new StringBuilder();
        sb.Append("HTTP/1.1 101 Switching Protocols\r\n");
        sb.Append("Upgrade: websocket\r\n");
        sb.Append("Connection: Upgrade\r\n");
        sb.Append("Sec-WebSocket-Accept: ").Append(accept).Append("\r\n");
        if (!string.IsNullOrEmpty(subProto))
            sb.Append("Sec-WebSocket-Protocol: ").Append(subProto).Append("\r\n");
        sb.Append("\r\n");
        byte[] hs = Encoding.ASCII.GetBytes(sb.ToString());
        wsStream.Write(hs, 0, hs.Length);

        TcpClient gameClient = null;
        try
        {
            gameClient = new TcpClient();
            gameClient.NoDelay = true;
            gameClient.Connect(_serverHost, targetPort);
            Console.WriteLine("[WS] Ket noi -> " + _serverHost + ":" + targetPort);
        }
        catch (Exception ex)
        {
            Console.WriteLine("[WS] Loi ket noi " + _serverHost + ":" + targetPort + " - " + ex.Message);
            try { var cf = EncodeWsFrame(0x8, new byte[0], 0, 0); wsStream.Write(cf, 0, cf.Length); } catch { }
            return;
        }

        using (gameClient)
        using (var gameStream = gameClient.GetStream())
        {
            object wsWriteLock = new object();
            bool open = true;

            // Pump Game TCP -> WebSocket binary frames
            var tcpToWs = new Thread(() =>
            {
                var buf = new byte[16384];
                try
                {
                    while (open)
                    {
                        int n = gameStream.Read(buf, 0, buf.Length);
                        if (n <= 0) break;
                        var frame = EncodeWsFrame(0x2, buf, 0, n);
                        lock (wsWriteLock) { wsStream.Write(frame, 0, frame.Length); }
                    }
                }
                catch { }
                finally
                {
                    open = false;
                    try { var cf = EncodeWsFrame(0x8, new byte[0], 0, 0); lock (wsWriteLock) { wsStream.Write(cf, 0, cf.Length); } } catch { }
                    try { wsClient.Close(); } catch { }
                }
            });
            tcpToWs.IsBackground = true;
            tcpToWs.Start();

            // Pump WebSocket frames -> Game TCP
            int leftPos = 0;
            var hdr2 = new byte[2];
            var extLen = new byte[8];
            var maskKey = new byte[4];
            var msgBuf = new MemoryStream();
            try
            {
                while (open)
                {
                    if (!ReadExact(wsStream, hdr2, 0, 2, ref leftover, ref leftPos)) break;
                    bool fin = (hdr2[0] & 0x80) != 0;
                    int opcode = hdr2[0] & 0x0F;
                    bool masked = (hdr2[1] & 0x80) != 0;
                    long payloadLen = hdr2[1] & 0x7F;
                    if (payloadLen == 126)
                    {
                        if (!ReadExact(wsStream, extLen, 0, 2, ref leftover, ref leftPos)) break;
                        payloadLen = (extLen[0] << 8) | extLen[1];
                    }
                    else if (payloadLen == 127)
                    {
                        if (!ReadExact(wsStream, extLen, 0, 8, ref leftover, ref leftPos)) break;
                        payloadLen = 0;
                        for (int i = 0; i < 8; i++) payloadLen = (payloadLen << 8) | extLen[i];
                    }
                    if (!masked || payloadLen < 0 || payloadLen > (1 << 20)) break;
                    if (!ReadExact(wsStream, maskKey, 0, 4, ref leftover, ref leftPos)) break;
                    var payload = new byte[payloadLen];
                    if (payloadLen > 0 && !ReadExact(wsStream, payload, 0, (int)payloadLen, ref leftover, ref leftPos)) break;
                    for (int i = 0; i < payload.Length; i++) payload[i] ^= maskKey[i & 3];

                    if (opcode == 0x8) break; // Close
                    if (opcode == 0x9)        // Ping -> Pong
                    {
                        var pong = EncodeWsFrame(0xA, payload, 0, payload.Length);
                        lock (wsWriteLock) { wsStream.Write(pong, 0, pong.Length); }
                        continue;
                    }
                    if (opcode == 0xA) continue; // Pong
                    msgBuf.Write(payload, 0, payload.Length);
                    if (fin)
                    {
                        var data = msgBuf.ToArray();
                        msgBuf.SetLength(0);
                        if (data.Length > 0) gameStream.Write(data, 0, data.Length);
                    }
                }
            }
            catch { }
            finally
            {
                open = false;
                try { gameClient.Close(); } catch { }
            }
        }
    }
}
'@

if (-not ("MuWebLocalServer" -as [type])) {
    Add-Type -TypeDefinition $csCode -Language CSharp
}

$portList = @($AllowedPorts.Split(',') | ForEach-Object { [int]$_.Trim() } | Where-Object { $_ -gt 0 })
$lanIp = (Get-NetIPAddress -AddressFamily IPv4 -ErrorAction SilentlyContinue |
    Where-Object { $_.IPAddress -notlike '127.*' -and $_.IPAddress -notlike '169.254.*' -and $_.PrefixOrigin -ne 'WellKnown' } |
    Select-Object -First 1 -ExpandProperty IPAddress)

Write-Host ""
Write-Host "==========================================================" -ForegroundColor Cyan
Write-Host "   MU Online 0.97k - Web Client Server (WASM + WebGPU)" -ForegroundColor Yellow
Write-Host "==========================================================" -ForegroundColor Cyan
Write-Host "  Mo tren may nay : http://127.0.0.1:$Port/" -ForegroundColor Green
if ($lanIp) {
    Write-Host "  Mo trong mang LAN: http://${lanIp}:$Port/" -ForegroundColor Green
}
Write-Host "  Game Server TCP : ${ServerHost} (cong: $($portList -join ', '))" -ForegroundColor White
Write-Host "  Thu muc Web     : $webDir" -ForegroundColor DarkGray
Write-Host "  Thu muc Game    : $clientDir" -ForegroundColor DarkGray
Write-Host "  Nhan Ctrl+C de dung server." -ForegroundColor DarkGray
Write-Host "==========================================================" -ForegroundColor Cyan
Write-Host ""

$srv = New-Object MuWebLocalServer($webDir, $clientDir, $Port, $ServerHost, $portList)
if (-not $NoBrowser) {
    Start-Process "http://127.0.0.1:$Port/"
}
try {
    $srv.Start()
} finally {
    $srv.Stop()
}
