#include "ScriptTool.h"
#include "FrameToolPlugin.h"
#include "FJson.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <fstream>
#include <sstream>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace {

std::vector<std::string> splitList(const std::string& spec)
{
    std::vector<std::string> out;
    std::string cur;
    std::istringstream ss(spec);
    while (std::getline(ss, cur, ','))
    {
        // 去掉首尾空白
        const auto first = cur.find_first_not_of(" \t");
        if (first == std::string::npos)
            continue;
        const auto last = cur.find_last_not_of(" \t");
        out.push_back(cur.substr(first, last - first + 1));
    }
    return out;
}

std::string trim(const std::string& s)
{
    const auto b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos)
        return std::string();
    const auto e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}

// 宿主可执行文件：<exe目录>/Bin/ScriptHost/ScriptHost.dll
std::string hostDllPath()
{
    std::string exeDir;
#ifdef _WIN32
    wchar_t wbuf[MAX_PATH * 4]{};
    const DWORD n = GetModuleFileNameW(nullptr, wbuf, static_cast<DWORD>(sizeof(wbuf) / sizeof(wbuf[0]) - 1));
    if (n > 0)
    {
        std::wstring w(wbuf, n);
        const size_t slash = w.find_last_of(L"\\/");
        if (slash != std::wstring::npos)
            w.resize(slash);
        const int need = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
        if (need > 0)
        {
            exeDir.resize(static_cast<size_t>(need));
            WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), exeDir.data(), need, nullptr, nullptr);
        }
    }
#else
    char buf[4096]{};
    const ssize_t n = ::readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n > 0)
    {
        std::string exe(buf, static_cast<size_t>(n));
        const size_t slash = exe.find_last_of('/');
        if (slash != std::string::npos)
            exeDir = exe.substr(0, slash);
    }
#endif
    return exeDir + "/Bin/ScriptHost/ScriptHost.dll";
}

bool fileExists(const std::string& path)
{
    std::ifstream f(path, std::ios::binary);
    return f.good();
}

std::string readWholeFile(const std::string& path)
{
    std::ifstream f(path, std::ios::binary);
    if (!f)
        return std::string();
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

} // namespace

// =============================================================================
// 脚本宿主子进程（平台原生实现，无 Qt 依赖）
// =============================================================================
struct ScriptHostProcess
{
    std::string readBuf; // 已读未消费字节

    bool start(const std::string& program, const std::vector<std::string>& args);
    bool running() const;
    bool writeAll(const std::string& data);
    bool readLine(std::string& line, int timeoutMs); // 读一行（去掉行尾），超时/EOF 返回 false
    void stop();

#ifdef _WIN32
    HANDLE proc{ nullptr };
    HANDLE inW{ nullptr };
    HANDLE outR{ nullptr };
#else
    pid_t pid{ -1 };
    int   inW{ -1 };
    int   outR{ -1 };
#endif
};

bool ScriptHostProcess::running() const
{
#ifdef _WIN32
    return proc != nullptr && WaitForSingleObject(proc, 0) == WAIT_TIMEOUT;
#else
    if (pid <= 0)
        return false;
    int status = 0;
    return waitpid(pid, &status, WNOHANG) == 0;
#endif
}

