#include "working_dir.h"
#include "console_writer.h"
#include "dialogue_body.h"
#include <iostream>
#include <filesystem>
#include <algorithm>
#include <cctype>
#include <fstream>
#include <iterator>
#include <vector>

using console::TextOrigin;

namespace fs = std::filesystem;

const char * const kDefaultDir = "Psittacula";
const char * const kModelsSubDir = "models";
const char * const kSettingsSubDir = "settings";
const char * const kSkillsSubDir = "skills";
const char * const kSkillManifestName = "SKILL.md";
const char * const kProjectsSubDir = "projects";
const char * const kLogsSubDir = "logs";

namespace {
    // L0/L1/L2 helpers for FindSkills.
    // L0: remove leading and trailing whitespace.
    std::string TrimCopy(const std::string &s)
    {
        const auto is_space = [](unsigned char c) { return std::isspace(c) != 0; };
        std::string::size_type b = 0;
        while (b < s.size() && is_space(static_cast<unsigned char>(s[b])))
            ++b;
        std::string::size_type e = s.size();
        while (e > b && is_space(static_cast<unsigned char>(s[e - 1])))
            --e;
        return s.substr(b, e - b);
    }

    // L1: lowercase ASCII only (paths and manifest keys are ASCII by project convention).
    std::string ToLowerAscii(const std::string &s)
    {
        std::string out = s;
        std::transform(out.begin(), out.end(), out.begin(),
            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return out;
    }

    // L2: read a whole file as one UTF-8 string; -1 size on failure.
    bool ReadSkillManifest(const fs::path &path, std::string &out)
    {
        std::ifstream in(path, std::ios::binary);
        if (!in)
            return false;

        out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        return static_cast<bool>(in) || in.eof();
    }

    // L2: extract `name` / `description` values from a skill md-file:
    // YAML frontmatter delimited by "---" lines with "key: value" entries;
    // a single inline "# title" heading is accepted as a fallback description.
    struct SkillFields
    {
        bool has_name = false;
        bool has_desc = false;
        std::string name;
        std::string description;
    };

    SkillFields ParseSkillManifest(const std::string &text)
    {
        // CRLF/CR to LF so that line splitting sees a uniform separator.
        std::string content = text;
        std::replace(content.begin(), content.end(), '\r', '\n');

        SkillFields fields;
        std::vector<std::string> lines;

        std::string::size_type pos = 0;
        while (pos <= content.size())
        {
            std::string::size_type nl = content.find('\n', pos);
            if (nl == std::string::npos)
                nl = content.size();
            lines.push_back(content.substr(pos, nl - pos));
            if (nl == content.size())
                break;
            pos = nl + 1;
        }

        bool in_frontmatter = false;
        bool seen_content = false;

        for (const std::string &line : lines)
        {
            const std::string trimmed = TrimCopy(line);

            if (trimmed.empty())
                continue;

            if (trimmed == "---")
            {
                if (!in_frontmatter)
                {
                    if (!seen_content)
                    {
                        in_frontmatter = true;  // opening delimiter of the frontmatter
                        seen_content = true;
                        continue;
                    }
                    break; // stray delimiter: give up after any non-frontmatter line
                }
                in_frontmatter = false;
                break;
            }
            seen_content = true;

            // "key: value" inside the frontmatter only
            if (in_frontmatter)
            {
                const std::string::size_type sep = trimmed.find(':');
                if (sep != std::string::npos)
                {
                    const std::string key = ToLowerAscii(TrimCopy(trimmed.substr(0, sep)));
                    const std::string value = TrimCopy(trimmed.substr(sep + 1));
                    if (key == "name")
                    {
                        fields.name = value;
                        fields.has_name = !value.empty();
                    }
                    else if (key == "description")
                    {
                        fields.description = value;
                        fields.has_desc = !value.empty();
                    }
                }
                continue;
            }

            // Outside frontmatter: a single "# heading" may serve as title/description
            if (trimmed[0] == '#')
            {
                if (fields.has_desc)
                    break; // second heading: keep the first one

                const std::string::size_type hash = trimmed.find_first_not_of('#');
                if (hash != std::string::npos) // otherwise the line is just "###"
                {
                    const std::string heading = TrimCopy(trimmed.substr(hash));
                    if (!heading.empty())
                    {
                        fields.description = heading;
                        fields.has_desc = true;
                    }
                }
                break;
            }

            break; // any other content line: stop scanning
        }

        // No frontmatter and no heading: fields stay empty; the caller
        // falls back to the file name.
        return fields;
    }

    void CreateDirsNoThrow(const fs::path &dir, Formatter &fmt)
    {
        std::error_code ec;
        fs::create_directories(dir, ec);
        if (ec)
            console::write_line(
                fmt.Format("Failed to create directory '%?': %?", dir.string(), ec.message()),
                TextOrigin::error);
    }
}

WorkingDir& WorkingDir::GetInstance()
{
    static WorkingDir instance;
    if (instance.m_workdir.empty())
    {
        instance.CreateWorkingDirs();
        instance.FindModels();
        instance.FindSkills();
        instance.SetProjectDir(instance.GetProjectDir());
    }

    return instance;
}

void WorkingDir::SetWorkDir(const std::string &path)
{
    WorkingDir &instance = WorkingDir::GetInstance();

    {
        std::error_code ec;
        fs::create_directories(path, ec);
        if (ec)
        {
            console::write_line(
                instance.m_fmt.Format("Failed to set workdir '%?': %?", path, ec.message()),
                TextOrigin::error);
            return; // the rest would fail identically: do not spam
        }
    }

    instance.m_workdir = path;

    // Create subdirectories if they don't exist (failures are logged, not thrown)
    fs::path base = instance.m_workdir;
    fs::path models = base / kModelsSubDir;
    fs::path settings = base / kSettingsSubDir;
    fs::path skills = base / kSkillsSubDir;
    fs::path projects = base / kProjectsSubDir;
    fs::path logs = base / kLogsSubDir;
    CreateDirsNoThrow(models, instance.m_fmt);
    CreateDirsNoThrow(settings, instance.m_fmt);
    CreateDirsNoThrow(skills, instance.m_fmt);
    CreateDirsNoThrow(projects, instance.m_fmt);
    CreateDirsNoThrow(logs, instance.m_fmt);

    instance.m_project_dir = projects.string();

    instance.UpdateModels();
    instance.UpdateSkills();
}

void WorkingDir::SetProjectDir(const std::string &path)
{
    m_project_dir = path;

    m_projects_files.clear();

    try
    {
        fs::directory_entry dir(path);
        if (!dir.exists() || !dir.is_directory())
        {
            console::write_line("Project dir is not found or is not a directory!", TextOrigin::error);
            return;
        }

        for (const auto &entry : fs::recursive_directory_iterator(dir))
        {
            if (entry.is_regular_file())
            {
                const fs::path full_path = entry.path();
                m_projects_files.emplace_back(full_path.filename().string(), full_path.generic_string());
            }
        }
    }
    catch (const std::exception &e)
    {
        console::write_line("Error on searching project files:", TextOrigin::error);
        console::write_line(e.what(), TextOrigin::error);
    }
}

void WorkingDir::UpdateModels()
{
    models_list.clear();
    FindModels();
}

const std::vector<std::string>& WorkingDir::GetModelsList() const
{
    return models_list;
}

void WorkingDir::UpdateSkills()
{
    m_skills.clear();
    FindSkills();
}

const std::map<std::string, std::string> & WorkingDir::GetSkillsList() const
{
    return m_skills;
}

std::string WorkingDir::GetProjectDir() const
{
    return m_project_dir.empty() ? m_workdir + '/' + "projects/" : m_project_dir;
}

std::string WorkingDir::GetModelsDir() const
{
    return m_workdir + '/' + "models/";
}

std::string WorkingDir::GetSettingsDir() const
{
    return m_workdir + '/' + "settings/";
}

std::string WorkingDir::GetSkillsDir() const
{
    return m_workdir + '/' + "skills/";
}

std::string WorkingDir::GetLogsDir() const
{
    return m_workdir + '/' + "logs/";
}

const std::vector<ProjectFile>& WorkingDir::GetProjectFilesList() const
{
    return m_projects_files;
}

std::string WorkingDir::GetWorkDir() const
{
    return m_workdir;
}

void WorkingDir::FindModels()
{
    try
    {
        // Root dir
        fs::directory_entry root_dir(m_workdir);
        if(!root_dir.exists() || !root_dir.is_directory())
        {
            console::write_line("Workdir is not found or is not a directory!", TextOrigin::error);
            return;
        }

        // Models dir
        fs::directory_entry models_dir;
        for (const auto &entry : fs::directory_iterator(root_dir)) {
            if (entry.is_directory() && entry.path().filename() == kModelsSubDir) {
                models_dir = entry;
            }
        }

        if (models_dir.path().filename().empty())
        {
            std::string msg = m_fmt.Format("Models directory is not found in '%?'", root_dir.path().string());
            console::write_line(msg, TextOrigin::error);
            return;
        }

        // Models list
        for (const auto &entry : fs::recursive_directory_iterator(models_dir)) {
            if (entry.is_regular_file() && entry.path().extension() == ".txt") {
                models_list.push_back(entry.path().string());
            }
        }
    }
    catch (const std::exception &e)
    {
        console::write_line("Error on searching models:", TextOrigin::error);
        console::write_line(e.what(), TextOrigin::error);
    }
}

void WorkingDir::FindSkills()
{
    try
    {
        // Skills dir
        fs::directory_entry skills_dir(m_workdir + '/' + kSkillsSubDir);
        if (!skills_dir.exists() || !skills_dir.is_directory())
        {
            // Not an error: skills are optional, the directory is created on demand
            return;
        }

        // Skills list: only md
        const auto is_manifest = [](const fs::path &p) {
            std::string ext = p.extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(),
                [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return ext == ".md";
        };

        // Parse md-file and save name / description from md-file
        std::vector<fs::path> manifests;
        for (const auto &entry : fs::recursive_directory_iterator(skills_dir))
        {
            if (entry.is_regular_file() && is_manifest(entry.path()))
                manifests.push_back(entry.path());
        }
        std::sort(manifests.begin(), manifests.end());

        for (const fs::path &manifest_path : manifests)
        {
            const std::string stem = manifest_path.stem().string();

            // Skill name: directory name for skills/<name>/SKILL.md
            // (or subdirectory name for nested manifests), otherwise the file stem.
            const fs::path parent_name = manifest_path.parent_path().filename();
            const bool in_named_dir =
                !parent_name.empty() && parent_name.string() != kSkillsSubDir;
            const std::string skill_name = in_named_dir ? parent_name.string() : stem;

            // Read and parse the manifest; unreadable files are reported and skipped.
            std::string text;
            if (!ReadSkillManifest(manifest_path, text))
            {
                console::write_line(
                    m_fmt.Format("Failed to read skill file '%?'", manifest_path.string()),
                    TextOrigin::error);
                continue;
            }

            const SkillFields fields = ParseSkillManifest(text);

            // A frontmatter `name:` that disagrees with the file/folder name makes
            // the skill unusable (same rule as the load_skill tool's invalid_skill);
            // the display name stays in sync with what load_skill accepts.
            if (fields.has_name && fields.name != skill_name)
            {
                console::write_line(
                    m_fmt.Format("Skill '%?' ignored: manifest name '%?' does not match its directory or file name",
                        skill_name, fields.name),
                    TextOrigin::error);
                continue;
            }

            // Description: frontmatter `description:`; fallback chain:
            // inline "# heading" (parsed above) -> file stem. A skill without
            // any description is still listed, keyed by its name.
            const std::string &description =
                !fields.description.empty() ? fields.description : stem;
            m_skills[skill_name] = description;
        }
    }
    catch (const std::exception &e)
    {
        console::write_line("Error on searching skills:", TextOrigin::error);
        console::write_line(e.what(), TextOrigin::error);
    }
}

void WorkingDir::CreateWorkingDirs()
{
    fs::path home_dir = "";

#ifdef _WIN32
    const char *home = std::getenv("USERPROFILE");
    if (home) 
    {
        const char *drive = std::getenv("HOMEDRIVE");
        const char *path = std::getenv("HOMEPATH");
        if (drive && path)
            home_dir = fs::path(drive) / path / "Documents" / kDefaultDir;
    }
#else
    const char *home = std::getenv("HOME");
    home_dir = fs::path(home ? fs::path(home) / kDefaultDir : "");
#endif

    if (!fs::exists(home_dir))
    {
        console::write_line(m_fmt.Format("Creating working dir: %?", home_dir.string()), TextOrigin::tools);
        std::error_code ec;
        fs::create_directories(home_dir, ec);
        if (ec) 
        {
            console::write_line(m_fmt.Format("Failed to create directory: %?", ec.message()), TextOrigin::error);
            return;
        }
    }

    m_workdir = home_dir.string();

    fs::path base = m_workdir;
    fs::path models = base / kModelsSubDir;
    fs::path settings = base / kSettingsSubDir;
    fs::path skills = base / kSkillsSubDir;
    fs::path projects = base / kProjectsSubDir;
    fs::path logs = base / kLogsSubDir;
    CreateDirsNoThrow(models, m_fmt);
    CreateDirsNoThrow(settings, m_fmt);
    CreateDirsNoThrow(skills, m_fmt);
    CreateDirsNoThrow(projects, m_fmt);
    CreateDirsNoThrow(logs, m_fmt);

    m_project_dir = projects.string();
}

bool WorkingDir::IsInWorkDir(const std::string &path) const
{
    namespace fs = std::filesystem;

    try
    {
        fs::path sandbox = fs::weakly_canonical(m_project_dir);
        fs::path target = fs::weakly_canonical(path);

#ifdef _WIN32
        // Normalize case for Windows
        auto normalize = [](const fs::path &p) {
            std::string s = p.string();
            std::transform(s.begin(), s.end(), s.begin(),
                [](unsigned char c) { return std::tolower(c); });
            return fs::path(s);
            };

        sandbox = normalize(sandbox);
        target = normalize(target);
#endif

        // Explicit equality check
        if (target == sandbox)
            return true;

        // Walk upward from target until root or sandbox is found
        fs::path cur = target;
        while (!cur.empty())
        {
            if (cur == sandbox)
                return true;

            fs::path parent = cur.parent_path();
            if (parent == cur) // reached: no further progress possible
                break;

            cur = parent;
        }

        return false;
    }
    catch (...)
    {
        return false;
    }
}
