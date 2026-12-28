#include "pch.h"
#include "FrameToolBase.h"

#include <filesystem>
#include <mutex>

// 存活实例计数：构造 +1 / 析构 -1。内存泄漏排查诊断用（配合宿主 diag 日志采样）。
std::atomic<int> FrameToolBase::s_liveCount{ 0 };

namespace
{
std::mutex g_projectDirMutex;
std::string g_projectDir;

// 统一按 UTF-8 进出 std::filesystem，避免中文目录在窄字符 API 下乱码。
std::filesystem::path pathFromUtf8(const std::string& s)
{
#if defined(__cpp_char8_t)
	return std::filesystem::path(std::u8string(s.begin(), s.end()));
#else
	return std::filesystem::u8path(s);
#endif
}

std::string pathToUtf8(const std::filesystem::path& p)
{
#if defined(__cpp_char8_t)
	const std::u8string u8 = p.u8string();
	return std::string(u8.begin(), u8.end());
#else
	return p.u8string();
#endif
}

bool isAbsolutePath(const std::string& p)
{
	if (p.empty())
		return false;
	// Windows 下根相对路径（/foo、\foo）也不按工程目录拼接
	if (p[0] == '/' || p[0] == '\\')
		return true;
	return pathFromUtf8(p).is_absolute();
}
}

FrameToolBase::FrameToolBase()
{
	++s_liveCount;
}

FrameToolBase::~FrameToolBase()
{
	--s_liveCount;
}

int FrameToolBase::liveToolCount()
{
	return s_liveCount.load();
}

void FrameToolBase::setProjectDir(const std::string& dir)
{
	std::lock_guard<std::mutex> lock(g_projectDirMutex);
	g_projectDir = dir;
}

std::string FrameToolBase::projectDir()
{
	std::lock_guard<std::mutex> lock(g_projectDirMutex);
	return g_projectDir;
}

std::string FrameToolBase::resolvePath(const std::string& path)
{
	if (path.empty() || isAbsolutePath(path))
		return path;
	const std::string dir = projectDir();
	if (dir.empty())
		return path;
	return pathToUtf8((pathFromUtf8(dir) / pathFromUtf8(path)).lexically_normal());
}

std::string FrameToolBase::resolveWritePath(const std::string& path)
{
	const std::string full = resolvePath(path);
	if (full.empty())
		return full;
	std::error_code ec;
	const std::filesystem::path parent = pathFromUtf8(full).parent_path();
	if (!parent.empty())
		std::filesystem::create_directories(parent, ec);
	return full;
}
