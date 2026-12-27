#include "test_framework.h"
#include "tool_load_skill.h"
#include "tool_read_skill_resource.h"
#include "working_dir.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

// Root directory of the per-test sandboxes (skill_wd_*): anchored to
// tests/sandboxes in the source tree, like the other engine tests.
#ifndef PS_TEST_SANDBOX_ROOT
#define PS_TEST_SANDBOX_ROOT "."
#endif

namespace {

    int g_case_counter = 0;

    /// A fresh WorkingDir workdir per test: the skills-library tools resolve
    /// everything through the WorkingDir singleton, so each test gets its own
    /// workdir (workdir/skills is the library root) - nothing is planted into
    /// the real user workdir. SetWorkDir() creates the subdirectories and
    /// re-scans models/skills, UpdateSkills() re-scans after planting.
    std::string MakeSkillWorkdir(const char *tag)
    {
        const std::filesystem::path root(PS_TEST_SANDBOX_ROOT);
        std::filesystem::create_directories(root);

        const std::string dir =
            (root / (std::string("skill_wd_") + tag + "_" + std::to_string(++g_case_counter))).generic_string();
        std::filesystem::remove_all(dir);

        WorkingDir::GetInstance().SetWorkDir(dir);
        return dir;
    }

    void WriteFile(const std::string &path, const std::string &content)
    {
        std::filesystem::create_directories(
            std::filesystem::path(path).parent_path());
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out << content;
    }

    std::string SkillsDir()
    {
        return WorkingDir::GetInstance().GetSkillsDir();
    }

    /// A valid per-skill manifest with a unique name
    std::string PlantSkill(const char *tag, const std::string &description = "A test skill.")
    {
        const std::string name =
            std::string("ps-test-skill-") + tag + "-" + std::to_string(++g_case_counter);
        WriteFile(SkillsDir() + "/" + name + "/SKILL.md",
            "---\nname: " + name + "\ndescription: " + description + "\n---\n"
            "Run the test steps in order.\n");
        return name;
    }

    /// One tool parameter by name
    std::vector<ToolParameter> P(const std::string &name, const std::string &value)
    {
        ToolParameter p;
        p.name = name;
        p.value = value;
        return { p };
    }

    std::vector<ToolParameter> P2(const std::string &n1, const std::string &v1,
                                  const std::string &n2, const std::string &v2)
    {
        auto a = P(n1, v1);
        auto b = P(n2, v2);
        a.push_back(b[0]);
        return a;
    }

} // namespace

PS_TEST(skill_load_success_and_parsing)
{
    MakeSkillWorkdir("load");
    const std::string name = PlantSkill("load", "A test skill for load_skill.");
    WorkingDir::GetInstance().UpdateSkills();

    LoadSkillTool tool;
    const std::string rsp = tool.Execute(P("skill_name", name));

    PS_CHECK_MSG(rsp.find("\"status\": \"success\"") != std::string::npos, rsp.c_str());
    PS_CHECK_MSG(rsp.find("Run the test steps in order.") != std::string::npos, rsp.c_str());
    PS_CHECK_MSG(rsp.find("A test skill for load_skill.") != std::string::npos, rsp.c_str());

    // The frontmatter itself must be stripped from the instructions
    PS_CHECK_MSG(rsp.find("description: A test skill") == std::string::npos, rsp.c_str());
    PS_CHECK_MSG(rsp.find("---") == std::string::npos, rsp.c_str());
}

PS_TEST(skill_load_unknown_name_lists_available)
{
    MakeSkillWorkdir("unknown");

    LoadSkillTool tool;
    const std::string rsp = tool.Execute(P("skill_name", "definitely-no-such-skill-xyz"));

    PS_CHECK_MSG(rsp.find("\"not_found\"") != std::string::npos, rsp.c_str());
    PS_CHECK_MSG(rsp.find("available_skills") != std::string::npos, rsp.c_str());
}

PS_TEST(skill_load_rejects_path_like_name)
{
    MakeSkillWorkdir("badname");

    LoadSkillTool tool;

    std::string rsp = tool.Execute(P("skill_name", "../secret"));
    PS_CHECK_MSG(rsp.find("permission_denied") != std::string::npos, rsp.c_str());

    rsp = tool.Execute(P("skill_name", "a/b"));
    PS_CHECK_MSG(rsp.find("permission_denied") != std::string::npos, rsp.c_str());

    rsp = tool.Execute(P("skill_name", ""));
    PS_CHECK_MSG(rsp.find("invalid_arguments") != std::string::npos, rsp.c_str());
}

