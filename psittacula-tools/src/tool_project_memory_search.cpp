#include "tool_project_memory_search.h"
#include "console_writer.h"
#include "format_util.h"
#include "working_dir.h"

#include <algorithm>
#include <cctype>
#include <sstream>

namespace {

    /// Output caps: a huge memory must not flood the model context
    constexpr size_t kMaxResults = 25;
    constexpr size_t kSnippetMaxChars = 240;

    /// ASCII-only lowering, byte-wise: leaves all bytes >= 0x80 unchanged, so
    /// UTF-8 sequences pass through intact (the same fold the engine uses)
    std::string LowerAsciiCopy(const std::string &s)
    {
        std::string out(s);
        std::transform(out.begin(), out.end(), out.begin(),
            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return out;
    }

    /// Cuts long content for the response; never splits a UTF-8 sequence
    /// (a cut tail byte would become U+FFFD during the sanitize gate)
    std::string ClipUtf8Tail(const std::string &s, size_t max_chars)
    {
        if (s.size() <= max_chars)
            return s;

        size_t end = max_chars;
        while (end > 0 && (static_cast<unsigned char>(s[end]) & 0xC0) == 0x80)
            --end;

        return s.substr(0, end) + "...";
    }

} // namespace

void ToolProjectMemorySearch::GetParameters(std::vector<ToolParameter> &params_acc)
{
    params_acc.push_back({
        "query",
        "string",
        "Words to look for in topic, content, tags and related files.",
        false
        });

    params_acc.push_back({
        "topic",
        "string",
        "Topic filter: the fact topic should contain this substring.",
        false
        });

    params_acc.push_back({
        "tags",
        "string",
        "Comma-separated tag names, any-of match, e.g. \"build, cmake\".",
        false
        });

    params_acc.push_back({
        "limit",
        "integer",
        "Max facts to return (default 10).",
        false,
        "10"
        });
}

std::string ToolProjectMemorySearch::Execute(std::vector<ToolParameter> &params_values)
{
    console::write_line("Project memory search tool.", console::TextOrigin::tools);

    const std::string query = GetParam(params_values, "query");
    const std::string topic = GetParam(params_values, "topic");
    const std::string tags_param = GetParam(params_values, "tags");
    const std::string limit_str = GetParam(params_values, "limit", "10");

    const auto parse_int = [](const std::string &s, int fallback) {
        try {
            return std::stoi(s);
        } catch (...) {
            return fallback;
        }
    };

    int limit = parse_int(limit_str, 10);
    if (limit <= 0)
        limit = static_cast<int>(kMaxResults);

    ProjectMemoryDb db(WorkingDir::GetInstance().GetProjectDir());
    if (!db.Load()) {
        console::write_line("Project memory file is corrupted (JSON parse failure).",
                            console::TextOrigin::error);
        return R"({"error":{"type":"runtime_error",)"
               R"("message":"Project memory file is corrupted; fix or remove it manually"}})";
    }

    const std::vector<std::string> tags = ParseStringList(tags_param);
    const auto facts = db.SearchFacts(query, tags, topic);

    const size_t counted = std::min(facts.size(), kMaxResults);

    std::ostringstream results_json;
    for (size_t i = 0; i < counted && static_cast<int>(i) < limit; ++i) {
        const auto &fact = facts[i];

        if (i)
            results_json << ",";

        results_json << "{"
            << "\"id\":" << GetEscapedJSONString(fact.id) << ","
            << "\"topic\":" << GetEscapedJSONString(fact.topic) << ","
            << "\"tags\":" << JsonArrayParam(fact.tags) << ","
            << "\"content\":" << GetEscapedJSONString(ClipUtf8Tail(fact.content, kSnippetMaxChars)) << ","
            << "\"related_files\":" << JsonArrayParam(fact.related_files) << ","
            << "\"updated_at\":" << GetEscapedJSONString(fact.updated_at)
            << "}";
    }

    const bool truncated = facts.size() > counted;

    std::ostringstream json;
    json << "{\"ok\":true"
        << ",\"count\":" << counted;

    if (truncated)
        json << ",\"truncated\":true";

    json << ",\"results\":[" << results_json.str() << "]"
        << ",\"message\":" << GetEscapedJSONString(m_fmt.Format(
            "Found %? fact%?%?.",
            facts.size(),
            facts.size() == 1 ? "" : "s",
            truncated ? "; output truncated" : ""))
        << "}";

    console::write_line(m_fmt.Format("Project memory search: %? fact%?",
        facts.size(), facts.size() == 1 ? "" : "s"),
        console::TextOrigin::tools);

    return json.str();
}
