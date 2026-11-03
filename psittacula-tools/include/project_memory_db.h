#ifndef PROJECT_MEMORY_DB_INCLUDED_H
#define PROJECT_MEMORY_DB_INCLUDED_H

#include <optional>
#include <string>
#include <vector>

/// One remembered fact ("project memory entry"):
/// a rule, a decision, an answer worth keeping for future sessions.
struct MemoryFact {
    std::string id;
    std::string topic;
    std::vector<std::string> tags;
    std::string content;
    std::vector<std::string> related_files;
    std::string created_at;
    std::string updated_at;
};

/// One task of the project task notebook.
/// Canonical statuses: "todo" | "in_progress" | "blocked" | "done";
/// canonical priorities: "low" | "medium" | "high".
struct TaskRecord {
    std::string id;
    std::string title;
    std::string status;
    std::string priority;
    std::string description;
    std::vector<std::string> blockers;
    std::vector<std::string> next_steps;
    std::vector<std::string> related_files;
    std::string created_at;
    std::string updated_at;
};

struct ProjectMemoryStoreData {
    std::vector<MemoryFact> facts;
    std::vector<TaskRecord> tasks;

    // Monotonic id counters, persisted next to the records: ids are never
    // reused after deletions (a "size() + 1" based scheme collides once one
    // record is removed and a new one is created).
    unsigned long long next_fact_id = 1;
    unsigned long long next_task_id = 1;
};

/// Partial task update: a disengaged optional means "keep the current
/// value", an engaged one overwrites (an engaged empty list clears the
/// field). TaskRecord itself is only used for full records.
struct TaskUpdate {
    std::optional<std::string> title;
    std::optional<std::string> status;
    std::optional<std::string> priority;
    std::optional<std::string> description;
    std::optional<std::vector<std::string>> blockers;
    std::optional<std::vector<std::string>> next_steps;
    std::optional<std::vector<std::string>> related_files;
};

/// JSON-backed store of project memory facts and tasks.
/// The file lives at <project_root>/.psittacula/project_memory.json.
///
/// Lifecycle model: instances are cheap (a path + in-memory copy), and the
/// caller is expected to Load() right before an operation, mutate, and let
/// the mutation Save() internally. The file on disk is the source of truth,
/// so records survive between agent sessions and tool instances.
class ProjectMemoryDb {
    public:
        explicit ProjectMemoryDb(const std::string &root_dir);

        /// Reads the store file into the in-memory copy.
        /// Returns true when the data is valid; a missing file counts as a
        /// valid (empty) store, broken JSON is reported and returns false.
        bool Load();
        /// Writes the in-memory copy back to the file (atomic-ish: via
        /// a .tmp file that is renamed over the old file).
        bool Save() const;

        /// Finds facts: empty query/tags/topic mean "no filter".
        /// Matching is ASCII-case-insensitive; the query is a substring
        /// matched against topic, content, tags and related file paths;
        /// the tag filter is any-of; the topic filter is a substring of the
        /// topic (two-way containment, equality ranks best).
        /// Results are sorted by relevance, newest first as a tie-break.
        std::vector<MemoryFact> SearchFacts(
            const std::string &query,
            const std::vector<std::string> &tags,
            const std::string &topic) const;

        /// Appends one fact; returns the new id ("fact_N") or an empty
        /// string when the content is empty.
        std::string StoreFact(
            const std::string &topic,
            const std::vector<std::string> &tags,
            const std::string &content,
            const std::vector<std::string> &related_files);

        /// Rewrites an existing fact in place (id, created_at are kept;
        /// updated_at is refreshed). Returns false when the id is unknown.
        bool UpdateFact(
            const std::string &fact_id,
            const std::string &topic,
            const std::vector<std::string> &tags,
            const std::string &content,
            const std::vector<std::string> &related_files);

        /// Appends one task; returns the new id ("task_N"). Missing
        /// status/priority are defaulted to "todo" and "medium".
        std::string CreateTask(const TaskRecord &task);
        /// Applies the engaged fields of 'updates' onto the record
        /// (disengaged = keep); refreshes updated_at and saves.
        /// Returns false when the id is unknown or an explicit status /
        /// priority change is invalid.
        bool UpdateTask(const std::string &task_id, const TaskUpdate &updates);
        bool DeleteTask(const std::string &task_id);

        std::vector<TaskRecord> ListTasks() const;
        /// Missing id yields a default empty record.
        TaskRecord getTask(const std::string &task_id) const;
        /// Symmetric lookup for facts (tests and tool responses).
        /// Missing id yields a default empty record.
        MemoryFact GetFact(const std::string &fact_id) const;

        /// Full path of the backing JSON file (tools also snapshot this file
        /// around mutations for undo/redo).
        const std::string &FilePath() const { return file_path_; }

    private:
        std::string file_path_;
        ProjectMemoryStoreData data_;
};

#endif // PROJECT_MEMORY_DB_INCLUDED_H
