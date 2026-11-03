#include "test_framework.h"
#include "project_memory_db.h"
#include "tool_project_task_manage.h"
#include "tool_project_memory_search.h"

#include <rapidjson/document.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

// Root directory of the per-test sandboxes (test_memory_db_*). Set by
// tests/CMakeLists.txt to <repo>/tests/sandboxes, so a test run never
// litters the launch CWD and the stores stay next to the test sources
// (the directory is git-ignored). The fallback keeps out-of-CMake
// compilations working (sandboxes next to the CWD).
#ifndef PS_TEST_SANDBOX_ROOT
#define PS_TEST_SANDBOX_ROOT "."
#endif

namespace {

    /// A fresh sandbox directory per test: tests never share a store file.
    /// Sandboxes live under PS_TEST_SANDBOX_ROOT (tests/sandboxes in the
    /// source tree), not in the CWD the test binary happens to be run from.
    std::string MakeSandbox(const char *name)
    {
        const std::filesystem::path root(PS_TEST_SANDBOX_ROOT);
        std::filesystem::create_directories(root);

        const std::filesystem::path dir = root / (std::string("test_memory_db_") + name);
        std::filesystem::remove_all(dir);
        std::filesystem::create_directories(dir);
        return dir.generic_string();
    }

    bool FileContains(const std::string &path, const std::string &needle)
    {
        std::ifstream in(path, std::ios::binary);
        if (!in)
            return false;
        const std::string body((std::istreambuf_iterator<char>(in)),
                               std::istreambuf_iterator<char>());
        return body.find(needle) != std::string::npos;
    }

    /// A minimal valid task for the tests: CreateTask normalizes the rest
    TaskRecord TaskDefaults()
    {
        TaskRecord t;
        t.title = "test task";
        return t;
    }

} // namespace

// ============================ ProjectMemoryDb ============================

PS_TEST(memory_db_missing_file_is_empty_store)
{
    const std::string dir = MakeSandbox("missing");
    ProjectMemoryDb db(dir);

    PS_CHECK(db.Load());
    PS_CHECK(db.ListTasks().empty());
    PS_CHECK(db.SearchFacts("", {}, "").empty());

    // The first store in a project without the .psittacula dir must create it
    const std::string fact_id = db.StoreFact("build", {"cmake"}, "vcpkg is used", {"/CMakeLists.txt"});
    PS_CHECK(fact_id == "fact_1");
    PS_CHECK(FileContains(dir + "/.psittacula/project_memory.json", "vcpkg is used"));
}

PS_TEST(memory_db_ids_do_not_reuse_after_delete)
{
    const std::string dir = MakeSandbox("ids");
    ProjectMemoryDb db(dir);
    PS_CHECK(db.Load());

    const std::string t1 = db.CreateTask(TaskDefaults());
    PS_CHECK(t1 == "task_1");
    PS_CHECK(db.DeleteTask(t1));

    // The naive "size()+1" scheme would produce a colliding "task_1" here
    const std::string t2 = db.CreateTask(TaskDefaults());
    PS_CHECK(t2 == "task_2");
}

PS_TEST(memory_db_counter_survives_reload)
{
    const std::string dir = MakeSandbox("counter");
    const std::string file = dir + "/.psittacula/project_memory.json";

    {
        ProjectMemoryDb db(dir);
        PS_CHECK(db.Load());
        PS_CHECK(db.CreateTask(TaskDefaults()) == "task_1");
        PS_CHECK(db.CreateTask(TaskDefaults()) == "task_2");
    }

    {
        ProjectMemoryDb db(dir); // a fresh instance == a new session
        PS_CHECK(db.Load());
        PS_CHECK(db.CreateTask(TaskDefaults()) == "task_3");
    }
}

PS_TEST(memory_db_store_and_search_roundtrip)
{
    const std::string dir = MakeSandbox("search");
    ProjectMemoryDb db(dir);
    PS_CHECK(db.Load());

    db.StoreFact("build configuration", {"build", "cmake"},
                 "The project is configured with vcpkg toolchain at D:/CPP-repository/tools/vcpkg.",
                 {"CMakeLists.txt", "cmake/modules/FsUtils.cmake"});
    db.StoreFact("code style", {"style"},
                 "Tabs are used in CMake scripts, spaces in C++ sources.",
                 {});

    auto hits = db.SearchFacts("vcpkg", {}, "");
    PS_CHECK(hits.size() == 1);
    PS_CHECK(hits.front().topic == "build configuration");

    hits = db.SearchFacts("", {"style"}, "");
    PS_CHECK(hits.size() == 1);
    PS_CHECK(hits.front().topic == "code style");

    hits = db.SearchFacts("", {}, "build");
    PS_CHECK(hits.size() == 1);

    // A query that hits nothing yields an empty result
    PS_CHECK(db.SearchFacts("quantum-entanglement", {}, "").empty());

    // Search over related file paths
    hits = db.SearchFacts("fsutils", {}, "");
    PS_CHECK(hits.size() == 1);
}

