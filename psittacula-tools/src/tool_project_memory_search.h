#ifndef TOOL_PROJECT_MEMOEY_SEARCH_INCLUDED_H
#define TOOL_PROJECT_MEMOEY_SEARCH_INCLUDED_H

#include "tool_base.h"
#include "project_memory_db.h"

class ToolProjectMemorySearch : public ToolBase {
    public:
        ToolProjectMemorySearch(ProjectMemoryDb *db);

        std::string name() const override { return "tool_project_memory_search"; }

        ToolResult execute(const std::string &args_json) override;

    private:
        ProjectMemoryDb *db_;
};

#endif // TOOL_PROJECT_MEMOEY_SEARCH_INCLUDED_H