bool ScriptHostProcess::start(const std::string& program, const std::vector<std::string>& args)
{
#ifdef _WIN32
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE inR = nullptr, outW = nullptr;
    if (!CreatePipe(&inR, &inW, &sa, 0))
        return false;
    if (!CreatePipe(&outR, &outW, &sa, 0))
    {
        CloseHandle(inR);
        CloseHandle(inW);
        return false;
    }
    SetHandleInformation(inW, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(outR, HANDLE_FLAG_INHERIT, 0);

    // stderr 丢弃（ScriptHost 的日志走 stdout 的 JSON 行，避免污染解析）
    SECURITY_ATTRIBUTES saNul = sa;
    HANDLE nulW = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &saNul, OPEN_EXISTING, 0, nullptr);

    // 命令行：UTF-8 → UTF-16，参数逐个加引号
    auto widen = [](const std::string& s) {
        std::wstring w;
        if (s.empty())
            return w;
        const int need = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
        if (need <= 0)
            return w;
        w.resize(static_cast<size_t>(need));
        MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), w.data(), need);
        return w;
    };
    std::wstring cmd = L"\"" + widen(program) + L"\"";
    for (const auto& a : args)
        cmd += L" \"" + widen(a) + L"\"";

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdInput = inR;
    si.hStdOutput = outW;
    si.hStdError = nulW;

    PROCESS_INFORMATION pi{};
    std::vector<wchar_t> cmdBuf(cmd.begin(), cmd.end());
    cmdBuf.push_back(L'\0');
    const BOOL ok = CreateProcessW(nullptr, cmdBuf.data(), nullptr, nullptr, TRUE,
                                   CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    // 父进程端不再需要子进程侧的句柄
    CloseHandle(inR);
    CloseHandle(outW);
    if (nulW != INVALID_HANDLE_VALUE)
        CloseHandle(nulW);
    if (!ok)
    {
        CloseHandle(inW);
        CloseHandle(outR);
        inW = nullptr;
        outR = nullptr;
        return false;
    }
    CloseHandle(pi.hThread);
    proc = pi.hProcess;
    readBuf.clear();
    return true;
#else
    int inPipe[2]{ -1, -1 };
    int outPipe[2]{ -1, -1 };
    if (pipe(inPipe) != 0)
        return false;
    if (pipe(outPipe) != 0)
    {
        close(inPipe[0]);
        close(inPipe[1]);
        return false;
    }
    const pid_t p = fork();
    if (p < 0)
    {
        close(inPipe[0]);
        close(inPipe[1]);
        close(outPipe[0]);
        close(outPipe[1]);
        return false;
    }
    if (p == 0)
    {
        dup2(inPipe[0], STDIN_FILENO);
        dup2(outPipe[1], STDOUT_FILENO);
        const int devnull = open("/dev/null", O_WRONLY);
        if (devnull >= 0)
            dup2(devnull, STDERR_FILENO);
        close(inPipe[0]);
        close(inPipe[1]);
        close(outPipe[0]);
        close(outPipe[1]);
        std::vector<std::string> argv;
        argv.push_back(program);
        for (const auto& a : args)
            argv.push_back(a);
        std::vector<char*> cargv;
        for (auto& s : argv)
            cargv.push_back(s.data());
        cargv.push_back(nullptr);
        execvp(program.c_str(), cargv.data());
        _exit(127);
    }
    close(inPipe[0]);
    close(outPipe[1]);
    pid = p;
    inW = inPipe[1];
    outR = outPipe[0];
    readBuf.clear();
    return true;
#endif
}

bool ScriptHostProcess::writeAll(const std::string& data)
{
#ifdef _WIN32
    size_t off = 0;
    while (off < data.size())
    {
        DWORD wr = 0;
        if (!WriteFile(inW, data.data() + off, static_cast<DWORD>(data.size() - off), &wr, nullptr) || wr == 0)
            return false;
        off += wr;
    }
    return true;
#else
    size_t off = 0;
    while (off < data.size())
    {
        const ssize_t n = ::write(inW, data.data() + off, data.size() - off);
        if (n <= 0)
        {
            if (n < 0 && errno == EINTR)
                continue;
            return false;
        }
        off += static_cast<size_t>(n);
    }
    return true;
#endif
}

bool ScriptHostProcess::readLine(std::string& line, int timeoutMs)
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    for (;;)
    {
        const size_t nl = readBuf.find('\n');
        if (nl != std::string::npos)
        {
            line = readBuf.substr(0, nl);
            readBuf.erase(0, nl + 1);
            line = trim(line);
            return true;
        }
        if (std::chrono::steady_clock::now() >= deadline)
            return false;

        // 尝试读一批字节
#ifdef _WIN32
        DWORD avail = 0;
        if (!PeekNamedPipe(outR, nullptr, 0, nullptr, &avail, nullptr))
            return false;
        if (avail == 0)
        {
            if (WaitForSingleObject(proc, 0) == WAIT_OBJECT_0)
            {
                // 进程已退出：把管道剩余读干，仍无换行则视为 EOF
                if (!PeekNamedPipe(outR, nullptr, 0, nullptr, &avail, nullptr) || avail == 0)
                    return false;
            }
            else
            {
                Sleep(2);
                continue;
            }
        }
        char buf[4096];
        DWORD got = 0;
        if (ReadFile(outR, buf, sizeof(buf), &got, nullptr) && got > 0)
            readBuf.append(buf, got);
#else
        pollfd pfd{};
        pfd.fd = outR;
        pfd.events = POLLIN;
        const int pr = poll(&pfd, 1, 5);
        if (pr > 0 && (pfd.revents & (POLLIN | POLLHUP)))
        {
            char buf[4096];
            const ssize_t got = ::read(outR, buf, sizeof(buf));
            if (got > 0)
                readBuf.append(buf, static_cast<size_t>(got));
            else if (got == 0)
                return false;
        }
        else if (pr == 0 && !running())
        {
            return false;
        }
#endif
    }
}

