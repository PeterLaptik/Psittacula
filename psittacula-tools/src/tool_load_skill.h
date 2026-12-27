#ifndef TOOL_LOAD_SKILL_INCLUDED_H
#define TOOL_LOAD_SKILL_INCLUDED_H

#include "skill_tool_common.h"

#include <fstream>
#include <map>
#include <iterator>

/// load_skill: loads a skill from the user-managed skills/ library (outside
/// the sandbox) by name. The response carries the full skill instructions
/// (the manifest body) plus its description, so the model can follow the
/// workflow the manifest describes.
class LoadSkillTool : public SkillToolBase {
    public:
        ToolBase *Clone() override { return new LoadSkillTool(); }

        std::string Execute(std::vector<ToolParameter> &params_values) override;

        std::string GetToolName() const override { return "load_skill"; }

        std::string GetToolDescription() const override
        {
            return "Load an agent skill by name from the skills library "
                   "(skill_name must be one of the names listed in "
                   "<available_skills> in the system message). Returns the "
                   "full skill instructions and its description.";
        }

        void GetParameters(std::vector<ToolParameter> &params_acc) override
        {
            params_acc.push_back({
                "skill_name",
                "string",
                "Exact name of the skill listed in <available_skills>.",
                true
            });
        }

    private:
        /// Locates the manifest file of a skill: skills/<name>/SKILL.md
        /// first, then skills/<name>.md / .yaml / .yml. Empty when none exists.
        std::string FindManifestPath(const std::string &skill_name,
                                     const std::string &skills_dir) const;

        /// Reads the file and returns false on a filesystem failure
        static bool ReadWholeFile(const std::string &path, std::string &out);

        /// Splits the manifest into frontmatter key/values and the body
        /// (instructions) below the closing delimiter
        struct Manifest
        {
            std::map<std::string, std::string> fields;
            std::string body;
            bool has_frontmatter = false;
        };

        static Manifest SplitManifest(const std::string &text);

        /// Strips the frontmatter, if any, and returns the instructions body
        static std::string ManifestBody(const std::string &text, bool has_frontmatter);
};

#endif // TOOL_LOAD_SKILL_INCLUDED_H
