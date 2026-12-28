#include "ToolFactory.h"

ToolFactory& ToolFactory::instance()
{
    static ToolFactory s;
    return s;
}

void ToolFactory::registerTool(const ToolEntry& e)
{
    m_tools.push_back(e);
}

const std::vector<ToolEntry>& ToolFactory::tools() const
{
    return m_tools;
}

const ToolEntry* ToolFactory::find(const std::string& typeId) const
{
    for (const auto& e : m_tools)
        if (e.typeId == typeId)
            return &e;
    return nullptr;
}

FrameToolBase* ToolFactory::create(const std::string& typeId) const
{
    const ToolEntry* e = find(typeId);
    return (e && e->create) ? e->create() : nullptr;
}

std::vector<std::string> ToolFactory::categories() const
{
    std::vector<std::string> out;
    for (const auto& e : m_tools)
    {
        bool seen = false;
        for (const auto& c : out)
            if (c == e.category) { seen = true; break; }
        if (!seen)
            out.push_back(e.category);
    }
    return out;
}

std::string ToolFactory::displayName(const std::string& typeId) const
{
    const ToolEntry* e = find(typeId);
    return e ? e->displayName : typeId;
}
