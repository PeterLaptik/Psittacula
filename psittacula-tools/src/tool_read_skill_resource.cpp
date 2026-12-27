#include "tool_read_skill_resource.h"
#include "utf8_util.h"
#include "working_dir.h"
#include "console_writer.h"
#include "format_util.h"

#include <algorithm>
#include <fstream>
#include <iterator>

std::string ReadSkillResourceTool::ClipUtf8(const std::string &s, size_t max_bytes)
{
    if (s.size() <= max_bytes)
        return s;

    // Do not cut inside a multi-byte UTF-8 sequence
    size_t end = max_bytes;
    while (end > 0 && (static_cast<unsigned char>(s[end]) & 0xC0) == 0x80)
        --end;

    return s.substr(0, end);
}

std::string ReadSkillResourceTool::Execute(std::vector<ToolParameter> &params_values)
{
    Formatter fmt;
    WorkingDir &wdir = WorkingDir::GetInstance();

    console::write_line("Read skill resource tool.", console::TextOrigin::tools);

    std::string skill_name = GetParam(params_values, "skill_name");
    std::string relative_path = GetParam(params_values, "relative_path");
    UnEscapeSlashesInPath(relative_path);

    console::write_line(
        fmt.Format("Skill resource: %? / %?", skill_name, relative_path),
        console::TextOrigin::tools);

    if (skill_name.empty())
    {
        console::write_line("Missing required parameter: skill_name", console::TextOrigin::error);
        return R"({"error":{"type":"invalid_arguments","message":"Missing required parameter: skill_name"}})";
    }

    if (relative_path.empty())
    {
        console::write_line("Missing required parameter: relative_path", console::TextOrigin::error);
        return R"({"error":{"type":"invalid_arguments","message":"Missing required parameter: relative_path"}})";
    }

    // Plain-name validation: the name is interpolated into the skill's
    // directory path below
    if (!ValidateSkillName(skill_name))
    {
        console::write_line("Invalid skill_name parameter", console::TextOrigin::error);
        return LastSkillError();
    }

    // The skill must be a known (announced, loadable) one: resources of an
    // unknown skill are not exposed - the model must load_skill first
    const auto &skills = wdir.GetSkillsList();
    if (skills.find(skill_name) == skills.end())
    {
        console::write_line(fmt.Format("Skill not found: %?", skill_name), console::TextOrigin::error);
        return fmt.Format(
            "{\"error\":{\"type\":\"not_found\",\"message\":\"Skill not found: %? - load_skill lists the available skills in its error output\",\"skill_name\":\"%?\"}}",
            skill_name, skill_name);
    }

    // Resource path: relative to the SKILL's directory (skills/<name>/) -
    // root the resolution at that directory
    const std::string skill_dir =
        (std::filesystem::path(wdir.GetSkillsDir()) / skill_name).generic_string();

    std::string resolved;
    if (!ResolveSkillPath(skill_dir, relative_path, resolved, "relative_path"))
    {
        console::write_line("Skill resource path rejected", console::TextOrigin::error);
        return LastSkillError();
    }

    std::error_code ec;
    if (!std::filesystem::is_regular_file(std::filesystem::path(resolved), ec) || ec)
    {
        console::write_line(fmt.Format("Skill resource does not exist: %?", resolved), console::TextOrigin::error);
        return fmt.Format(
            "{\"error\":{\"type\":\"not_found\",\"message\":\"Resource file does not exist in the skill directory\",\"skill_name\":\"%?\",\"relative_path\":\"%?\"}}",
            skill_name, relative_path);
    }

    std::uintmax_t size = 0;
    try
    {
        size = std::filesystem::file_size(std::filesystem::path(resolved));
    }
    catch (...) { }

    if (size > kMaxTextBytes)
    {
        console::write_line(
            fmt.Format("Skill resource too large: %? bytes (limit: %?).", size, kMaxTextBytes),
            console::TextOrigin::error);
        return fmt.Format(
            "{\"error\":{\"type\":\"too_large\",\"message\":\"Resource file exceeds the text read limit\",\"size_bytes\":%?,\"limit_bytes\":%?,\"path\":\"%?\"}}",
            size,
            static_cast<long long>(kMaxTextBytes),
            resolved);
    }

    std::ifstream in(resolved, std::ios::binary);
    if (!in)
    {
        console::write_line(fmt.Format("Failed to open skill resource: %?", resolved), console::TextOrigin::error);
        return fmt.Format(
            "{\"error\":{\"type\":\"runtime_error\",\"message\":\"Failed to open resource file\",\"path\":\"%?\"}}",
            resolved);
    }

    // Named iterators: the brace-omitted constructor call here is the
    // classic "most vexing parse" (a function declaration)
    std::istreambuf_iterator<char> begin(in), end;
    std::string content(begin, end);
    content = ClipUtf8(content, kMaxTextBytes);

    std::string result_template =
        "{"
        "  \"status\": \"success\","
        "  \"skill\": \"%?\","
        "  \"resource\": {"
        "    \"relative_path\": \"%?\","
        "    \"path\": \"%?\","
        "    \"size_bytes\": %?,"
        "    \"content\": %?"
        "  },"
        "  \"message\": \"Skill resource read successfully\""
        "}";

    return fmt.Format(result_template,
        skill_name,
        relative_path,
        resolved,
        size,
        GetEscapedJSONString(utf8::AnsiToUtf8(content)));
}
