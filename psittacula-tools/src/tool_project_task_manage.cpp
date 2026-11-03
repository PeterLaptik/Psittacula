#include "tool_project_task_manage.h"
#include "console_writer.h"
#include "format_util.h"
#include "working_dir.h"

#include <algorithm>
#include <cctype>
#include <optional>
#include <sstream>

namespace {

    // Statuses and priorities are free-text from the LLM: they are
    // normalized in the db (createTask / updateTask), so here only the
    // empty-means-keep semantics matter
    constexpr size_t kMaxTitleBytes = 300;

    std::string TrimCopy(const std::string &s)
    {
        const char *ws = " \t\n\r\f\v";
        const size_t begin = s.find_first_not_of(ws);
        if (begin == std::string::npos)
            return {};
        const size_t end = s.find_last_not_of(ws);
        return s.substr(begin, end - begin + 1);
    }

    std::string LowerAsciiCopy(const std::string &s)
    {
        std::string out(s);
        std::transform(out.begin(), out.end(), out.begin(),
            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return out;
    }

} // namespace

void ToolProjectTaskManage::GetParameters(std::vector<ToolParameter> &params_acc)
{
    params_acc.push_back({
        "action",
        "string",
        "One of: create, get, list, update, delete.",
        true
        });

    params_acc.push_back({
        "task_id",
        "string",
        "Task id for get / update / delete, e.g. \"task_3\".",
        false
        });

    params_acc.push_back({
        "title",
        "string",
        "create: the task title. update: empty = keep the current title.",
        false
        });

    params_acc.push_back({
        "status",
        "string",
        "todo | in_progress | blocked | done. update: empty = keep.",
        false
        });

    params_acc.push_back({
        "priority",
        "string",
        "low | medium | high. update: empty = keep.",
        false
        });

    params_acc.push_back({
        "description",
        "string",
        "What exactly must be done. update: empty = keep.",
        false
        });

    params_acc.push_back({
        "blockers",
        "string",
        "Comma-separated blockers (what prevents the work). update: empty = keep; "
        "a single dash \"-\" clears the list.",
        false
        });

    params_acc.push_back({
        "next_steps",
        "string",
        "Comma-separated concrete next steps. update: empty = keep; \"-\" clears.",
        false
        });

    params_acc.push_back({
        "related_files",
        "string",
        "Comma-separated file paths touched by the task. update: empty = keep; \"-\" clears.",
        false
        });
}

std::string ToolProjectTaskManage::Execute(std::vector<ToolParameter> &params_values)
{
    console::write_line("Project task manage tool.", console::TextOrigin::tools);

    const std::string action = LowerAsciiCopy(TrimCopy(GetParam(params_values, "action")));

    if (action.empty())
        return R"({"error":{"type":"invalid_arguments",)"
               R"("message":"Missing required parameter: action, one of create|get|list|update|delete"}})";

    if (!EnsureLoaded())
        return LastMemoryError();

    // ================= create =================
    if (action == "create")
    {
        const std::string title = TrimCopy(GetParam(params_values, "title"));
        if (title.empty())
            return R"({"error":{"type":"invalid_arguments",)"
                   R"("message":"create requires: title"}})";

        if (title.size() > kMaxTitleBytes)
            return m_fmt.Format(R"({"error":{"type":"invalid_arguments",)"
                R"("message":"Title is too large (%? bytes, max %?).","max_bytes":%?}})",
                title.size(), kMaxTitleBytes, kMaxTitleBytes);

        if (!TakeSnapshot())
            return LastMemoryError();

        TaskRecord task;
        task.title = title;
        task.status = GetParam(params_values, "status");
        task.priority = GetParam(params_values, "priority");
        task.description = GetParam(params_values, "description");
        task.blockers = ParseStringList(GetParam(params_values, "blockers"));
        task.next_steps = ParseStringList(GetParam(params_values, "next_steps"));
        task.related_files = ParseStringList(GetParam(params_values, "related_files"));

        const std::string task_id = m_db.CreateTask(task);
        if (task_id.empty())
            return R"({"error":{"type":"runtime_error","message":"Failed to create the task"}})";

        console::write_line("Created task " + task_id + ": " + title,
                            console::TextOrigin::tools);

        std::ostringstream json;
        json << "{\"ok\":true"
            << ",\"task_id\":" << GetEscapedJSONString(task_id)
            << ",\"status\":\"created\""
            << ",\"task\":" << SerializeTaskJson(m_db.getTask(task_id))
            << "}";

        return json.str();
    }

    // ================= get =================
    if (action == "get")
    {
        const std::string task_id = TrimCopy(GetParam(params_values, "task_id"));
        if (task_id.empty())
            return R"({"error":{"type":"invalid_arguments",)"
                   R"("message":"get requires: task_id"}})";

        const TaskRecord task = m_db.getTask(task_id);
        if (task.id.empty())
            return m_fmt.Format(R"({"error":{"type":"not_found",)"
                R"("message":"No task with id %?","task_id":"%?"}})", task_id, task_id);

        std::ostringstream json;
        json << "{\"ok\":true,\"task\":" << SerializeTaskJson(task) << "}";
        return json.str();
    }

    // ================= list =================
    if (action == "list")
    {
        const auto tasks = m_db.ListTasks();

        // Optional shortcut filters (kept simple: an exact normalized match)
        const std::string status_filter = LowerAsciiCopy(TrimCopy(GetParam(params_values, "status")));
        const std::string priority_filter = LowerAsciiCopy(TrimCopy(GetParam(params_values, "priority")));

        std::ostringstream items;
        size_t kept = 0;

        for (const auto &t : tasks)
        {
            if (!status_filter.empty() && LowerAsciiCopy(t.status) != status_filter)
                continue;
            if (!priority_filter.empty() && LowerAsciiCopy(t.priority) != priority_filter)
                continue;

            if (kept)
                items << ",";
            items << SerializeTaskJson(t, /*include_description=*/false);
            ++kept;
        }

        std::ostringstream json;
        json << "{\"ok\":true,\"count\":" << kept
            << ",\"tasks\":[" << items.str() << "]"
            << ",\"message\":" << GetEscapedJSONString(m_fmt.Format(
                "%? task%? in the notebook.", kept, kept == 1 ? "" : "s"))
            << "}";

        return json.str();
    }

    // ================= update =================
    if (action == "update")
    {
        const std::string task_id = TrimCopy(GetParam(params_values, "task_id"));
        if (task_id.empty())
            return R"({"error":{"type":"invalid_arguments",)"
                   R"("message":"update requires: task_id"}})";

        if (m_db.getTask(task_id).id.empty())
            return m_fmt.Format(R"({"error":{"type":"not_found",)"
                R"("message":"No task with id %?","task_id":"%?"}})", task_id, task_id);

        if (!TakeSnapshot())
            return LastMemoryError();

        TaskUpdate updates;

        // Scalar fields: the empty parameter means "keep" (the field stays
        // disengaged), a value means "set"
        {
            const std::string title = GetParam(params_values, "title");
            if (!title.empty())
                updates.title = TrimCopy(title);

            const std::string status = GetParam(params_values, "status");
            if (!status.empty())
                updates.status = status;

            const std::string priority = GetParam(params_values, "priority");
            if (!priority.empty())
                updates.priority = priority;

            const std::string description = GetParam(params_values, "description");
            if (!description.empty())
                updates.description = description;
        }

        // A single dash "-" means "clear the list" (an engaged empty list);
        // the empty parameter means "keep" (disengaged)
        const auto parse_update_list = [this, &params_values](const std::string &param_name)
            -> std::optional<std::vector<std::string>> {
            const std::string raw = GetParam(params_values, param_name);
            if (raw.empty())
                return std::nullopt;
            if (TrimCopy(raw) == "-")
                return std::vector<std::string>{};
            return ParseStringList(raw);
        };

        updates.blockers = parse_update_list("blockers");
        updates.next_steps = parse_update_list("next_steps");
        updates.related_files = parse_update_list("related_files");

        if (!m_db.UpdateTask(task_id, updates))
            return R"({"error":{"type":"runtime_error","message":"Failed to update the task"}})";

        console::write_line("Updated task " + task_id, console::TextOrigin::tools);

        std::ostringstream json;
        json << "{\"ok\":true"
            << ",\"task_id\":" << GetEscapedJSONString(task_id)
            << ",\"status\":\"updated\""
            << ",\"task\":" << SerializeTaskJson(m_db.getTask(task_id))
            << "}";

        return json.str();
    }

    // ================= delete =================
    if (action == "delete")
    {
        const std::string task_id = TrimCopy(GetParam(params_values, "task_id"));
        if (task_id.empty())
            return R"({"error":{"type":"invalid_arguments",)"
                   R"("message":"delete requires: task_id"}})";

        if (!TakeSnapshot())
            return LastMemoryError();

        if (!m_db.DeleteTask(task_id))
            return m_fmt.Format(R"({"error":{"type":"not_found",)"
                R"("message":"No task with id %?","task_id":"%?"}})", task_id, task_id);

        console::write_line("Deleted task " + task_id, console::TextOrigin::tools);

        std::ostringstream json;
        json << "{\"ok\":true"
            << ",\"task_id\":" << GetEscapedJSONString(task_id)
            << ",\"status\":\"deleted\""
            << "}";

        return json.str();
    }

    return m_fmt.Format(R"({"error":{"type":"invalid_arguments",)"
        R"("message":"Unknown action: %?, one of create|get|list|update|delete"}})", action);
}
