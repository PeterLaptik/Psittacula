#include "tool_project_memory_search.h"

ToolProjectMemorySearch::ToolProjectMemorySearch(ProjectMemoryDb *db)
    : db_(db) {
}

ToolResult ToolProjectMemorySearch::execute(const std::string &args_json) {
    // Parse args_json using RapidJSON / helper
    // Args expected:
    // query: string
    // tags: array
    // topic: string

    std::string query = "";
    std::vector<std::string> tags;
    std::string topic = "";

    // ... parse JSON ...
    auto facts = db_->searchFacts(query, tags, topic);

    // Build JSON response
    std::string out = "{";
    out += "\"ok\":true,";
    out += "\"results\":[";
    for (size_t i = 0; i < facts.size(); ++i) {
        if (i) out += ",";
        out += "{";
        out += "\"id\":\"" + facts[i].id + "\",";
        out += "\"topic\":\"" + facts[i].topic + "\",";
        out += "\"content\":\"" + facts[i].content + "\"";
        out += "}";
    }
    out += "]}";
    return ToolResult{ true, out };
}