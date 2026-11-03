#ifndef PROJECT_MEMORY_TOOL_COMMON_H
#define PROJECT_MEMORY_TOOL_COMMON_H

#include "tool_base.h"
#include "project_memory_db.h"
#include "console_writer.h"
#include "format_util.h"
#include "working_dir.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

#include <rapidjson/document.h>

/// Shared plumbing for the project-memory tools.
///
/// The three memory tools do not receive a ProjectMemoryDb pointer: tools are
/// constructed by the factory without arguments, and the project directory is
/// a runtime setting (it can be switched mid-session), so the db is resolved
/// from the current sandbox on every execution and kept for the tool lifetime.
///
/// The memory tools are not undoable (CanBeReverted() == false): their state
/// intentionally persists between agent sessions, and the "undo" of a memory
/// write would look like a fact silently vanishing. Instead of the undo
/// stacks, Execute() snapshots project_memory.json before every mutation
/// (LastSnapshot()) so a failed / wrong store operation can be rolled back by
/// the calling code, and the JSON response always reports what happened.
class ProjectMemoryToolBase : public ToolBase {
    public:
        ToolBase *Clone() override = 0;

        void Undo() override {}
        void Redo() override {}

        bool CanBeReverted() override { return false; }

    protected:
        /// Locates the store inside the current project (sandbox) directory
        /// and loads it. A load failure is reported as an error response.
        bool EnsureLoaded()
        {
            m_db = ProjectMemoryDb(WorkingDir::GetInstance().GetProjectDir());

            if (!m_db.Load()) {
                console::write_line(
                    m_fmt.Format("Project memory store is corrupted (JSON parse failure): %?",
                                 m_db.FilePath()),
                    console::TextOrigin::error);
                SetMemoryError("{\"error\":{\"type\":\"runtime_error\","
                               "\"message\":\"Project memory file is corrupted; "
                               "fix or remove it manually\"}}");
                return false;
            }
            return true;
        }

        /// Error JSON for the last failed EnsureLoaded() / snapshot
        const std::string &LastMemoryError() const { return m_memory_error; }

        void SetMemoryError(const std::string &message) { m_memory_error = message; }

        /// Pre-mutation snapshot of the backing file (byte copy).
        /// Returns false (with LastMemoryError() filled) on a filesystem error.
        bool TakeSnapshot()
        {
            m_snapshot.clear();
            m_snapshot_path.clear();

            std::error_code ec;
            const std::filesystem::path src(m_db.FilePath());

            if (!std::filesystem::exists(src, ec) || ec) {
                // Nothing stored yet: nothing to roll back to
                return true;
            }

            std::ifstream in(src, std::ios::binary);
            if (!in) {
                SetMemoryError(std::string("{\"error\":{\"type\":\"runtime_error\","
                    "\"message\":\"Cannot open the memory file for a snapshot\",\"path\":\"")
                    + m_db.FilePath() + "\"}}");
                return false;
            }

            std::ostringstream buffer;
            buffer << in.rdbuf();
            m_snapshot = buffer.str();
            m_snapshot_path = m_db.FilePath();
            return true;
        }

        /// Copies the snapshot back (Undo() for manual rollback scenarios)
        void RestoreSnapshot()
        {
            if (m_snapshot_path.empty())
                return;

            std::ofstream out(m_snapshot_path, std::ios::binary | std::ios::trunc);
            if (!out)
                return;
            out.write(m_snapshot.data(), static_cast<std::streamsize>(m_snapshot.size()));
        }

