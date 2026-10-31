#include "tool_project_memory_store.h"

ToolProjectMemoryStore::ToolProjectMemoryStore(ProjectMemoryDb *db)
    : db_(db) {
}

ToolResult ToolProjectMemoryStore::execute(const std::string &args_json) {
    // Parse:
    // content: string
    // tags: array
    // topic: string
    // related_files: array

    std::string content = "";
    std::vector<std::string> tags;
    std::string topic = "";
    std::vector<std::string> related_files;

    // ... parse JSON ...

    auto id = db_->storeFact(topic, tags, content, related_files);

    std::string out = "{";
    out += "\"ok\":true,";
    out += "\"stored_id\":\"" + id + "\",";
    out += "\"summary\":\"Stored fact under topic '" + topic + "'\"";
    out += "}";
    return ToolResult{ true, out };
}