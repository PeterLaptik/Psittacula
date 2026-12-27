#include "tool_load_skill.h"
#include "utf8_util.h"
#include "working_dir.h"
#include "console_writer.h"
#include "format_util.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iterator>

std::string LoadSkillTool::FindManifestPath(const std::string &skill_name,
                                            const std::string &skills_dir) const
{
    namespace fs = std::filesystem;

    // Directory form first (skills/<name>/SKILL.md), then a single flat
    // manifest (skills/<name>.md / .yaml / .yml) - the same shapes the
    // WorkingDir scan and the README document.
    const char *candidates[] = {
        "SKILL.md",
        "skill.md",
        "skill.yaml",
        "skill.yml",
        "SKILL.yaml",
        "SKILL.yml"
    };

    for (const char *manifest : candidates)
    {
        fs::path in_dir = fs::path(skills_dir) / skill_name / manifest;
        std::error_code ec;
        if (fs::is_regular_file(in_dir, ec))
            return in_dir.generic_string();
    }

    for (const char *ext : { ".md", ".yaml", ".yml" })
    {
        fs::path flat = fs::path(skills_dir) / (skill_name + ext);
        std::error_code ec;
        if (fs::is_regular_file(flat, ec))
            return flat.generic_string();
    }

    return {};
}

bool LoadSkillTool::ReadWholeFile(const std::string &path, std::string &out)
{
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return false;

    out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return static_cast<bool>(in) || in.eof();
}

