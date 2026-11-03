#include "tool_project_memory_store.h"
#include "console_writer.h"
#include "format_util.h"
#include "working_dir.h"

#include <sstream>

namespace {

    // The memory is a notebook, not a dump: huge records blow up the
    // context of every later search
    constexpr size_t kMaxContentBytes = 4000;
    constexpr size_t kMaxTopicBytes = 200;

    std::string TrimCopy(const std::string &s)
    {
        const char *ws = " \t\n\r\f\v";
        const size_t begin = s.find_first_not_of(ws);
        if (begin == std::string::npos)
            return {};
        const size_t end = s.find_last_not_of(ws);
        return s.substr(begin, end - begin + 1);
    }

} // namespace

void ToolProjectMemoryStore::GetParameters(std::vector<ToolParameter> &params_acc)
{
    params_acc.push_back({
        "topic",
        "string",
        "Short topic name, e.g. \"build configuration\".",
        true
        });

    params_acc.push_back({
        "content",
        "string",
        "The fact itself, one compact paragraph. No file dumps.",
        true
        });

    params_acc.push_back({
        "tags",
        "string",
        "Comma-separated tags, e.g. \"build, cmake\".",
        false
        });

    params_acc.push_back({
        "related_files",
        "string",
        "Comma- or JSON-array-separated file paths related to the fact.",
        false
        });

    params_acc.push_back({
        "replace_topic",
        "string",
        "Optional: instead of adding a new record, replace the whole topic "
        "(the newest fact of that topic is rewritten).",
        false
        });
}

std::string ToolProjectMemoryStore::Execute(std::vector<ToolParameter> &params_values)
{
    console::write_line("Project memory store tool.", console::TextOrigin::tools);

    const std::string topic = TrimCopy(GetParam(params_values, "topic"));
    const std::string content = GetParam(params_values, "content");
    const std::string replace_topic = TrimCopy(GetParam(params_values, "replace_topic"));

    if (content.empty())
        return R"({"error":{"type":"invalid_arguments",)"
               R"("message":"Missing required parameter: content"}})";

    if (topic.empty())
        return R"({"error":{"type":"invalid_arguments",)"
               R"("message":"Missing required parameter: topic"}})";

    if (content.size() > kMaxContentBytes)
        return m_fmt.Format(R"({"error":{"type":"invalid_arguments",)"
            R"("message":"Content is too large (%? bytes, max %?). Store a summary, not a raw file.","max_bytes":%?}})",
            content.size(), kMaxContentBytes, kMaxContentBytes);

    if (topic.size() > kMaxTopicBytes)
        return m_fmt.Format(R"({"error":{"type":"invalid_arguments",)"
            R"("message":"Topic is too large (%? bytes, max %?).","max_bytes":%?}})",
            topic.size(), kMaxTopicBytes, kMaxTopicBytes);

    ProjectMemoryDb db(WorkingDir::GetInstance().GetProjectDir());
    if (!db.Load())
        return R"({"error":{"type":"runtime_error",)"
               R"("message":"Project memory file is corrupted; fix or remove it manually"}})";

    if (!TakeSnapshot())
        return LastMemoryError();

    const std::vector<std::string> tags = ParseStringList(GetParam(params_values, "tags"));
    const std::vector<std::string> related_files = ParseStringList(GetParam(params_values, "related_files"));

    // Topic replace mode: the newest fact of the topic is rewritten in place
    // (id and created_at are kept, updated_at is refreshed)
    if (!replace_topic.empty())
    {
        const auto existing = db.SearchFacts("", {}, replace_topic);

        if (!existing.empty())
        {
            const std::string &fact_id = existing.front().id;
            if (!db.UpdateFact(fact_id, topic, tags, content, related_files))
                return R"({"error":{"type":"runtime_error",)"
                       R"("message":"Failed to update the fact"}})";

            console::write_line("Replaced fact " + fact_id + " (topic: " + topic + ")",
                                console::TextOrigin::tools);

            std::ostringstream json;
            json << "{\"ok\":true"
                << ",\"fact_id\":" << GetEscapedJSONString(fact_id)
                << ",\"mode\":\"replaced\""
                << ",\"replaced_count\":1"
                << ",\"message\":" << GetEscapedJSONString(m_fmt.Format(
                    "Replaced fact %? in topic '%?'. "
                    "%? other fact(s) also match the topic and were kept.",
                    fact_id, topic,
                    existing.size() > 1 ? m_fmt.Format("%?", existing.size() - 1) : std::string("no")))
                << "}";

            return json.str();
        }
        // The topic has no facts yet: fall through and store a fresh record
    }

    const std::string fact_id = db.StoreFact(topic, tags, content, related_files);
    if (fact_id.empty())
        return R"({"error":{"type":"runtime_error",)"
               R"("message":"Failed to store the fact"}})";

    console::write_line("Stored fact " + fact_id + " (topic: " + topic + ")",
                        console::TextOrigin::tools);

    std::ostringstream json;
    json << "{\"ok\":true"
        << ",\"fact_id\":" << GetEscapedJSONString(fact_id)
        << ",\"mode\":\"appended\""
        << ",\"topic\":" << GetEscapedJSONString(topic)
        << ",\"message\":" << GetEscapedJSONString(m_fmt.Format(
            "Stored fact %? under topic '%?'.", fact_id, topic))
        << "}";

    return json.str();
}
