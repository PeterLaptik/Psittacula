#ifndef TOOL_PROJECT_TASK_MANAGE
#define TOOL_PROJECT_TASK_MANAGE

#include "tool_base.h"
#include "project_memory_db.h"

class ToolProjectTaskManage : public ToolBase {
    public:
        ToolProjectTaskManage(ProjectMemoryDb *db);

        std::string name() const override { return "tool_project_task_manage"; }

        ToolResult execute(const std::string &args_json) override;

    private:
        ProjectMemoryDb *db_;

};
#endif // TOOL_PROJECT_TASK_MANAGE