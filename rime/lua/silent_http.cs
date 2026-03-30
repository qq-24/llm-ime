// silent_http.cs — 无窗口 HTTP 请求工具
// 编译: csc /target:winexe /out:silent_http.exe silent_http.cs
// 用法: silent_http.exe POST "http://127.0.0.1:5000/candidates" "输出文件路径" ["请求体"] ["Header1:Value1" "Header2:Value2" ...]
using System;
using System.IO;
using System.Net;
using System.Text;

class Program
{
    static void Main(string[] args)
    {
        if (args.Length < 3)
        {
            File.WriteAllText(args.Length > 2 ? args[2] : "error.txt", "\nERROR");
            return;
        }

        string method = args[0];
        string url = args[1];
        string outFile = args[2];
        string body = args.Length > 3 ? args[3] : null;

        try
        {
            ServicePointManager.SecurityProtocol = SecurityProtocolType.Tls12;
            HttpWebRequest req = (HttpWebRequest)WebRequest.Create(url);
            req.Method = method;
            req.Timeout = 30000;

            // 解析 headers（从第5个参数开始）
            for (int i = 4; i < args.Length; i++)
            {
                int sep = args[i].IndexOf(':');
                if (sep > 0)
                {
                    string key = args[i].Substring(0, sep).Trim();
                    string val = args[i].Substring(sep + 1).Trim();
                    if (key.Equals("Content-Type", StringComparison.OrdinalIgnoreCase))
                        req.ContentType = val;
                    else if (key.Equals("Authorization", StringComparison.OrdinalIgnoreCase))
                        req.Headers["Authorization"] = val;
                    else
                        req.Headers[key] = val;
                }
            }

            if (body != null)
            {
                if (req.ContentType == null)
                    req.ContentType = "application/json";
                byte[] data = Encoding.UTF8.GetBytes(body);
                req.ContentLength = data.Length;
                using (Stream s = req.GetRequestStream())
                    s.Write(data, 0, data.Length);
            }

            using (HttpWebResponse resp = (HttpWebResponse)req.GetResponse())
            using (StreamReader reader = new StreamReader(resp.GetResponseStream(), Encoding.UTF8))
            {
                string content = reader.ReadToEnd();
                File.WriteAllText(outFile, content + "\n" + (int)resp.StatusCode, Encoding.UTF8);
            }
        }
        catch (WebException ex)
        {
            if (ex.Response != null)
            {
                using (StreamReader reader = new StreamReader(ex.Response.GetResponseStream(), Encoding.UTF8))
                {
                    string content = reader.ReadToEnd();
                    int code = (int)((HttpWebResponse)ex.Response).StatusCode;
                    File.WriteAllText(outFile, content + "\n" + code, Encoding.UTF8);
                }
            }
            else
            {
                File.WriteAllText(outFile, ex.Message + "\n0", Encoding.UTF8);
            }
        }
        catch (Exception ex)
        {
            File.WriteAllText(outFile, ex.Message + "\n0", Encoding.UTF8);
        }
    }
}