LoadSkillTool::Manifest LoadSkillTool::SplitManifest(const std::string &text)
{
    // CRLF / CR to LF so line splitting sees a uniform separator
    std::string content = text;
    std::replace(content.begin(), content.end(), '\r', '\n');

    const auto is_space = [](unsigned char c) { return std::isspace(c) != 0; };

    Manifest manifest;

    std::string::size_type pos = 0;
    bool seen_content = false;
    bool in_frontmatter = false;

    while (pos <= content.size())
    {
        const std::string::size_type line_start = pos;

        std::string::size_type nl = content.find('\n', pos);
        if (nl == std::string::npos)
            nl = content.size();

        std::string line = content.substr(pos, nl - pos);
        pos = (nl == content.size()) ? content.size() + 1 : nl + 1;

        // Trim
        std::string::size_type b = 0;
        while (b < line.size() && is_space(static_cast<unsigned char>(line[b])))
            ++b;
        std::string::size_type e = line.size();
        while (e > b && is_space(static_cast<unsigned char>(line[e - 1])))
            --e;
        std::string trimmed = line.substr(b, e - b);

        if (trimmed.empty())
            continue;

        if (trimmed == "---")
        {
            if (!in_frontmatter)
            {
                if (!seen_content)
                {
                    in_frontmatter = true;
                    seen_content = true;
                    continue;
                }
                break; // stray delimiter outside the frontmatter
            }
            // Closing delimiter: everything below is the instructions body
            manifest.body = content.substr(std::min(pos, content.size()));
            manifest.has_frontmatter = true;
            return manifest;
        }
        seen_content = true;

        if (in_frontmatter)
        {
            const std::string::size_type sep = trimmed.find(':');
            if (sep != std::string::npos)
            {
                std::string key = trimmed.substr(0, sep);
                std::string value = trimmed.substr(sep + 1);

                const auto trim = [&is_space](std::string &s) {
                    std::string::size_type bb = 0;
                    while (bb < s.size() && is_space(static_cast<unsigned char>(s[bb])))
                        ++bb;
                    std::string::size_type ee = s.size();
                    while (ee > bb && is_space(static_cast<unsigned char>(s[ee - 1])))
                        --ee;
                    s = s.substr(bb, ee - bb);
                };

                trim(key);
                trim(value);
                std::transform(key.begin(), key.end(), key.begin(),
                    [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

                if (!key.empty())
                    manifest.fields[key] = value;
            }
            continue;
        }

        // Not in the frontmatter and this is not the opening delimiter:
        // the instructions body starts at this very line (a frontmatter-less
        // flat manifest is all body)
        manifest.body = content.substr(line_start);
        break;
    }

    return manifest;
}

std::string LoadSkillTool::Execute(std::vector<ToolParameter> &params_values)
{
    Formatter fmt;
    WorkingDir &wdir = WorkingDir::GetInstance();

    console::write_line("Load skill tool.", console::TextOrigin::tools);

    std::string skill_name = GetParam(params_values, "skill_name");
    console::write_line(fmt.Format("Skill: %?", skill_name), console::TextOrigin::tools);

    // Plain-name validation first: the name is interpolated into paths below
    if (!ValidateSkillName(skill_name))
    {
        console::write_line("Invalid skill_name parameter", console::TextOrigin::error);
        return LastSkillError();
    }

    // The skill must be announced in the system message's <available_skills>:
    // that list is built from the same scan this lookup uses, so a name that
    // is not there is genuinely not a loadable skill (or the manifest is
    // broken / its frontmatter name disagrees with its file name)
    const auto &skills = wdir.GetSkillsList();
    const auto known = skills.find(skill_name);
    if (known == skills.end())
    {
        std::string available;
        for (const auto &s : skills)
        {
            if (!available.empty())
                available += ", ";
            available += "\"" + GetEscapedJSONString(s.first) + "\"";
        }

        console::write_line(fmt.Format("Skill not found: %?", skill_name), console::TextOrigin::error);
        return fmt.Format(
            "{\"error\":{\"type\":\"not_found\",\"message\":\"Skill not found: %?\",\"available_skills\":[%?]}}",
            skill_name, available);
    }

    const std::string skills_dir = wdir.GetSkillsDir();

    std::string manifest_path = FindManifestPath(skill_name, skills_dir);
    if (manifest_path.empty())
    {
        console::write_line(fmt.Format("Skill manifest is missing: %?", skill_name), console::TextOrigin::error);
        return fmt.Format(
            "{\"error\":{\"type\":\"not_found\",\"message\":\"Skill '%?' is listed but its manifest file is missing\",\"skill_name\":\"%?\"}}",
            skill_name, skill_name);
    }

    // Path safety: the resolved manifest must stay inside the skills dir
    // (redundant with ValidateSkillName + FindManifestPath, kept as a guard)
    std::string resolved;
    const std::string manifest_relative =
        std::filesystem::path(manifest_path).lexically_relative(std::filesystem::path(skills_dir)).generic_string();
    if (manifest_relative.empty() ||
        !ResolveSkillPath(skills_dir, manifest_relative, resolved, "skill manifest path"))
    {
        console::write_line("Skill manifest path rejected", console::TextOrigin::error);
        return LastSkillError();
    }

    std::string text;
    if (!ReadWholeFile(resolved, text))
    {
        console::write_line(fmt.Format("Failed to open skill file: %?", resolved), console::TextOrigin::error);
        return fmt.Format(
            "{\"error\":{\"type\":\"runtime_error\",\"message\":\"Failed to open skill file\",\"path\":\"%?\"}}",
            resolved);
    }

    const Manifest manifest = SplitManifest(text);

    // A frontmatter `name:` that disagrees with the requested skill name makes
    // the manifest invalid (it is rejected in the WorkingDir scan the same way)
    const auto name_it = manifest.fields.find("name");
    if (name_it != manifest.fields.end() && !name_it->second.empty() &&
        name_it->second != skill_name)
    {
        console::write_line(
            fmt.Format("Skill '%?' is invalid: its frontmatter name is '%?'", skill_name, name_it->second),
            console::TextOrigin::error);
        return fmt.Format(
            "{\"error\":{\"type\":\"invalid_skill\",\"message\":\"Skill manifest frontmatter name '%?' does not match the requested skill name '%?' - fix the manifest\"}}",
            name_it->second, skill_name);
    }

    // Description: the one announced in <available_skills> (the scan's
    // frontmatter value, or its "# heading"/stem fallback)
    const std::string &description = known->second;

    // The instructions: the manifest body (frontmatter stripped). A
    // frontmatter-less flat manifest is all body.
    std::string instructions = utf8::Sanitize(manifest.has_frontmatter ? manifest.body : text);
    if (instructions.empty())
    {
        console::write_line(fmt.Format("Skill '%?' has no instructions", skill_name), console::TextOrigin::error);
        return fmt.Format(
            "{\"error\":{\"type\":\"invalid_skill\",\"message\":\"Skill '%?' manifest has no instructions below its frontmatter\",\"skill_name\":\"%?\"}}",
            skill_name, skill_name);
    }

    std::string result_template =
        "{"
        "  \"status\": \"success\","
        "  \"skill\": {"
        "    \"name\": \"%?\","
        "    \"description\": \"%?\","
        "    \"manifest\": \"%?\","
        "    \"instructions\": %?"
        "  },"
        "  \"message\": \"Skill '%?' loaded. Its resources (templates, scripts) can be read with read_skill_resource.\""
        "}";

    return fmt.Format(result_template,
        skill_name,
        GetEscapedJSONString(description),
        resolved,
        GetEscapedJSONString(instructions),
        skill_name);
}
