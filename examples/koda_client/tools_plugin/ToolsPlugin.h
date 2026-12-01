#pragma once

#include "tools/tool.h"

#include <functional>
#include <memory>

namespace tools_plugin {

using ToolRegistrar = std::function<void(std::unique_ptr<koda::Tool>)>;

void support_tools(const ToolRegistrar& add_tool);

}  // namespace tools_plugin
