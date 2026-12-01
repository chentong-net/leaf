#include "ToolsPlugin.h"

#include "tools/bash.h"
#include "tools/edit.h"
#include "tools/glob.h"
#include "tools/grep.h"
#include "tools/question.h"
#include "tools/read.h"
#include "tools/todo_write.h"
#include "tools/web.h"
#include "tools/write.h"

namespace tools_plugin {

void support_tools(const ToolRegistrar& add_tool) {
    if (!add_tool) return;

    add_tool(koda::tools::read_tool());
    add_tool(koda::tools::glob_tool());
    add_tool(koda::tools::grep_tool());
    add_tool(koda::tools::edit_tool());
    add_tool(koda::tools::write_tool());
    add_tool(koda::tools::bash_tool());
    add_tool(koda::tools::question_tool());
    add_tool(koda::tools::todo_write_tool());
    add_tool(koda::tools::web_search_tool());
    add_tool(koda::tools::web_fetch_tool());
}

}  // namespace tools_plugin
