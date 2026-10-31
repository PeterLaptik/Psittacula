#ifndef  PROJECT_MEMORY_DB_INCLUDED_H
#define PROJECT_MEMORY_DB_INCLUDED_H

#include <string>
#include <vector>

struct MemoryFact {
    std::string id;
    std::string topic;
    std::vector<std::string> tags;
    std::string content;
    std::vector<std::string> related_files;
    std::string created_at;
    std::string updated_at;
};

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
};

class ProjectMemoryDb {
    public:
        explicit ProjectMemoryDb(const std::string &root_dir);

        bool load();
        bool save() const;

        std::vector<MemoryFact> searchFacts(
            const std::string &query,
            const std::vector<std::string> &tags,
            const std::string &topic) const;

        std::string storeFact(
            const std::string &topic,
            const std::vector<std::string> &tags,
            const std::string &content,
            const std::vector<std::string> &related_files);

        std::string createTask(const TaskRecord &task);
        bool updateTask(const std::string &task_id, const TaskRecord &updates);
        bool deleteTask(const std::string &task_id);

        std::vector<TaskRecord> listTasks() const;
        TaskRecord getTask(const std::string &task_id) const;

    private:
        std::string file_path_;
        ProjectMemoryStoreData data_;
};

#endif // PROJECT_MEMORY_DB_INCLUDED_H
