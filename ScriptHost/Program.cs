// VisionFrame 脚本宿主：常驻进程，通过 stdin/stdout 行式 JSON 与主程序通信。
//
// 协议
//   启动完成：{"ok":true,"ready":true}
//   请求：    {"cmd":"run","code":"<C# 脚本>","inputs":{"score":0.95}}
//   响应：    {"ok":true,"outputs":{...},"error":""}
//
// 脚本约定
//   - 直接写 C# 语句，最后表达式即返回值
//   - 通过全局变量 Inputs 读取输入（Dictionary<string,double>）
//   - 返回 double / Dictionary<string,double> / 匿名对象，都会转成输出终端
using System.Collections.Generic;
using System.Text.Json;
using Microsoft.CodeAnalysis.CSharp.Scripting;
using Microsoft.CodeAnalysis.Scripting;

namespace VisionFrame.ScriptHost
{
    // 脚本可访问的全局变量
    public class ScriptGlobals
    {
        public Dictionary<string, double> Inputs { get; set; } = new();
    }

    public static class Program
    {
        private static Script<object> _cached;
        private static string _cachedCode = string.Empty;

        private static ScriptOptions BuildOptions()
        {
            return ScriptOptions.Default
                .AddReferences(typeof(object).Assembly, typeof(Enumerable).Assembly)
                .AddImports("System", "System.Collections.Generic", "System.Linq");
        }

        public static async Task<int> Main()
        {
            var output = Console.Out;

            // 告知主程序已就绪
            output.WriteLine("{\"ok\":true,\"ready\":true}");
            output.Flush();

            string line;
            while ((line = Console.In.ReadLine()) != null)
            {
                if (line.Length == 0)
                    continue;

                string reply;
                try
                {
                    reply = await HandleAsync(line);
                }
                catch (Exception ex)
                {
                    reply = JsonSerializer.Serialize(new
                    {
                        ok = false,
                        outputs = new Dictionary<string, object>(),
                        error = ex.Message
                    });
                }

                output.WriteLine(reply);
                output.Flush();
            }
            return 0;
        }

        private static async Task<string> HandleAsync(string line)
        {
            using var doc = JsonDocument.Parse(line);
            var root = doc.RootElement;

            var cmd = root.TryGetProperty("cmd", out var c) ? c.GetString() : "run";
            if (cmd == "ping")
                return "{\"ok\":true,\"outputs\":{},\"error\":\"\"}";

            var code = root.TryGetProperty("code", out var codeEl) ? (codeEl.GetString() ?? "") : "";
            if (string.IsNullOrWhiteSpace(code))
                return Fail("脚本内容为空");

            var inputs = new Dictionary<string, double>();
            if (root.TryGetProperty("inputs", out var ins) && ins.ValueKind == JsonValueKind.Object)
            {
                foreach (var p in ins.EnumerateObject())
                {
                    if (p.Value.ValueKind == JsonValueKind.Number)
                        inputs[p.Name] = p.Value.GetDouble();
                    else if (p.Value.ValueKind == JsonValueKind.True)
                        inputs[p.Name] = 1.0;
                    else if (p.Value.ValueKind == JsonValueKind.False)
                        inputs[p.Name] = 0.0;
                }
            }

            // 编译缓存：代码没变就不再编译（Roslyn 首次编译约几百毫秒）
            if (_cached == null || code != _cachedCode)
            {
                _cached = CSharpScript.Create(code, BuildOptions(), typeof(ScriptGlobals));
                _cached.Compile();
                _cachedCode = code;
            }

            var state = await _cached.RunAsync(new ScriptGlobals { Inputs = inputs });
            var outputs = ToOutputs(state.ReturnValue);

            return JsonSerializer.Serialize(new { ok = true, outputs, error = "" });
        }

        private static Dictionary<string, object> ToOutputs(object result)
        {
            var outs = new Dictionary<string, object>();
            switch (result)
            {
                case null:
                    break;

                case double d:
                    outs["result"] = d;
                    break;

                case bool b:
                    outs["result"] = b ? 1.0 : 0.0;
                    break;

                case IDictionary<string, double> map:
                    foreach (var kv in map)
                        outs[kv.Key] = kv.Value;
                    break;

                default:
                    // 匿名对象 / 普通对象：反射取公共属性
                    foreach (var prop in result.GetType().GetProperties())
                    {
                        if (prop.GetIndexParameters().Length > 0)
                            continue;
                        var v = prop.GetValue(result);
                        if (v is double dv)
                            outs[prop.Name] = dv;
                        else if (v is bool bv)
                            outs[prop.Name] = bv ? 1.0 : 0.0;
                        else if (v is int iv)
                            outs[prop.Name] = (double)iv;
                        else if (v != null && double.TryParse(v.ToString(), out var parsed))
                            outs[prop.Name] = parsed;
                    }
                    break;
            }
            return outs;
        }

        private static string Fail(string msg) =>
            JsonSerializer.Serialize(new { ok = false, outputs = new Dictionary<string, object>(), error = msg });
    }
}
