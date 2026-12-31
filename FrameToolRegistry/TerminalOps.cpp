#include "TerminalOps.h"

#include <cstddef>

ITerminalStore::~ITerminalStore() = default;

namespace
{

// 在终端列表里按 id 或 name 定位（id 优先）。
const TerminalRecord* findRecord(const std::vector<TerminalRecord>& all,
                                 const std::string& id,
                                 const std::string& name)
{
    if (!id.empty())
    {
        for (const TerminalRecord& r : all)
            if (r.id == id || (r.id.empty() && r.name == id))
                return &r;
    }
    if (!name.empty())
    {
        for (const TerminalRecord& r : all)
            if (r.name == name)
                return &r;
    }
    return nullptr;
}

// 名字是否已被占用（含隐藏终端，避免重名导致连线 key 冲突）。
bool nameTaken(const std::vector<TerminalRecord>& all, const std::string& name)
{
    for (const TerminalRecord& r : all)
        if (r.name == name)
            return true;
    return false;
}

void setWhy(std::string* why, const char* msg)
{
    if (why)
        *why = msg;
}

} // namespace

bool TerminalOps::validIdentifier(const std::string& name)
{
    if (name.empty() || name.size() > 64)
        return false;
    const unsigned char first = static_cast<unsigned char>(name[0]);
    const bool firstOk = (first >= 'A' && first <= 'Z') || (first >= 'a' && first <= 'z')
                         || first == '_';
    if (!firstOk)
        return false;
    for (std::size_t i = 1; i < name.size(); ++i)
    {
        const unsigned char c = static_cast<unsigned char>(name[i]);
        const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')
                        || (c >= '0' && c <= '9') || c == '_';
        if (!ok)
            return false;
    }
    return true;
}

bool TerminalOps::validType(int type)
{
    return type >= static_cast<int>(PinType::Image) && type <= static_cast<int>(PinType::RangeImage);
}

std::string TerminalOps::typeName(int type)
{
    switch (static_cast<PinType>(type))
    {
    case PinType::Image:         return "Image";
    case PinType::Bool:          return "Bool";
    case PinType::Int:           return "Int";
    case PinType::Double:        return "Double";
    case PinType::String:        return "String";
    case PinType::Any:           return "Any";
    case PinType::PointCloud:    return "PointCloud";
    case PinType::Plane:         return "Plane";
    case PinType::RangeImage:    return "RangeImage";
    default:                     return "Any";
    }
}

bool TerminalOps::apply(ITerminalStore& store, const TerminalOp& op, std::string* why)
{
    if (why)
        why->clear();

    const std::vector<TerminalRecord> all = store.terminals();

    switch (op.kind)
    {
    case TerminalOpKind::Reset:
        // 恢复默认：不做额外校验，由宿主清空用户配置
        return store.applyRaw(op, nullptr, why);

    case TerminalOpKind::Add:
    {
        if (!store.supportsUserTerminals())
        {
            setWhy(why, "该节点不支持自定义终端（普通工具终端只读）");
            return false;
        }
        if (!validIdentifier(op.name))
        {
            setWhy(why, "终端名非法：需以字母或下划线开头，只含字母/数字/下划线，且不超过 64 字符");
            return false;
        }
        if (nameTaken(all, op.name))
        {
            setWhy(why, "终端名已存在");
            return false;
        }
        if (!validType(op.type))
        {
            setWhy(why, "终端类型非法");
            return false;
        }
        return store.applyRaw(op, nullptr, why);
    }

    case TerminalOpKind::Remove:
    {
        if (!store.supportsUserTerminals())
        {
            setWhy(why, "普通工具的终端不能删除，只能隐藏");
            return false;
        }
        const TerminalRecord* r = findRecord(all, op.id, op.name);
        if (!r)
        {
            setWhy(why, "终端不存在");
            return false;
        }
        if (r->owner != "block")
        {
            setWhy(why, "只有用户自定义终端可以删除，自动推导的终端只能隐藏");
            return false;
        }
        return store.applyRaw(op, nullptr, why);
    }

    case TerminalOpKind::SetType:
    {
        if (!store.supportsUserTerminals())
        {
            setWhy(why, "普通工具的终端类型由工具决定，不可修改");
            return false;
        }
        const TerminalRecord* r = findRecord(all, op.id, op.name);
        if (!r)
        {
            setWhy(why, "终端不存在");
            return false;
        }
        if (r->owner != "block")
        {
            setWhy(why, "只有用户自定义终端可以改类型");
            return false;
        }
        if (!validType(op.type))
        {
            setWhy(why, "终端类型非法");
            return false;
        }
        return store.applyRaw(op, nullptr, why);
    }

    case TerminalOpKind::SetValue:
    {
        const TerminalRecord* r = findRecord(all, op.id, op.name);
        if (!r)
        {
            setWhy(why, "终端不存在");
            return false;
        }
        if (r->owner != "block")
        {
            setWhy(why, "只有用户自定义终端可以设置值（普通终端的值来自运行时记录）");
            return false;
        }
        return store.applyRaw(op, nullptr, why);
    }

    case TerminalOpKind::Rename:
    {
        const TerminalRecord* r = findRecord(all, op.id, op.name);
        if (!r)
        {
            setWhy(why, "终端不存在");
            return false;
        }
        if (op.text.size() > 128)
        {
            setWhy(why, "显示名过长（最多 128 字符）");
            return false;
        }
        return store.applyRaw(op, nullptr, why);
    }

    case TerminalOpKind::Show:
    case TerminalOpKind::Hide:
    {
        const TerminalRecord* r = findRecord(all, op.id, op.name);
        if (!r)
        {
            setWhy(why, "终端不存在");
            return false;
        }
        return store.applyRaw(op, nullptr, why);
    }
    }

    setWhy(why, "未知的终端操作");
    return false;
}
