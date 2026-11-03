#ifndef TOOL_PROJECT_TASK_MANAGE_INCLUDED_H
#define TOOL_PROJECT_TASK_MANAGE_INCLUDED_H

#include "project_memory_tool_common.h"

#include <string>
#include <vector>

/// project_task_manage: the project task notebook. One tool, many actions:
///   create | get | list | update | delete
/// Tasks persist between sessions in <project>/.psittacula/project_memory.json.
/// Statuses: todo | in_progress | blocked | done. Priorities: low | medium | high.
class ToolProjectTaskManage : public ProjectMemoryToolBase {
    public:
        ToolProjectTaskManage() = default;
        ~ToolProjectTaskManage() override = default;

        ToolBase *Clone() override { return new ToolProjectTaskManage(); }

        std::string Execute(std::vector<ToolParameter> &params_values) override;

        std::string GetToolName() const override { return "project_task_manage"; }

        std::string GetToolDescription() const override
        {
            return "Task notebook of the project, persists between sessions. Actions: create, "
                   "get, list, update, delete. A task has title, status (todo | in_progress | "
                   "blocked | done), priority (low | medium | high), description, blockers, "
                   "next_steps and related_files. Keep the notebook current: add the plan, "
                   "mark the progress, record blockers and next steps as work goes on.";
        }

        void GetParameters(std::vector<ToolParameter> &params_acc) override;

        /// Test hook: the protected SerializeTaskJson of the common base,
        /// exposed for the serialization unit tests
        std::string SerializeTaskJsonForTests(const TaskRecord &t,
                                              bool include_description = true)
        {
            return SerializeTaskJson(t, include_description);
        }
};

#endif // TOOL_PROJECT_TASK_MANAGE_INCLUDED_H
