#ifndef TOOL_PROJECT_MEMORY_SEARCH_INCLUDED_H
#define TOOL_PROJECT_MEMORY_SEARCH_INCLUDED_H

#include "project_memory_tool_common.h"

#include <string>
#include <vector>

/// project_memory_search: looks through the remembered facts
/// (a JSON store kept in <project>/.psittacula/project_memory.json).
/// Filters: query (a substring over topic / content / tags / files),
/// tags (any-of), topic (substring; an exact match ranks first).
class ToolProjectMemorySearch : public ProjectMemoryToolBase {
    public:
        ToolProjectMemorySearch() = default;
        ~ToolProjectMemorySearch() override = default;

        ToolBase *Clone() override { return new ToolProjectMemorySearch(); }

        std::string Execute(std::vector<ToolParameter> &params_values) override;

        std::string GetToolName() const override { return "project_memory_search"; }

        std::string GetToolDescription() const override
        {
            return "Searches the project memory: facts remembered in previous sessions "
                   "(rules, decisions, answers, hints). Filters: query (substring over topic, "
                   "content, tags and related files), tags (any-of match), topic (substring, "
                   "an exact topic match ranks first). Results are capped and sorted by "
                   "relevance, newest first as a tie-break.";
        }

        void GetParameters(std::vector<ToolParameter> &params_acc) override;

        /// Test hook: the protected ParseStringList of the common base,
        /// exposed for the list-parsing unit tests
        std::vector<std::string> ParseStringListForTests(const std::string &value)
        {
            return ParseStringList(value);
        }
};

#endif // TOOL_PROJECT_MEMORY_SEARCH_INCLUDED_H