        /// Parses one argument value into a string list.
        /// The LLM arguments arrive as flattened (name, value) pairs, where
        /// an array is a JSON string like "[\"a\",\"b\"]" (see
        /// ChunkCompletionProcessor::GetResponseTools); a comma-separated
        /// plain string is accepted too ("a, b" -> {"a","b"}).
        std::vector<std::string> ParseStringList(const std::string &value) const
        {
            std::vector<std::string> items;

            std::string v = value;
            UnEscapeSlashesInPath(v);

            const auto trimmed = [](const std::string &s) {
                const char *ws = " \t\n\r\f\v";
                const size_t b = s.find_first_not_of(ws);
                if (b == std::string::npos)
                    return std::string();
                const size_t e = s.find_last_not_of(ws);
                return s.substr(b, e - b + 1);
            };

            v = trimmed(v);
            if (v.empty())
                return items;

            // A bracketed array parses as JSON
            if (v.front() == '[') {
                rapidjson::Document doc;
                if (!doc.Parse(v.c_str()).HasParseError() && doc.IsArray()) {
                    for (const auto &item : doc.GetArray()) {
                        if (item.IsString())
                            items.emplace_back(item.GetString());
                        else if (item.IsNumber())
                            items.push_back(std::to_string(item.GetDouble()));
                        else if (item.IsBool())
                            items.emplace_back(item.GetBool() ? "true" : "false");
                    }
                    return items;
                }
                // A malformed array falls through to the CSV parsing
            }

            // Plain comma-separated string: quoted items first ("a,b","c")
            if (v.front() == '"') {
                // Minimal CSV handling for the model that ignored the JSON form
                std::string item;
                bool in_quotes = false;
                for (size_t i = 0; i < v.size(); ++i) {
                    const char c = v[i];
                    if (c == '"') {
                        if (in_quotes && i + 1 < v.size() && v[i + 1] == '"') {
                            item.push_back('"');
                            ++i;
                        } else {
                            in_quotes = !in_quotes;
                        }
                    } else if (c == ',' && !in_quotes) {
                        items.push_back(trimmed(item));
                        item.clear();
                    } else {
                        item.push_back(c);
                    }
                }
                if (!trimmed(item).empty())
                    items.push_back(trimmed(item));
                return items;
            }

            // "a, b, c" -> {"a","b","c"}; empty items are dropped
            std::string item;
            std::istringstream stream(v);
            while (std::getline(stream, item, ',')) {
                const std::string t = trimmed(item);
                if (!t.empty())
                    items.push_back(t);
            }

            return items;
        }

        /// JSON-escapes every list item and joins them as a JSON array
        std::string JsonArrayParam(const std::vector<std::string> &items) const
        {
            std::string out = "[";
            for (size_t i = 0; i < items.size(); ++i) {
                if (i)
                    out += ",";
                out += GetEscapedJSONString(items[i]);
            }
            out += "]";
            return out;
        }

        /// Serializes one task record as a JSON object; every string goes
        /// through GetEscapedJSONString, so quotes/backslashes/UTF-8 stay
        /// correct. `include_description == false` keeps list output short.
        std::string SerializeTaskJson(const TaskRecord &t,
                                      bool include_description = true) const
        {
            std::ostringstream json;
            json << "{"
                << "\"id\":" << GetEscapedJSONString(t.id)
                << ",\"title\":" << GetEscapedJSONString(t.title)
                << ",\"status\":" << GetEscapedJSONString(t.status)
                << ",\"priority\":" << GetEscapedJSONString(t.priority);

            if (include_description)
                json << ",\"description\":" << GetEscapedJSONString(t.description);

            json << ",\"blockers\":" << JsonArrayParam(t.blockers)
                << ",\"next_steps\":" << JsonArrayParam(t.next_steps)
                << ",\"related_files\":" << JsonArrayParam(t.related_files)
                << ",\"created_at\":" << GetEscapedJSONString(t.created_at)
                << ",\"updated_at\":" << GetEscapedJSONString(t.updated_at)
                << "}";
            return json.str();
        }

    protected:
        ProjectMemoryDb m_db{"."};
        std::string m_memory_error;
        std::string m_snapshot;
        std::string m_snapshot_path;

        Formatter m_fmt;
};

#endif // PROJECT_MEMORY_TOOL_COMMON_H
