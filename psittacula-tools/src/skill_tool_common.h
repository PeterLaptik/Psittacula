#ifndef SKILL_TOOL_COMMON_H
#define SKILL_TOOL_COMMON_H

#include "tool_base.h"
#include "format_util.h"

#include <filesystem>
#include <string>
#include <system_error>

namespace fs = std::filesystem;

/// Shared plumbing for the skills-library tools (load_skill, read_skill_resource).
///
/// The skills library lives OUTSIDE the project (sandbox) directory - in the
/// workdir's skills/ - so these tools deliberately do not use the file tools'
/// ResolveProjectPath()/IsInWorkDir() plumbing: their "root" is the skills
/// directory (or one skill's directory) passed by the caller.
///
/// Both tools are read-only: they never modify the library, so they are not
/// undoable (CanBeReverted() == false, like the project-memory tools).
class SkillToolBase : public ToolBase {
    public:
        void Undo() override {}
        void Redo() override {}

        bool CanBeReverted() override { return false; }

    protected:
        /// Skill names are plain identifiers: a single directory/file name
        /// component (no separators, no "." / ".." segments) - they are
        /// interpolated into paths by the callers.
        bool ValidateSkillName(const std::string &skill_name)
        {
            m_skill_error.clear();

            if (skill_name.empty())
            {
                SetSkillError(
                    "{\"error\":{\"type\":\"invalid_arguments\","
                    "\"message\":\"Missing required parameter: skill_name\"}}");
                return false;
            }

            const bool has_separator =
                skill_name.find('/') != std::string::npos ||
                skill_name.find('\\') != std::string::npos;
            const bool is_dot_segment =
                skill_name == "." || skill_name == "..";

            if (has_separator || is_dot_segment)
            {
                SetSkillError(m_fmt.Format(
                    "{\"error\":{\"type\":\"permission_denied\","
                    "\"message\":\"skill_name must be a plain skill name "
                    "(a single name, no path separators)\",\"skill_name\":\"%?\"}}",
                    skill_name));
                return false;
            }

            return true;
        }

        /// Resolves `relative_path` against the given root directory.
        /// Rejects empty paths, absolute paths and ".."-segments; on success
        /// the resolved (generic) path is canonicalization-checked to stay
        /// inside the root. LastSkillError() is filled on failure.
        bool ResolveSkillPath(const std::string &root_dir,
                              const std::string &relative_path,
                              std::string &resolved,
                              const std::string &what = "relative_path")
        {
            m_skill_error.clear();

            if (relative_path.empty())
            {
                SetSkillError(m_fmt.Format(
                    "{\"error\":{\"type\":\"invalid_arguments\","
                    "\"message\":\"Missing required parameter: %?\"}}",
                    what));
                return false;
            }

            // Backslashes are escapes for the LLM, not path separators here
            std::string unescaped = relative_path;
            UnEscapeSlashesInPath(unescaped);

            const fs::path requested(unescaped);

            if (requested.is_absolute())
            {
                SetSkillError(m_fmt.Format(
                    "{\"error\":{\"type\":\"permission_denied\","
                    "\"message\":\"%? must be relative to the skill's directory\",\"path\":\"%?\"}}",
                    what, relative_path));
                return false;
            }

            // ".."-segments are rejected outright: the library is addressed
            // by relative paths ("references/x.md", "scripts/parse.py"),
            // never by walking around it
            for (const auto &part : requested)
            {
                if (part == "..")
                {
                    SetSkillError(m_fmt.Format(
                        "{\"error\":{\"type\":\"permission_denied\","
                        "\"message\":\"%? must not contain '..' segments\",\"path\":\"%?\"}}",
                        what, relative_path));
                    return false;
                }
            }

            std::error_code ec;
            const fs::path root = fs::weakly_canonical(fs::path(root_dir), ec);
            if (ec || root.empty())
            {
                SetSkillError(m_fmt.Format(
                    "{\"error\":{\"type\":\"runtime_error\","
                    "\"message\":\"The skills directory is not accessible\",\"path\":\"%?\"}}",
                    root_dir));
                return false;
            }

            const fs::path target = root / requested;

            // Resolve symlinks etc. where possible: walk up to the nearest
            // existing ancestor, canonicalize it, and verify containment
            fs::path check = target;
            while (!fs::exists(check, ec) && !ec)
            {
                const fs::path parent = check.parent_path();
                if (parent == check || parent == root)
                    break;
                check = parent;
            }

            fs::path canonical = fs::weakly_canonical(check, ec);
            if (ec)
                canonical = target; // best effort: a pure lexical target

            fs::path canonical_norm = canonical;
            fs::path root_norm = root;
#ifdef _WIN32
            // Case-normalize both sides exactly like WorkingDir::IsInWorkDir
            const auto fold = [](fs::path p) {
                std::string s = p.string();
                std::transform(s.begin(), s.end(), s.begin(),
                    [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                return fs::path(s);
            };
            canonical_norm = fold(canonical);
            root_norm = fold(root);
#endif

            if (canonical_norm != root_norm && !IsInside(canonical_norm, root_norm))
            {
                SetSkillError(m_fmt.Format(
                    "{\"error\":{\"type\":\"permission_denied\","
                    "\"message\":\"%? escapes the skill directory\",\"path\":\"%?\"}}",
                    what, relative_path));
                return false;
            }

            resolved = target.generic_string();
            return true;
        }

        /// Error JSON of the last failed ValidateSkillName()/ResolveSkillPath()
        const std::string &LastSkillError() const { return m_skill_error; }

        void SetSkillError(const std::string &message) { m_skill_error = message; }

    private:
        static bool IsInside(const fs::path &target, const fs::path &root)
        {
            // Both paths are already normalized the same way
            fs::path cur = target;
            while (true)
            {
                const fs::path parent = cur.parent_path();
                if (parent == cur)
                    return false;
                if (parent == root)
                    return true;
                cur = parent;
            }
        }

        std::string m_skill_error;
        Formatter m_fmt;
};

#endif // SKILL_TOOL_COMMON_H