PS_TEST(memory_db_search_is_case_insensitive)
{
    const std::string dir = MakeSandbox("case");
    ProjectMemoryDb db(dir);
    PS_CHECK(db.Load());

    db.StoreFact("Windows Paths", {}, "Paths are normalized with WEAKLY_CANONICAL", {});

    auto hits = db.SearchFacts("weakly_canonical", {}, "");
    PS_CHECK(hits.size() == 1);

    hits = db.SearchFacts("WINDOWS PATHS", {}, "windows paths");
    PS_CHECK(hits.size() == 1);
}

PS_TEST(memory_db_update_fact_keeps_id_and_timestamp)
{
    const std::string dir = MakeSandbox("update_fact");
    ProjectMemoryDb db(dir);
    PS_CHECK(db.Load());

    const std::string id = db.StoreFact("compiler", {"msvc"}, "MSVC 2022", {});
    PS_CHECK(!id.empty());

    const std::string created = db.GetFact(id).created_at;
    PS_CHECK(db.UpdateFact(id, "compiler", {"msvc", "toolchain"}, "MSVC 2022, /W4 warnings", {}));

    const auto fact = db.GetFact(id);
    PS_CHECK(fact.tags.size() == 2);
    PS_CHECK(fact.content.find("/W4") != std::string::npos);
    PS_CHECK(fact.created_at == created);
}

PS_TEST(memory_db_task_lifecycle)
{
    const std::string dir = MakeSandbox("tasks");
    ProjectMemoryDb db(dir);
    PS_CHECK(db.Load());

    TaskRecord task = TaskDefaults();
    task.title = "Implement memory tools";
    task.status = "in progress";      // alias, must normalize to in_progress
    task.priority = "critical";       // alias, must normalize to high
    task.description = "Tool part";
    task.blockers = {"waiting for specs"};
    task.next_steps = {"write tests", "run build"};
    task.related_files = {"/src/tool.cpp"};

    const std::string id = db.CreateTask(task);
    PS_CHECK(id == "task_1");

    TaskRecord stored = db.getTask(id);
    PS_CHECK(stored.status == "in_progress");
    PS_CHECK(stored.priority == "high");
    PS_CHECK(stored.blockers.size() == 1);
    PS_CHECK(stored.next_steps.size() == 2);

    // Update with keep-semantics: disengaged fields stay
    TaskUpdate upd;
    upd.status = "done";
    upd.next_steps = std::vector<std::string>{}; // engaged empty clears the list
    PS_CHECK(db.UpdateTask(id, upd));

    stored = db.getTask(id);
    PS_CHECK(stored.status == "done");
    PS_CHECK(stored.priority == "high"); // unchanged
    PS_CHECK(stored.blockers.size() == 1); // unchanged
    PS_CHECK(stored.next_steps.empty());   // replaced by the empty list

    // Unknown ids
    PS_CHECK(!db.UpdateTask("task_404", upd));
    PS_CHECK(!db.DeleteTask("task_404"));

    PS_CHECK(db.DeleteTask(id));
    PS_CHECK(db.getTask(id).id.empty());
}

PS_TEST(memory_db_invalid_status_is_rejected_on_update_but_defaulted_on_create)
{
    const std::string dir = MakeSandbox("invalid_status");
    ProjectMemoryDb db(dir);
    PS_CHECK(db.Load());

    const std::string id = db.CreateTask(TaskDefaults());
    PS_CHECK(db.getTask(id).status == "todo");

    TaskUpdate upd;
    upd.status = "flying";
    PS_CHECK(!db.UpdateTask(id, upd)); // explicit invalid change is refused
    PS_CHECK(db.getTask(id).status == "todo");

    // A misspelled status in create falls back to the default
    TaskRecord created = TaskDefaults();
    created.status = "blocked already";
    created.priority = "mega urgent";
    const std::string id2 = db.CreateTask(created);
    PS_CHECK(db.getTask(id2).status == "todo");
    PS_CHECK(db.getTask(id2).priority == "medium");
}

