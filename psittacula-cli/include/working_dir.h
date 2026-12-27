#ifndef WORKING_DIR_INCLUDED_H
#define WORKING_DIR_INCLUDED_H

#include "format_util.h"
#include <string>
#include <vector>
#include <map>

struct ProjectFile
{
    ProjectFile(const std::string &file_name, const std::string &file_path)
        : path(file_path), name(file_name)
    { }

    std::string path;
    std::string name;
};

/// A singleton keeping working dir paths
class WorkingDir
{
    public:
        static WorkingDir &GetInstance();

        WorkingDir(const WorkingDir &) = delete;
        WorkingDir &operator=(const WorkingDir &) = delete;

        void SetWorkDir(const std::string &path);

        void SetProjectDir(const std::string &path);

        void UpdateModels();

        const std::vector<std::string> &GetModelsList() const;

        void UpdateSkills();

        const std::map<std::string, std::string> &GetSkillsList() const;
        std::string GetWorkDir() const;

        std::string GetProjectDir() const;

        std::string GetModelsDir() const;

        std::string GetSettingsDir() const;

        std::string GetSkillsDir() const;

        std::string GetLogsDir() const;

        const std::vector<ProjectFile>& GetProjectFilesList() const;

        bool IsInWorkDir(const std::string &path) const;

    private:
        WorkingDir() = default;
        ~WorkingDir() = default;

        void CreateWorkingDirs();
        void FindModels();
        void FindSkills();

        Formatter m_fmt;
        std::string m_workdir;      // Settings for model connections, etc
        std::string m_project_dir;  // Project: files and directories can be modified via file tools
        std::vector<std::string> models_list;
        std::map<std::string, std::string> m_skills; // Skills: name -> description

        std::vector<ProjectFile> m_projects_files;
};

#endif // WORKING_DIR_INCLUDED_H