PS_TEST(skill_load_mismatched_frontmatter_name_is_not_loadable)
{
    MakeSkillWorkdir("mismatch");

    // A manifest whose frontmatter name disagrees with its directory: the
    // WorkingDir scan skips it, so it is never announced in
    // <available_skills> and a load attempt is not_found (not the body)
    const std::string dir_name = "ps-mismatched-" + std::to_string(++g_case_counter);
    WriteFile(SkillsDir() + "/" + dir_name + "/SKILL.md",
        "---\nname: other-name\ndescription: mismatch\n---\nBody line.\n");
    WorkingDir::GetInstance().UpdateSkills();

    PS_CHECK(WorkingDir::GetInstance().GetSkillsList().find(dir_name) ==
             WorkingDir::GetInstance().GetSkillsList().end());

    LoadSkillTool tool;
    const std::string rsp = tool.Execute(P("skill_name", dir_name));
    PS_CHECK_MSG(rsp.find("\"not_found\"") != std::string::npos, rsp.c_str());
}

PS_TEST(skill_load_flat_manifest_without_frontmatter)
{
    MakeSkillWorkdir("flat");

    // A frontmatter-less flat manifest: the scan falls back to the "# heading"
    // description; the tool returns the whole file as the instructions
    const std::string name = "ps-flat-skill-" + std::to_string(++g_case_counter);
    WriteFile(SkillsDir() + "/" + name + ".md",
        "# The flat skill heading\n\nJust do it step by step.\n");
    WorkingDir::GetInstance().UpdateSkills();

    LoadSkillTool tool;
    const std::string rsp = tool.Execute(P("skill_name", name));

    PS_CHECK_MSG(rsp.find("\"status\": \"success\"") != std::string::npos, rsp.c_str());
    PS_CHECK_MSG(rsp.find("Just do it step by step.") != std::string::npos, rsp.c_str());
    PS_CHECK_MSG(rsp.find("The flat skill heading") != std::string::npos, rsp.c_str());
}

PS_TEST(skill_resource_read_success)
{
    MakeSkillWorkdir("res");
    const std::string name = PlantSkill("res", "resource test");
    WriteFile(SkillsDir() + "/" + name + "/references/template.md",
        "# Template\n\nHello from the reference.\n");
    WorkingDir::GetInstance().UpdateSkills();

    ReadSkillResourceTool tool;
    const std::string rsp = tool.Execute(
        P2("skill_name", name, "relative_path", "references/template.md"));

    PS_CHECK_MSG(rsp.find("\"status\": \"success\"") != std::string::npos, rsp.c_str());
    PS_CHECK_MSG(rsp.find("Hello from the reference.") != std::string::npos, rsp.c_str());
}

PS_TEST(skill_resource_rejects_traversal)
{
    MakeSkillWorkdir("trav");
    const std::string name = PlantSkill("trav", "traversal test");
    WorkingDir::GetInstance().UpdateSkills();

    ReadSkillResourceTool tool;

    std::string rsp = tool.Execute(
        P2("skill_name", name, "relative_path", "../../outside.txt"));
    PS_CHECK_MSG(rsp.find("permission_denied") != std::string::npos, rsp.c_str());

    rsp = tool.Execute(
        P2("skill_name", name, "relative_path", "C:/Windows/win.ini"));
    PS_CHECK_MSG(rsp.find("permission_denied") != std::string::npos, rsp.c_str());
}

PS_TEST(skill_resource_unknown_file_and_skill)
{
    MakeSkillWorkdir("nf");
    const std::string name = PlantSkill("nf", "404 test");
    WorkingDir::GetInstance().UpdateSkills();

    ReadSkillResourceTool tool;

    std::string rsp = tool.Execute(
        P2("skill_name", name, "relative_path", "no-such-file.md"));
    PS_CHECK_MSG(rsp.find("\"not_found\"") != std::string::npos, rsp.c_str());

    rsp = tool.Execute(
        P2("skill_name", "no-such-skill-xyz", "relative_path", "x.md"));
    PS_CHECK_MSG(rsp.find("\"not_found\"") != std::string::npos, rsp.c_str());
}

PS_TEST(skill_resource_missing_parameters)
{
    MakeSkillWorkdir("params");

    ReadSkillResourceTool tool;

    std::string rsp = tool.Execute(P2("skill_name", "", "relative_path", "x.md"));
    PS_CHECK_MSG(rsp.find("invalid_arguments") != std::string::npos, rsp.c_str());

    rsp = tool.Execute(P2("skill_name", "whatever", "relative_path", ""));
    PS_CHECK_MSG(rsp.find("invalid_arguments") != std::string::npos, rsp.c_str());
}
