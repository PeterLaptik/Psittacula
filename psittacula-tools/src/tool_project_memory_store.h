#ifndef TOOL_PROJECT_MEMORY_STORE_INCLUDED_H
#define TOOL_PROJECT_MEMORY_STORE_INCLUDED_H

#include "project_memory_tool_common.h"

#include <string>
#include <vector>

/// project_memory_store: writes one fact ("remember this ...") into the
/// project memory. The fact is visible to project_memory_search afterwards.
class ToolProjectMemoryStore : public ProjectMemoryToolBase {
    public:
        ToolProjectMemoryStore() = default;
        ~ToolProjectMemoryStore() override = default;

        ToolBase *Clone() override { return new ToolProjectMemoryStore(); }

        std::string Execute(std::vector<ToolParameter> &params_values) override;

        std::string GetToolName() const override { return "project_memory_store"; }

        std::string GetToolDescription() const override
        {
            return "Stores one fact into the project memory (persists between sessions, "
                   "lives in <project>/.psittacula/project_memory.json). Use it for rules, "
                   "decisions, non-obvious answers and user preferences worth remembering. "
                   "One call - one compact fact; put searchable words into topic and tags.";
        }

        void GetParameters(std::vector<ToolParameter> &params_acc) override;
};

#endif // TOOL_PROJECT_MEMORY_STORE_INCLUDED_H