void ScriptHostProcess::stop()
{
#ifdef _WIN32
    if (proc)
    {
        if (WaitForSingleObject(proc, 0) == WAIT_TIMEOUT)
            TerminateProcess(proc, 1);
        WaitForSingleObject(proc, 1000);
        CloseHandle(proc);
        proc = nullptr;
    }
    if (inW) { CloseHandle(inW); inW = nullptr; }
    if (outR) { CloseHandle(outR); outR = nullptr; }
#else
    if (pid > 0)
    {
        kill(pid, SIGKILL);
        int status = 0;
        waitpid(pid, &status, 0);
        pid = -1;
    }
    if (inW >= 0) { close(inW); inW = -1; }
    if (outR >= 0) { close(outR); outR = -1; }
#endif
    readBuf.clear();
}

ScriptTool::ScriptTool() = default;

ScriptTool::~ScriptTool()
{
    stopHost();
}

std::string ScriptTool::ToolName()
{
    return "ScriptTool";
}

std::vector<std::string> ScriptTool::splitSpec(const std::string& spec) const
{
    return splitList(spec);
}

void ScriptTool::GetTerminals(std::vector<FTerminal>& terminals) const
{
    // 输入/输出终端由参数里的名字列表决定，全部按 Double 处理
    for (const std::string& name : splitList(m_inputs))
    {
        FTerminal t;
        t.name = name;
        t.type = PinType::Double;
        t.isInput = true;
        t.optional = true;
        terminals.push_back(t);
    }
    for (const std::string& name : splitList(m_outputs))
    {
        FTerminal t;
        t.name = name;
        t.type = PinType::Double;
        t.isInput = false;
        terminals.push_back(t);
    }
}

void ScriptTool::stopHost()
{
    if (!m_host)
        return;
    m_host->stop();
    m_host.reset();
}

bool ScriptTool::ensureHost()
{
    if (m_host && m_host->running())
        return true;

    const std::string dll = hostDllPath();
    if (!fileExists(dll))
    {
        m_lastError = "找不到脚本宿主：" + dll
            + "（需要先执行 dotnet publish，见 doc/script-tool.md）";
        return false;
    }

    m_host = std::make_unique<ScriptHostProcess>();
    if (!m_host->start("dotnet", { dll }))
    {
        m_lastError = "脚本宿主启动失败（请确认已安装 dotnet 并在 PATH 中）";
        m_host.reset();
        return false;
    }

    // 等就绪握手
    std::string ready;
    if (!m_host->readLine(ready, m_timeoutMs))
    {
        m_lastError = "脚本宿主未响应（等待就绪超时）";
        stopHost();
        return false;
    }
    if (ready.find("\"ready\":true") == std::string::npos)
    {
        m_lastError = "脚本宿主就绪消息异常：" + ready;
        stopHost();
        return false;
    }
    return true;
}

