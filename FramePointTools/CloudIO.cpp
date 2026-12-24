#include "CloudIO.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <unordered_map>
#include <vector>

namespace cloudio
{
namespace
{

std::string lower(std::string s)
{
    for (char& c : s)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

void trimLine(std::string& s)
{
    while (!s.empty() && (s.back() == '\r' || s.back() == '\n' || s.back() == ' ' || s.back() == '\t'))
        s.pop_back();
    size_t b = 0;
    while (b < s.size() && (s[b] == ' ' || s[b] == '\t'))
        ++b;
    if (b)
        s.erase(0, b);
}

std::vector<std::string> splitWs(const std::string& line)
{
    std::vector<std::string> out;
    std::istringstream ss(line);
    std::string tok;
    while (ss >> tok)
        out.push_back(tok);
    return out;
}

bool readPcd(const std::string& path, FPointCloud& out, std::string& err)
{
    std::ifstream f(path, std::ios::binary);
    if (!f)
    {
        err = "无法打开点云文件：" + path;
        return false;
    }

    std::vector<std::string> fields;
    std::vector<int> sizes;
    std::vector<std::string> types;
    std::vector<int> counts;
    std::string dataFormat;
    int width = 0, height = 1, pointsDeclared = -1;
    std::streampos dataPos = 0;

    std::string line;
    while (std::getline(f, line))
    {
        trimLine(line);
        if (line.empty() || line[0] == '#')
            continue;
        const auto toks = splitWs(line);
        if (toks.empty())
            continue;
        const std::string& key = toks[0];
        if (key == "FIELDS")
        {
            fields.assign(toks.begin() + 1, toks.end());
        }
        else if (key == "SIZE")
        {
            sizes.clear();
            for (size_t i = 1; i < toks.size(); ++i)
                sizes.push_back(std::atoi(toks[i].c_str()));
        }
        else if (key == "TYPE")
        {
            types.assign(toks.begin() + 1, toks.end());
        }
        else if (key == "COUNT")
        {
            counts.clear();
            for (size_t i = 1; i < toks.size(); ++i)
                counts.push_back(std::atoi(toks[i].c_str()));
        }
        else if (key == "WIDTH")
        {
            width = toks.size() > 1 ? std::atoi(toks[1].c_str()) : 0;
        }
        else if (key == "HEIGHT")
        {
            height = toks.size() > 1 ? std::atoi(toks[1].c_str()) : 1;
        }
        else if (key == "POINTS")
        {
            pointsDeclared = toks.size() > 1 ? std::atoi(toks[1].c_str()) : -1;
        }
        else if (key == "DATA")
        {
            dataFormat = toks.size() > 1 ? lower(toks[1]) : "ascii";
            dataPos = f.tellg();
            break;
        }
    }

    if (fields.empty() || dataFormat.empty())
    {
        err = "PCD 文件头不完整（缺少 FIELDS 或 DATA）";
        return false;
    }
    if (sizes.empty())
        sizes.assign(fields.size(), 4);
    if (types.empty())
        types.assign(fields.size(), "F");
    if (counts.empty())
        counts.assign(fields.size(), 1);
    if (sizes.size() != fields.size() || types.size() != fields.size() || counts.size() != fields.size())
    {
        err = "PCD 文件头字段描述数量不一致";
        return false;
    }

    auto fieldIndex = [&](const char* name) -> int {
        for (size_t i = 0; i < fields.size(); ++i)
            if (fields[i] == name)
                return static_cast<int>(i);
        return -1;
    };
    const int ix = fieldIndex("x");
    const int iy = fieldIndex("y");
    const int iz = fieldIndex("z");
    if (ix < 0 || iy < 0 || iz < 0)
    {
        err = "PCD 文件缺少 x / y / z 字段";
        return false;
    }

    auto appendPoint = [&](float x, float y, float z) {
        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z))
            return;
        out.xyz.push_back(x);
        out.xyz.push_back(y);
        out.xyz.push_back(z);
    };

