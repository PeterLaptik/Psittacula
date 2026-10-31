#ifndef TOOL_PROJECT_MEMORY_STORE
#define TOOL_PROJECT_MEMORY_STORE

#include "tool_base.h"
#include "project_memory_db.h"

class ToolProjectMemoryStore : public ToolBase {
    public:
        ToolProjectMemoryStore(ProjectMemoryDb *db);

        std::string name() const override { return "tool_project_memory_store"; }

        ToolResult execute(const std::string &args_json) override;

    private:
        ProjectMemoryDb *db_;
};

#endif // TOOL_PROJECT_MEMORY_STORE