ToolResult ScriptTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult ScriptTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
{
    out.clear();
    m_lastError.clear();

    // 脚本内容优先用工具里存的那份；为空时兼容旧工程（从 sourcePath 读一次）
    std::string code = m_code;
    if (trim(code).empty() && !m_sourcePath.empty())
    {
        const std::string loaded = readWholeFile(m_sourcePath);
        if (!loaded.empty())
        {
            // 去掉 UTF-8 BOM
            if (loaded.size() >= 3 && static_cast<unsigned char>(loaded[0]) == 0xEF
                && static_cast<unsigned char>(loaded[1]) == 0xBB && static_cast<unsigned char>(loaded[2]) == 0xBF)
                code = loaded.substr(3);
            else
                code = loaded;
            m_code = code; // 读进来就留着，下次不必再读文件
        }
    }

    if (trim(code).empty())
    {
        m_lastError = "脚本内容为空，请打开脚本编辑器编写";
        return ToolResult::ToolError;
    }

    // 组装输入（只取数值终端）
    FJsonObject inputsObj;
    for (const auto& kv : in)
    {
        if (const auto* d = std::any_cast<double>(&kv.second))
            inputsObj[kv.first] = *d;
        else if (const auto* i = std::any_cast<int>(&kv.second))
            inputsObj[kv.first] = static_cast<double>(*i);
        else if (const auto* b = std::any_cast<bool>(&kv.second))
            inputsObj[kv.first] = *b ? 1.0 : 0.0;
    }

    FJsonObject req;
    req["cmd"] = FString("run");
    req["code"] = FString(code);
    req["inputs"] = inputsObj;

    const std::string payload = FJsonDocument(req).toJson(FJsonDocument::Compact).toStdString() + "\n";

    // 宿主异常就重启一次再试
    for (int attempt = 0; attempt < 2; ++attempt)
    {
        if (!ensureHost())
            return ToolResult::ToolError;

        if (!m_host->writeAll(payload))
        {
            m_lastError = "向脚本宿主写入失败";
            stopHost();
            continue;
        }

        std::string line;
        if (!m_host->readLine(line, m_timeoutMs))
        {
            // 超时：多半是脚本死循环，杀掉进程避免卡住产线
            m_lastError = "脚本执行超时（" + std::to_string(m_timeoutMs) + " ms），宿主已重启";
            stopHost();
            continue;
        }
        if (line.empty())
        {
            m_lastError = "脚本宿主没有返回结果";
            stopHost();
            continue;
        }

        const FJsonObject resp = FJsonDocument::fromJson(FByteArray::fromStdString(line)).object();
        if (resp.isEmpty())
        {
            m_lastError = "脚本宿主返回的内容无法解析：" + line.substr(0, 120);
            stopHost();
            continue;
        }

        if (!resp.value("ok").toBool(false))
        {
            m_lastError = resp.value("error").toString().toStdString();
            return ToolResult::ToolError; // 脚本自身错误：宿主还活着，不重启
        }

        const FJsonObject outs = resp.value("outputs").toObject();
        for (const auto& kv : outs.members())
            out[kv.first] = kv.second.toDouble();

        return ToolResult::ToolOk;
    }

    return ToolResult::ToolError;
}

void ScriptTool::LoadParam(std::string strFilePath)
{
    (void)strFilePath;
}

void ScriptTool::SaveParam(std::string strFilePath)
{
    (void)strFilePath;
}

std::string ScriptTool::SaveParamsToJson() const
{
    FJsonObject o;
    o["code"] = FString(m_code);
    o["sourcePath"] = FString(m_sourcePath);
    o["inputs"] = FString(m_inputs);
    o["outputs"] = FString(m_outputs);
    o["timeoutMs"] = m_timeoutMs;
    return FJsonDocument(o).toJson(FJsonDocument::Compact).toStdString();
}

void ScriptTool::LoadParamsFromJson(const std::string& json)
{
    const FJsonObject o = FJsonDocument::fromJson(FByteArray::fromStdString(json)).object();
    m_code = o["code"].toString(FString(m_code)).toStdString();
    m_sourcePath = o["sourcePath"].toString(FString(m_sourcePath)).toStdString();
    // 旧工程只有 scriptPath：当作来源文件，执行时会读一次并缓存进 m_code
    if (m_code.empty() && o.contains("scriptPath"))
        m_sourcePath = o["scriptPath"].toString().toStdString();
    m_inputs = o["inputs"].toString(FString(m_inputs)).toStdString();
    m_outputs = o["outputs"].toString(FString(m_outputs)).toStdString();
    m_timeoutMs = o["timeoutMs"].toInt(m_timeoutMs);
}

VF_REGISTER_TOOL_ICON(ScriptTool, "ScriptTool", "C# 脚本", "逻辑", "script");