    if (dataFormat == "ascii")
    {
        int tokenOffset = 0;
        std::vector<int> fieldTokenStart(fields.size(), 0);
        for (size_t i = 0; i < fields.size(); ++i)
        {
            fieldTokenStart[i] = tokenOffset;
            tokenOffset += counts[i];
        }
        while (std::getline(f, line))
        {
            trimLine(line);
            if (line.empty())
                continue;
            const auto toks = splitWs(line);
            if (toks.size() < static_cast<size_t>(tokenOffset))
                continue;
            const float x = static_cast<float>(std::atof(toks[fieldTokenStart[ix]].c_str()));
            const float y = static_cast<float>(std::atof(toks[fieldTokenStart[iy]].c_str()));
            const float z = static_cast<float>(std::atof(toks[fieldTokenStart[iz]].c_str()));
            appendPoint(x, y, z);
        }
    }
    else if (dataFormat == "binary")
    {
        int pointStep = 0;
        std::vector<int> fieldOffset(fields.size(), 0);
        for (size_t i = 0; i < fields.size(); ++i)
        {
            fieldOffset[i] = pointStep;
            pointStep += sizes[i] * counts[i];
        }
        for (int idx : { ix, iy, iz })
        {
            if (types[idx] != "F" || sizes[idx] != 4)
            {
                err = "PCD binary 仅支持 float32 的 x/y/z 字段";
                return false;
            }
        }
        const int declared = pointsDeclared >= 0 ? pointsDeclared : width * height;
        if (declared <= 0)
        {
            err = "PCD binary 缺少有效的点数（POINTS / WIDTH / HEIGHT）";
            return false;
        }
        std::vector<char> buf(static_cast<size_t>(pointStep));
        out.xyz.reserve(static_cast<size_t>(declared) * 3);
        for (int i = 0; i < declared; ++i)
        {
            f.read(buf.data(), pointStep);
            if (f.gcount() != pointStep)
                break;
            float x = 0, y = 0, z = 0;
            std::memcpy(&x, buf.data() + fieldOffset[ix], 4);
            std::memcpy(&y, buf.data() + fieldOffset[iy], 4);
            std::memcpy(&z, buf.data() + fieldOffset[iz], 4);
            appendPoint(x, y, z);
        }
    }
    else
    {
        err = "不支持的 PCD DATA 类型：" + dataFormat + "（仅支持 ascii / binary）";
        return false;
    }

    if (out.empty())
    {
        err = "PCD 文件里没有有效点";
        return false;
    }
    return true;
}

bool readPlyAscii(const std::string& path, FPointCloud& out, std::string& err)
{
    std::ifstream f(path, std::ios::binary);
    if (!f)
    {
        err = "无法打开点云文件：" + path;
        return false;
    }

    int vertexCount = 0;
    bool inVertex = false;
    bool endHeader = false;
    std::string format;
    std::vector<std::string> propName;
    std::vector<std::string> propType;
    std::string line;
    while (std::getline(f, line))
    {
        trimLine(line);
        if (line.empty() || line[0] == '#')
            continue;
        const auto toks = splitWs(line);
        if (toks.empty())
            continue;
        if (toks[0] == "format" && toks.size() > 1)
            format = lower(toks[1]);
        else if (toks[0] == "element")
        {
            inVertex = toks.size() > 1 && toks[1] == "vertex";
            if (inVertex && toks.size() > 2)
                vertexCount = std::atoi(toks[2].c_str());
        }
        else if (toks[0] == "property" && inVertex)
        {
            if (toks.size() >= 3 && toks[1] != "list")
            {
                propType.push_back(toks[1]);
                propName.push_back(toks[2]);
            }
        }
        else if (toks[0] == "end_header")
        {
            endHeader = true;
            break;
        }
    }
    if (!endHeader || format != "ascii")
    {
        err = "仅支持 ASCII 格式的 PLY 文件";
        return false;
    }

    auto propIndex = [&](const char* n) -> int {
        for (size_t i = 0; i < propName.size(); ++i)
            if (propName[i] == n)
                return static_cast<int>(i);
        return -1;
    };
    const int ix = propIndex("x");
    const int iy = propIndex("y");
    const int iz = propIndex("z");
    const int ir = propIndex("red");
    const int ig = propIndex("green");
    const int ib = propIndex("blue");
    if (ix < 0 || iy < 0 || iz < 0)
    {
        err = "PLY 文件缺少 x / y / z 属性";
        return false;
    }
    const bool hasColor = ir >= 0 && ig >= 0 && ib >= 0;
    if (hasColor)
        out.rgb.reserve(static_cast<size_t>(vertexCount) * 3);

    for (int i = 0; i < vertexCount && std::getline(f, line); ++i)
    {
        trimLine(line);
        const auto toks = splitWs(line);
        if (toks.size() < propName.size())
            continue;
        const float x = static_cast<float>(std::atof(toks[ix].c_str()));
        const float y = static_cast<float>(std::atof(toks[iy].c_str()));
        const float z = static_cast<float>(std::atof(toks[iz].c_str()));
        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z))
            continue;
        out.xyz.push_back(x);
        out.xyz.push_back(y);
        out.xyz.push_back(z);
        if (hasColor)
        {
            const int r = std::clamp(std::atoi(toks[ir].c_str()), 0, 255);
            const int g = std::clamp(std::atoi(toks[ig].c_str()), 0, 255);
            const int b = std::clamp(std::atoi(toks[ib].c_str()), 0, 255);
            out.rgb.push_back(static_cast<uint8_t>(r));
            out.rgb.push_back(static_cast<uint8_t>(g));
            out.rgb.push_back(static_cast<uint8_t>(b));
        }
    }
    if (out.empty())
    {
        err = "PLY 文件里没有有效点";
        return false;
    }
    return true;
}

