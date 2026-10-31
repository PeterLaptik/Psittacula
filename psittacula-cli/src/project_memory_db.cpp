#include "project_memory_db.h"
#include <filesystem>
#include <fstream>
#include <sstream>
#include <chrono>
#include <iomanip>
#include <algorithm>

namespace fs = std::filesystem;

// Tiny helper for ISO timestamps.
static std::string nowIso() {
    auto now = std::chrono::system_clock::now();
    auto t = std::chrono::system_clock::to_time_t(now);
    std::tm tm{};
#if defined(_MSC_VER)
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    std::ostringstream oss;
    oss << std::put_time(&tm, "%Y-%m-%dT%H:%M:%SZ");
    return oss.str();
}

ProjectMemoryDb::ProjectMemoryDb(const std::string &root_dir) {
    fs::path p(root_dir);
    p /= ".psittacula";
    p /= "project_memory.json";
    file_path_ = p.string();
}

bool ProjectMemoryDb::load() {
    std::ifstream in(file_path_);
    if (!in) {
        return true; // file doesn't exist yet
    }

    // Minimal JSON parse placeholder:
    // in real code, use RapidJSON or nlohmann::json
    // Example:
    // Document doc; ParseStream(...)
    // read facts[] and tasks[]
    // For minimal sketch, assume this is implemented elsewhere.
    return true;
}

bool ProjectMemoryDb::save() const {
    fs::create_directories(fs::path(file_path_).parent_path());

    std::ofstream out(file_path_);
    if (!out) return false;

    // Minimal JSON write placeholder:
    // serialize facts[] and tasks[] using RapidJSON/nlohmann::json
    return true;
}

std::vector<MemoryFact> ProjectMemoryDb::searchFacts(
    const std::string &query,
    const std::vector<std::string> &tags,
    const std::string &topic) const
{
    std::vector<MemoryFact> results;
    for (const auto &fact : data_.facts) {
        bool match_topic = topic.empty() || fact.topic == topic;
        bool match_tags = tags.empty();
        if (!match_tags) {
            for (const auto &tag : tags) {
                auto it = std::find(fact.tags.begin(), fact.tags.end(), tag);
                if (it != fact.tags.end()) {
                    match_tags = true;
                    break;
                }
            }
        }

        bool match_query = query.empty();
        if (!match_query) {
            std::string text = fact.content;
            for (const auto &f : fact.related_files) text += " " + f;
            match_query = (text.find(query) != std::string::npos);
        }

        if (match_topic && match_tags && match_query) {
            results.push_back(fact);
        }
    }
    return results;
}

std::string ProjectMemoryDb::storeFact(
    const std::string &topic,
    const std::vector<std::string> &tags,
    const std::string &content,
    const std::vector<std::string> &related_files)
{
    MemoryFact fact;
    fact.id = "fact_" + std::to_string(data_.facts.size() + 1);
    fact.topic = topic;
    fact.tags = tags;
    fact.content = content;
    fact.related_files = related_files;
    fact.created_at = nowIso();
    fact.updated_at = fact.created_at;

    data_.facts.push_back(fact);
    save();
    return fact.id;
}

std::string ProjectMemoryDb::createTask(const TaskRecord &task) {
    TaskRecord copy = task;
    copy.id = "task_" + std::to_string(data_.tasks.size() + 1);
    copy.created_at = nowIso();
    copy.updated_at = copy.created_at;
    data_.tasks.push_back(copy);
    save();
    return copy.id;
}

bool ProjectMemoryDb::updateTask(const std::string &task_id, const TaskRecord &updates) {
    for (auto &task : data_.tasks) {
        if (task.id == task_id) {
            if (!updates.title.empty()) task.title = updates.title;
            if (!updates.status.empty()) task.status = updates.status;
            if (!updates.priority.empty()) task.priority = updates.priority;
            if (!updates.description.empty()) task.description = updates.description;
            if (!updates.blockers.empty()) task.blockers = updates.blockers;
            if (!updates.next_steps.empty()) task.next_steps = updates.next_steps;
            if (!updates.related_files.empty()) task.related_files = updates.related_files;
            task.updated_at = nowIso();
            save();
            return true;
        }
    }
    return false;
}

bool ProjectMemoryDb::deleteTask(const std::string &task_id) {
    auto it = std::remove_if(data_.tasks.begin(), data_.tasks.end(),
        [&](const TaskRecord &t) { return t.id == task_id; });
    if (it == data_.tasks.end()) return false;
    data_.tasks.erase(it, data_.tasks.end());
    save();
    return true;
}

std::vector<TaskRecord> ProjectMemoryDb::listTasks() const {
    return data_.tasks;
}

TaskRecord ProjectMemoryDb::getTask(const std::string &task_id) const {
    for (const auto &task : data_.tasks) {
        if (task.id == task_id) return task;
    }
    return {};
}