PS_TEST(memory_db_broken_json_is_reported)
{
    const std::string dir = MakeSandbox("broken");
    std::filesystem::create_directories(dir + "/.psittacula");

    const std::string file = dir + "/.psittacula/project_memory.json";
    std::ofstream out(file, std::ios::binary);
    out << "{ this is not json";
    out.close();

    ProjectMemoryDb db(dir);
    PS_CHECK(!db.Load()); // the failure is reported, not swallowed
    PS_CHECK(db.ListTasks().empty());

    // And the next save overwrites the broken file with a valid store
    PS_CHECK(db.CreateTask(TaskDefaults()) == "task_1");
    PS_CHECK(FileContains(file, "task_1"));
}

PS_TEST(memory_db_timestamps_are_utc_iso)
{
    const std::string dir = MakeSandbox("ts");
    ProjectMemoryDb db(dir);
    PS_CHECK(db.Load());

    const std::string id = db.StoreFact("t", {}, "c", {});
    const std::string ts = db.GetFact(id).created_at;

    // 2025-11-24T18:40:03Z
    PS_CHECK(ts.size() == 20);
    PS_CHECK(ts[4] == '-' && ts[7] == '-');
    PS_CHECK(ts[10] == 'T' && ts[13] == ':');
    PS_CHECK(ts.back() == 'Z'); // UTC marker
}

// ========================== Tool-level pieces ===========================

PS_TEST(memory_tool_list_parsing_json_csv_and_dash)
{
    ToolProjectMemorySearch tool;

    // A JSON array string (as ChunkCompletionProcessor passes it through)
    auto list = tool.ParseStringListForTests("[\"a\",\"b, c\",\"d\"]");
    PS_CHECK(list.size() == 3);
    PS_CHECK(list[0] == "a" && list[1] == "b, c" && list[2] == "d");

    // Plain CSV
    list = tool.ParseStringListForTests("x, y ,z");
    PS_CHECK(list.size() == 3);
    PS_CHECK(list[0] == "x" && list[1] == "y" && list[2] == "z");

    // Quoted CSV with an embedded comma
    list = tool.ParseStringListForTests("\"a,b\",c");
    PS_CHECK(list.size() == 2);
    PS_CHECK(list[0] == "a,b" && list[1] == "c");

    // Empty and single values
    PS_CHECK(tool.ParseStringListForTests("").empty());
    list = tool.ParseStringListForTests("solo");
    PS_CHECK(list.size() == 1 && list[0] == "solo");
}

PS_TEST(memory_tool_task_json_serialization)
{
    ToolProjectTaskManage tool;

    TaskRecord t;
    t.id = "task_7";
    t.title = "Fix \"quotes\" and \\backslashes";
    t.status = "todo";
    t.priority = "high";
    t.description = "Multi\nline\tdescription";
    t.blockers = {"API \"rate limit\""};
    t.next_steps = {};
    t.related_files = {"C:/tmp/x.cpp"};

    const std::string json = tool.SerializeTaskJsonForTests(t, true);

    // Escaping sanity: inner quotes must be escaped, newlines must not
    // break the JSON structure
    PS_CHECK(json.find("\\\"quotes\\\"") != std::string::npos);
    PS_CHECK(json.find("\\\\backslashes") != std::string::npos);
    PS_CHECK(json.find("Multi\\nline") != std::string::npos);
    PS_CHECK(json.find("\\\"rate limit\\\"") != std::string::npos);
    PS_CHECK(json.find("\"id\":\"task_7\"") != std::string::npos);

    // And it must parse back as valid JSON with RapidJSON
    rapidjson::Document doc;
    PS_CHECK(!doc.Parse(json.c_str()).HasParseError());
    PS_CHECK(doc.HasMember("title") && doc["title"].IsString());
    PS_CHECK(std::string(doc["title"].GetString()) == t.title);

    // Without the description (list mode), the field is not emitted
    const std::string short_json = tool.SerializeTaskJsonForTests(t, false);
    rapidjson::Document doc2;
    PS_CHECK(!doc2.Parse(short_json.c_str()).HasParseError());
    PS_CHECK(!doc2.HasMember("description"));
}
