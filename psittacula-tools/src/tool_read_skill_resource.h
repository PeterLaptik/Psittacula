#ifndef TOOL_READ_SKILL_RESOURCE_INCLUDED_H
#define TOOL_READ_SKILL_RESOURCE_INCLUDED_H

#include "skill_tool_common.h"

#include <string>
#include <vector>

/// read_skill_resource: reads a supporting file (template, checklist,
/// reference, script) that ships next to a loaded skill's manifest.
/// The path is relative to the *skill's directory* (skills/<name>/), text
/// only, with a size cap - the model already has read_file (binary=true)
/// for raw bytes inside its sandbox.
class ReadSkillResourceTool : public SkillToolBase {
    public:
        ToolBase *Clone() override { return new ReadSkillResourceTool(); }

        std::string Execute(std::vector<ToolParameter> &params_values) override;

        std::string GetToolName() const override { return "read_skill_resource"; }

        std::string GetToolDescription() const override
        {
            return "Read a supporting file (template, checklist, reference, script) "
                   "that ships next to a loaded skill's manifest. The path is relative "
                   "to the skill's directory. Text only.";
        }

        void GetParameters(std::vector<ToolParameter> &params_acc) override
        {
            params_acc.push_back({
                "skill_name",
                "string",
                "Exact name of the skill listed in <available_skills>.",
                true
            });

            params_acc.push_back({
                "relative_path",
                "string",
                "Path relative to the skill's directory, e.g. 'references/bug-template.md' "
                "or 'scripts/parse_junit.py'.",
                true
            });
        }

    private:
        static constexpr size_t kMaxTextBytes = 256 * 1024; // 256 KiB, as read_file

        /// Clips to max_bytes without splitting a UTF-8 sequence
        static std::string ClipUtf8(const std::string &s, size_t max_bytes);
};

#endif // TOOL_READ_SKILL_RESOURCE_INCLUDED_H
