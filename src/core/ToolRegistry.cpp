#include "core/ToolRegistry.h"

#include "tools/Base64Tool.h"
#include "tools/CalculatorTool.h"
#include "tools/FileExplorerTool.h"
#include "tools/JsonTool.h"
#include "tools/MarkdownTool.h"
#include "tools/PdfTool.h"
#include "tools/SerialTool.h"
#include "tools/SshTool.h"
#include "tools/TerminalTool.h"
#include "tools/BrowserTool.h"
#include "tools/ClipboardTool.h"
#include "tools/TimestampTool.h"
#include "tools/UuidTool.h"

ToolRegistry &ToolRegistry::instance()
{
    static ToolRegistry registry;
    return registry;
}

ToolRegistry::ToolRegistry()
{
    add(makeTerminalTool());
    add(makeSshTool());
    add(makeSerialTool());
    add(makeClipboardTool());
    add(makeFileExplorerTool());
    add(makePdfTool());
    add(makeBrowserTool());
    add(makeCalculatorTool());
    add(makeJsonTool());
    add(makeMarkdownTool());
    add(makeBase64Tool());
    add(makeTimestampTool());
    add(makeUuidTool());
}

void ToolRegistry::add(ToolInfo info)
{
    for (const auto &existing : m_tools) {
        if (existing.id == info.id)
            return;
    }
    m_tools.push_back(std::move(info));
}

const ToolInfo *ToolRegistry::find(const QString &id) const
{
    for (const auto &tool : m_tools) {
        if (tool.id == id)
            return &tool;
    }
    return nullptr;
}

QStringList ToolRegistry::categories() const
{
    QStringList result;
    for (const auto &tool : m_tools) {
        if (!result.contains(tool.category))
            result.append(tool.category);
    }
    return result;
}