bool readXyz(const std::string& path, FPointCloud& out, std::string& err)
{
    std::ifstream f(path);
    if (!f)
    {
        err = "无法打开点云文件：" + path;
        return false;
    }
    std::string line;
    int bad = 0;
    while (std::getline(f, line))
    {
        trimLine(line);
        if (line.empty() || line[0] == '#')
            continue;
        if (line.rfind("//", 0) == 0)
            continue;
        for (char& c : line)
            if (c == ',' || c == ';' || c == '\t')
                c = ' ';
        const auto toks = splitWs(line);
        if (toks.size() < 3)
        {
            ++bad;
            continue;
        }
        char* endp = nullptr;
        const float x = std::strtof(toks[0].c_str(), &endp);
        if (endp == toks[0].c_str())
        {
            ++bad;
            continue;
        }
        const float y = std::strtof(toks[1].c_str(), &endp);
        const float z = std::strtof(toks[2].c_str(), &endp);
        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z))
            continue;
        out.xyz.push_back(x);
        out.xyz.push_back(y);
        out.xyz.push_back(z);
    }
    if (out.empty())
    {
        err = bad > 0 ? "XYZ 文件格式异常（需要每行 x y z）" : "XYZ 文件里没有有效点";
        return false;
    }
    return true;
}

} // namespace

std::string extensionOf(const std::string& path)
{
    const size_t dot = path.find_last_of('.');
    const size_t slash = path.find_last_of("/\\");
    if (dot == std::string::npos || (slash != std::string::npos && dot < slash))
        return std::string();
    return lower(path.substr(dot + 1));
}

bool load(const std::string& path, FPointCloud& out, std::string& err)
{
    out.clear();
    const std::string ext = extensionOf(path);
    if (ext.empty())
    {
        err = "点云文件缺少扩展名（支持 .pcd / .ply / .xyz / .txt）";
        return false;
    }
    if (ext == "pcd")
        return readPcd(path, out, err);
    if (ext == "ply")
        return readPlyAscii(path, out, err);
    if (ext == "xyz" || ext == "txt")
        return readXyz(path, out, err);
    err = "不支持的点云格式：." + ext + "（支持 .pcd / .ply / .xyz / .txt）";
    return false;
}

bool save(const std::string& path, const FPointCloud& cloud, std::string& err)
{
    if (cloud.empty())
    {
        err = "点云为空，没有可保存的数据";
        return false;
    }
    const std::string ext = extensionOf(path);
    std::ofstream f(path, std::ios::binary);
    if (!f)
    {
        err = "无法写入点云文件：" + path;
        return false;
    }
    const size_t n = cloud.size();

    if (ext == "pcd")
    {
        f << "# .PCD v0.7 - written by VisionFrame FramePointTools\n"
          << "VERSION 0.7\n"
          << "FIELDS x y z\n"
          << "SIZE 4 4 4\n"
          << "TYPE F F F\n"
          << "COUNT 1 1 1\n"
          << "WIDTH " << n << "\n"
          << "HEIGHT 1\n"
          << "VIEWPOINT 0 0 0 1 0 0 0\n"
          << "POINTS " << n << "\n"
          << "DATA ascii\n";
        f << std::setprecision(7);
        for (size_t i = 0; i < n; ++i)
            f << cloud.x(i) << ' ' << cloud.y(i) << ' ' << cloud.z(i) << '\n';
    }
    else if (ext == "ply")
    {
        const bool rgb = cloud.hasRgb();
        f << "ply\nformat ascii 1.0\n"
          << "comment written by VisionFrame FramePointTools\n"
          << "element vertex " << n << "\n"
          << "property float x\nproperty float y\nproperty float z\n";
        if (rgb)
            f << "property uchar red\nproperty uchar green\nproperty uchar blue\n";
        f << "end_header\n";
        f << std::setprecision(7);
        for (size_t i = 0; i < n; ++i)
        {
            f << cloud.x(i) << ' ' << cloud.y(i) << ' ' << cloud.z(i);
            if (rgb)
                f << ' ' << int(cloud.rgb[i * 3 + 0]) << ' ' << int(cloud.rgb[i * 3 + 1]) << ' '
                  << int(cloud.rgb[i * 3 + 2]);
            f << '\n';
        }
    }
    else if (ext == "xyz" || ext == "txt")
    {
        f << std::setprecision(7);
        for (size_t i = 0; i < n; ++i)
            f << cloud.x(i) << ' ' << cloud.y(i) << ' ' << cloud.z(i) << '\n';
    }
    else
    {
        err = "不支持的点云格式：." + ext + "（支持 .pcd / .ply / .xyz / .txt）";
        return false;
    }

    if (!f)
    {
        err = "写入点云文件失败：" + path;
        return false;
    }
    return true;
}

} // namespace cloudio
