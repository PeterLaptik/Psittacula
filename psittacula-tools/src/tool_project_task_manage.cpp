#include "tool_project_task_manage.h"

ToolProjectTaskManage::ToolProjectTaskManage(ProjectMemoryDb *db)
    : db_(db) {
}

ToolResult ToolProjectTaskManage::execute(const std::string &args_json) {
    // Parse:
    // action: create|update|delete
    // task_id: string
    // task_details: object

    std::string action = "";
    std::string task_id = "";
    TaskRecord task;

    // ... parse JSON ...

    if (action == "create") {
        std::string new_id = db_->createTask(task);
        std::string out = "{";
        out += "\"ok\":true,";
        out += "\"task_id\":\"" + new_id + "\",";
        out += "\"status\":\"created\"";
        out += "}";
        return ToolResult{ true, out };
    }

    if (action == "update") {
        bool ok = db_->updateTask(task_id, task);
        std::string out = "{";
        out += "\"ok\":" + std::string(ok ? "true" : "false") + ",";
        out += "\"task_id\":\"" + task_id + "\",";
        out += "\"status\":\"" + std::string(ok ? "updated" : "not_found") + "\"";
        out += "}";
        return ToolResult{ true, out };
    }

    if (action == "delete") {
        bool ok = db_->deleteTask(task_id);
        std::string out = "{";
        out += "\"ok\":" + std::string(ok ? "true" : "false") + ",";
        out += "\"task_id\":\"" + task_id + "\",";
        out += "\"status\":\"" + std::string(ok ? "deleted" : "not_found") + "\"";
        out += "}";
        return ToolResult{ true, out };
    }

    return ToolResult{ false, "{\"ok\":false,\"error\":\"unknown action\"}" };
}