#include "project_memory_db.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <chrono>
#include <ctime>
#include <iomanip>
#include <algorithm>
#include <cctype>
#include <stdexcept>

#include <rapidjson/document.h>
#include <rapidjson/writer.h>
#include <rapidjson/stringbuffer.h>
#include <rapidjson/prettywriter.h>

namespace fs = std::filesystem;

namespace {

    /// UTC ISO timestamp ("Z" suffix used to mean UTC, so the time must
    /// actually be taken in UTC)
    std::string nowIso() {
        auto now = std::chrono::system_clock::now();
        auto t = std::chrono::system_clock::to_time_t(now);
        std::tm tm{};
#ifdef _WIN32
        gmtime_s(&tm, &t);
#else
        gmtime_r(&t, &tm);
#endif
        std::ostringstream oss;
        oss << std::put_time(&tm, "%Y-%m-%dT%H:%M:%SZ");
        return oss.str();
    }

    /// ASCII-only lowering, byte-wise: leaves all bytes >= 0x80 unchanged in
    /// the C locale, so UTF-8 sequences pass through intact - the match stays
    /// ASCII-case-insensitive and never corrupts Cyrillic/emoji text
    /// (the same fold the engine uses for path comparison).
    std::string LowerAsciiCopy(const std::string &s) {
        std::string out(s);
        std::transform(out.begin(), out.end(), out.begin(),
            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return out;
    }

    /// Leading/trailing whitespace cut
    std::string TrimCopy(const std::string &s) {
        const char *ws = " \t\n\r\f\v";
        const size_t begin = s.find_first_not_of(ws);
        if (begin == std::string::npos)
            return {};
        const size_t end = s.find_last_not_of(ws);
        return s.substr(begin, end - begin + 1);
    }

    /// Numeric suffix of "task_42" -> 42 (0 when the id has no digits)
    unsigned long long ExtractIdSuffix(const std::string &id) {
        size_t pos = id.find_last_not_of("0123456789");
        if (pos == std::string::npos)
            return 0; // all digits, not our prefixed id shape
        if (pos + 1 >= id.size())
            return 0;
        try {
            return std::stoull(id.substr(pos + 1));
        } catch (...) {
            return 0;
        }
    }

    /// Canonical task statuses (the LLM is told these exact words; aliases
    /// are normalized on input so slightly-off values still land right)
    const char * const kStatuses[] = { "todo", "in_progress", "blocked", "done" };

    /// Canonical priorities
    const char * const kPriorities[] = { "low", "medium", "high" };

    bool InList(const std::string &value, const char * const *list, size_t count) {
        const std::string v = LowerAsciiCopy(TrimCopy(value));
        for (size_t i = 0; i < count; ++i)
            if (v == list[i])
                return true;
        return false;
    }

    /// "Todo" / "IN-PROGRESS" / "doing" -> canonical form; "" when unknown
    std::string NormalizeStatus(const std::string &raw) {
        std::string v = LowerAsciiCopy(TrimCopy(raw));
        if (v.empty())
            return "todo";
        // common aliases the model might output
        static const char * const in_progress_aliases[] = {
            "in_progress", "in-progress", "inprogress", "in progress", "doing", "wip"
        };
        for (const char *a : in_progress_aliases)
            if (v == a)
                return "in_progress";
        if (v == "complete" || v == "completed" || v == "closed" || v == "finished")
            return "done";
        if (v == "block" || v == "stuck" || v == "waiting")
            return "blocked";
        if (v == "backlog" || v == "new" || v == "open")
            return "todo";

        if (InList(raw, kStatuses, sizeof(kStatuses) / sizeof(kStatuses[0])))
            return v;
        return {}; // unknown
    }

    /// "Critical"/"Major" -> "high", "Minor" -> "low"; "" when unknown
    std::string NormalizePriority(const std::string &raw) {
        std::string v = LowerAsciiCopy(TrimCopy(raw));
        if (v.empty())
            return "medium";
        if (v == "critical" || v == "urgent" || v == "major" || v == "max" || v == "p0" || v == "p1")
            return "high";
        if (v == "minor" || v == "min" || v == "p3" || v == "p4")
            return "low";
        if (v == "normal" || v == "p2")
            return "medium";
        if (InList(raw, kPriorities, sizeof(kPriorities) / sizeof(kPriorities[0])))
            return v;
        return {}; // unknown
    }

    void NormalizeTaskRecord(TaskRecord &task) {
        // NormalizeStatus("") is "todo" and unknown inputs normalize to "",
        // so: valid input keeps its canonical form, the rest gets the default
        const std::string status = NormalizeStatus(task.status);
        task.status = status.empty() ? std::string("todo") : status;

        const std::string priority = NormalizePriority(task.priority);
        task.priority = priority.empty() ? std::string("medium") : priority;
    }

    /// Reads a JSON array of strings; a scalar string is also accepted
    /// (single-element array) - tolerant parsing for model-supplied data
    std::vector<std::string> ReadStringArray(const rapidjson::Value &parent,
                                             const char *field) {
        std::vector<std::string> out;
        if (!parent.IsObject() || !parent.HasMember(field))
            return out;

        const rapidjson::Value &v = parent[field];

        if (v.IsArray()) {
            for (const auto &item : v.GetArray())
                if (item.IsString())
                    out.emplace_back(item.GetString());
                else if (item.IsBool())
                    out.emplace_back(item.GetBool() ? "true" : "false");
                else if (item.IsNumber())
                    out.push_back(std::to_string(item.GetDouble()));
        } else if (v.IsString()) {
            out.emplace_back(v.GetString());
        }

        return out;
    }

    std::string ReadString(const rapidjson::Value &parent, const char *field) {
        if (parent.IsObject() && parent.HasMember(field) && parent[field].IsString())
            return parent[field].GetString();
        return {};
    }

    /// Backward compatibility: ids were "fact_<n>" / "task_<n>" since the first
    /// sketch, so a file without counters resumes after the highest seen suffix
    void DeriveCounters(ProjectMemoryStoreData &data) {
        for (const auto &f : data.facts)
            data.next_fact_id = std::max(data.next_fact_id, ExtractIdSuffix(f.id) + 1);
        for (const auto &t : data.tasks)
            data.next_task_id = std::max(data.next_task_id, ExtractIdSuffix(t.id) + 1);
    }

} // namespace

ProjectMemoryDb::ProjectMemoryDb(const std::string &root_dir) {
    fs::path p(root_dir);
    p /= ".psittacula";
    p /= "project_memory.json";
    file_path_ = p.string();
}

bool ProjectMemoryDb::Load() {
    data_ = ProjectMemoryStoreData{}; // drop any previous in-memory data

    std::ifstream in(file_path_, std::ios::binary);
    if (!in)
        return true; // file doesn't exist yet: a valid empty store

    std::stringstream buffer;
    buffer << in.rdbuf();

    rapidjson::Document doc;
    doc.Parse(buffer.str().c_str());

    if (doc.HasParseError() || !doc.IsObject())
        return false; // broken JSON: let the caller decide (the file stays untouched)

    data_.next_fact_id = 1;
    if (doc.HasMember("next_fact_id") && doc["next_fact_id"].IsUint64())
        data_.next_fact_id = doc["next_fact_id"].GetUint64();

    data_.next_task_id = 1;
    if (doc.HasMember("next_task_id") && doc["next_task_id"].IsUint64())
        data_.next_task_id = doc["next_task_id"].GetUint64();

    if (doc.HasMember("facts") && doc["facts"].IsArray()) {
        for (const auto &item : doc["facts"].GetArray()) {
            MemoryFact fact;
            fact.id = ReadString(item, "id");
            fact.topic = ReadString(item, "topic");
            fact.tags = ReadStringArray(item, "tags");
            fact.content = ReadString(item, "content");
            fact.related_files = ReadStringArray(item, "related_files");
            fact.created_at = ReadString(item, "created_at");
            fact.updated_at = ReadString(item, "updated_at");

            if (fact.id.empty() || fact.content.empty())
                continue; // a record without id/content is unusable

            data_.facts.push_back(std::move(fact));
        }
    }

    if (doc.HasMember("tasks") && doc["tasks"].IsArray()) {
        for (const auto &item : doc["tasks"].GetArray()) {
            TaskRecord task;
            task.id = ReadString(item, "id");
            task.title = ReadString(item, "title");
            task.status = ReadString(item, "status");
            task.priority = ReadString(item, "priority");
            task.description = ReadString(item, "description");
            task.blockers = ReadStringArray(item, "blockers");
            task.next_steps = ReadStringArray(item, "next_steps");
            task.related_files = ReadStringArray(item, "related_files");
            task.created_at = ReadString(item, "created_at");
            task.updated_at = ReadString(item, "updated_at");

            if (task.id.empty() || task.title.empty())
                continue;

            NormalizeTaskRecord(task); // legacy/malformed statuses and priorities
            data_.tasks.push_back(std::move(task));
        }
    }

    DeriveCounters(data_);
    return true;
}

bool ProjectMemoryDb::Save() const {
    std::error_code ec;
    const fs::path final_path(file_path_);
    const fs::path tmp_path = final_path.string() + ".tmp";

    if (final_path.has_parent_path())
        fs::create_directories(final_path.parent_path(), ec); // first Save in a new project

    rapidjson::Document doc;
    doc.SetObject();
    rapidjson::Document::AllocatorType &alloc = doc.GetAllocator();

    rapidjson::Value facts(rapidjson::kArrayType);
    for (const auto &f : data_.facts) {
        rapidjson::Value item(rapidjson::kObjectType);
        item.AddMember("id", rapidjson::Value(f.id.c_str(), alloc).Move(), alloc);
        item.AddMember("topic", rapidjson::Value(f.topic.c_str(), alloc).Move(), alloc);

        rapidjson::Value tags(rapidjson::kArrayType);
        for (const auto &t : f.tags)
            tags.PushBack(rapidjson::Value(t.c_str(), alloc).Move(), alloc);
        item.AddMember("tags", tags.Move(), alloc);

        item.AddMember("content", rapidjson::Value(f.content.c_str(), alloc).Move(), alloc);

        rapidjson::Value files(rapidjson::kArrayType);
        for (const auto &p : f.related_files)
            files.PushBack(rapidjson::Value(p.c_str(), alloc).Move(), alloc);
        item.AddMember("related_files", files.Move(), alloc);

        item.AddMember("created_at", rapidjson::Value(f.created_at.c_str(), alloc).Move(), alloc);
        item.AddMember("updated_at", rapidjson::Value(f.updated_at.c_str(), alloc).Move(), alloc);
        facts.PushBack(item.Move(), alloc);
    }
    doc.AddMember("facts", facts.Move(), alloc);

    rapidjson::Value tasks(rapidjson::kArrayType);
    for (const auto &t : data_.tasks) {
        rapidjson::Value item(rapidjson::kObjectType);
        item.AddMember("id", rapidjson::Value(t.id.c_str(), alloc).Move(), alloc);
        item.AddMember("title", rapidjson::Value(t.title.c_str(), alloc).Move(), alloc);
        item.AddMember("status", rapidjson::Value(t.status.c_str(), alloc).Move(), alloc);
        item.AddMember("priority", rapidjson::Value(t.priority.c_str(), alloc).Move(), alloc);
        item.AddMember("description", rapidjson::Value(t.description.c_str(), alloc).Move(), alloc);

        auto add_array = [&](const char *name, const std::vector<std::string> &values) {
            rapidjson::Value arr(rapidjson::kArrayType);
            for (const auto &v : values)
                arr.PushBack(rapidjson::Value(v.c_str(), alloc).Move(), alloc);
            item.AddMember(rapidjson::Value(name, alloc).Move(), arr.Move(), alloc);
        };
        add_array("blockers", t.blockers);
        add_array("next_steps", t.next_steps);
        add_array("related_files", t.related_files);

        item.AddMember("created_at", rapidjson::Value(t.created_at.c_str(), alloc).Move(), alloc);
        item.AddMember("updated_at", rapidjson::Value(t.updated_at.c_str(), alloc).Move(), alloc);
        tasks.PushBack(item.Move(), alloc);
    }
    doc.AddMember("tasks", tasks.Move(), alloc);

    doc.AddMember("next_fact_id", data_.next_fact_id, alloc);
    doc.AddMember("next_task_id", data_.next_task_id, alloc);

    rapidjson::StringBuffer buffer;
    rapidjson::PrettyWriter<rapidjson::StringBuffer> writer(buffer);
    doc.Accept(writer);

    // Write via a .tmp file, then rename over the real file: an interrupted
    // write then leaves the previous store intact instead of a truncated JSON
    {
        std::ofstream out(tmp_path, std::ios::binary | std::ios::trunc);
        if (!out)
            return false;
        out.write(buffer.GetString(), static_cast<std::streamsize>(buffer.GetSize()));
        out.close();
        if (!out)
            return false;
    }

    ec.clear();
    fs::rename(tmp_path, final_path, ec);
    if (ec) {
        // POSIX rename already replaces the target; on Windows rename fails
        // when the destination exists, so remove it and try once more
        std::error_code rm_ec;
        fs::remove(final_path, rm_ec);
        ec.clear();
        fs::rename(tmp_path, final_path, ec);
        if (ec)
            return false;
    }

    return true;
}

std::vector<MemoryFact> ProjectMemoryDb::SearchFacts(
    const std::string &query,
    const std::vector<std::string> &tags,
    const std::string &topic) const
{
    struct Scored {
        MemoryFact fact;
        int score;
    };

    std::vector<Scored> results;

    const std::string topic_ci = LowerAsciiCopy(TrimCopy(topic));
    const std::string query_ci = LowerAsciiCopy(TrimCopy(query));

    // Tag filter: any-of (one real tag at least must be present on the fact)
    std::vector<std::string> tag_ci;
    for (const auto &t : tags) {
        const std::string trimmed = TrimCopy(t);
        if (!trimmed.empty())
            tag_ci.push_back(LowerAsciiCopy(trimmed));
    }

    for (const auto &fact : data_.facts) {
        const std::string fact_topic_ci = LowerAsciiCopy(fact.topic);

        // Topic filter: two-way substring containment, so "build config" finds
        // "Build configuration" and "build" finds any topic mentioning it
        if (!topic_ci.empty()) {
            const bool hit = fact_topic_ci.find(topic_ci) != std::string::npos ||
                             topic_ci.find(fact_topic_ci) != std::string::npos;
            if (!hit)
                continue;
        }

        if (!tag_ci.empty()) {
            bool match_tags = false;
            for (const auto &fact_tag : fact.tags) {
                const std::string ft = LowerAsciiCopy(TrimCopy(fact_tag));
                if (ft.empty())
                    continue;
                if (std::find(tag_ci.begin(), tag_ci.end(), ft) != tag_ci.end()) {
                    match_tags = true;
                    break;
                }
            }
            if (!match_tags)
                continue;
        }

        int score = 0;

        if (!query_ci.empty()) {
            const bool in_topic = fact_topic_ci.find(query_ci) != std::string::npos;
            const bool in_content =
                LowerAsciiCopy(fact.content).find(query_ci) != std::string::npos;

            bool in_meta = false;
            for (const auto &t : fact.tags) {
                if (LowerAsciiCopy(t).find(query_ci) != std::string::npos) {
                    in_meta = true;
                    break;
                }
            }
            if (!in_meta) {
                for (const auto &p : fact.related_files) {
                    if (LowerAsciiCopy(p).find(query_ci) != std::string::npos) {
                        in_meta = true;
                        break;
                    }
                }
            }

            if (!in_topic && !in_content && !in_meta)
                continue; // the query must hit something to count as a match

            if (in_topic)   score += 4;
            if (in_content) score += 2;
            if (in_meta)    score += 1;
        }

        if (!topic_ci.empty() && LowerAsciiCopy(fact.topic) == topic_ci)
            score += 3; // an exact topic match ranks first

        results.push_back({ fact, score });
    }

    // Relevance first; equal scores: the newest record wins
    std::stable_sort(results.begin(), results.end(),
        [](const Scored &a, const Scored &b) {
            if (a.score != b.score)
                return a.score > b.score;
            return a.fact.updated_at > b.fact.updated_at;
        });

    std::vector<MemoryFact> out;
    out.reserve(results.size());
    for (auto &r : results)
        out.push_back(std::move(r.fact));
    return out;
}

std::string ProjectMemoryDb::StoreFact(
    const std::string &topic,
    const std::vector<std::string> &tags,
    const std::string &content,
    const std::vector<std::string> &related_files)
{
    if (TrimCopy(content).empty())
        return {}; // nothing to remember

    MemoryFact fact;
    fact.id = "fact_" + std::to_string(data_.next_fact_id);
    fact.topic = TrimCopy(topic);
    fact.tags = tags;
    fact.content = content;
    fact.related_files = related_files;
    fact.created_at = nowIso();
    fact.updated_at = fact.created_at;

    data_.next_fact_id++;
    data_.facts.push_back(fact);
    Save();
    return fact.id;
}

bool ProjectMemoryDb::UpdateFact(
    const std::string &fact_id,
    const std::string &topic,
    const std::vector<std::string> &tags,
    const std::string &content,
    const std::vector<std::string> &related_files)
{
    for (auto &fact : data_.facts) {
        if (fact.id != fact_id)
            continue;

        fact.topic = TrimCopy(topic);
        fact.tags = tags;
        fact.content = content;
        fact.related_files = related_files;
        fact.updated_at = nowIso();
        Save();
        return true;
    }
    return false;
}

std::string ProjectMemoryDb::CreateTask(const TaskRecord &task) {
    TaskRecord copy = task;
    copy.id = "task_" + std::to_string(data_.next_task_id);
    copy.created_at = nowIso();
    copy.updated_at = copy.created_at;
    NormalizeTaskRecord(copy); // default status/priority for empty or off-spec values

    data_.next_task_id++;
    data_.tasks.push_back(copy);
    Save();
    return copy.id;
}

bool ProjectMemoryDb::UpdateTask(const std::string &task_id, const TaskUpdate &updates) {
    for (auto &task : data_.tasks) {
        if (task.id != task_id)
            continue;

        // A disengaged optional means "keep the current value"
        if (updates.title && !TrimCopy(*updates.title).empty())
            task.title = *updates.title;

        if (updates.status) {
            const std::string status = NormalizeStatus(*updates.status);
            if (status.empty())
                return false; // explicit but invalid status: change nothing
            task.status = status;
        }

        if (updates.priority) {
            const std::string priority = NormalizePriority(*updates.priority);
            if (priority.empty())
                return false;
            task.priority = priority;
        }

        if (updates.description)
            task.description = *updates.description;

        // Engaged empty list clears the field
        if (updates.blockers)
            task.blockers = *updates.blockers;

        if (updates.next_steps)
            task.next_steps = *updates.next_steps;

        if (updates.related_files)
            task.related_files = *updates.related_files;

        task.updated_at = nowIso();
        Save();
        return true;
    }
    return false;
}

bool ProjectMemoryDb::DeleteTask(const std::string &task_id) {
    const auto it = std::remove_if(data_.tasks.begin(), data_.tasks.end(),
        [&](const TaskRecord &t) { return t.id == task_id; });

    if (it == data_.tasks.end())
        return false; // nothing was removed

    data_.tasks.erase(it, data_.tasks.end());
    Save();
    return true;
}

std::vector<TaskRecord> ProjectMemoryDb::ListTasks() const {
    return data_.tasks;
}

TaskRecord ProjectMemoryDb::getTask(const std::string &task_id) const {
    for (const auto &task : data_.tasks) {
        if (task.id == task_id)
            return task;
    }
    return {}; // missing id: an empty record
}

MemoryFact ProjectMemoryDb::GetFact(const std::string &fact_id) const {
    for (const auto &fact : data_.facts) {
        if (fact.id == fact_id)
            return fact;
    }
    return {}; // missing id: an empty record
}

