#ifndef GUI_MAIN_FRAME_INCLUDED_H
#define GUI_MAIN_FRAME_INCLUDED_H

#include <wx/frame.h>
#include <wx/aui/aui.h>
#include <wx/aui/auibook.h>
#include <wx/aui/auibar.h>
#include <wx/notebook.h>

#include <string>

#include "project_tree_ctrl.h"

namespace gui {

    /// Main application window.
    /// Layout (wxAUI):
    ///  - left pane:  a tab widget (wxNotebook) with three directory trees,
    ///                each one strictly rooted at its own Psittacula directory
    ///                (ProjectTreeCtrl - no outer / parent directories are
    ///                shown or reachable):
    ///                  - "Project"  - the project (sandbox) directory
    ///                  - "Models"   - the workdir's models directory;
    ///                                 right-clicking a model connection
    ///                                 file offers a "Set model" context
    ///                                 menu entry that connects it to the
    ///                                 currently active dialogue tab
    ///                  - "Settings" - the workdir's settings (agent rules) directory
    ///  - right pane: tab widget for dialogues with AI (wxAuiNotebook), each
    ///                tab a DialogueTab - an interactive AiClient-backed
    ///                console::TextReceiver (see dialogue_tab.h)
    class MainFrame : public wxFrame
    {
        public:
            explicit MainFrame(const wxString &title);

            ~MainFrame() override;

        private:
            void CreateMenuBar();
            void CreateToolBar();
            void CreateLayout();
            wxWindow* CreateSidebar();

            void OnClose(wxCloseEvent &event);
            void OnExit(wxCommandEvent &event);
            void OnNewDialogue(wxCommandEvent &event);
            void OnAbout(wxCommandEvent &event);
            void OnTreeSelectionChanged(wxTreeEvent &event);

            // Models tree: right-click context menu offering "Set model",
            // which connects the currently active dialogue tab's AiClient
            // to the clicked model connection file.
            void OnModelsTreeContextMenu(wxTreeEvent &event);
            void OnSetModel(wxCommandEvent &event);

            // Rules tree: right-click context menu offering "Set rule",
            // which applies the clicked rule file as the active dialogue
            // tab's agent rules / system prompt (the TUI's /rules command).
            void OnRulesTreeContextMenu(wxTreeEvent &event);
            void OnSetRule(wxCommandEvent &event);

            // Project tree: right-click on the tree's root (the project
            // folder itself) opens a context menu offering to pick a new
            // project (sandbox) directory.
            void OnProjectTreeContextMenu(wxTreeEvent &event);
            // Shows a directory picker and re-roots the Project tree (and
            // re-points WorkingDir's sandbox, so the agent's file tools follow)
            // at the chosen directory.
            void OnChooseProjectDir(wxCommandEvent &event);

            // Project tree: right-click a *file* offers a "Read" entry, which
            // adds a "Read <path>" line into the active dialogue tab's input
            // (for the user to review and send).
            void OnProjectTreeFileContextMenu(wxTreeEvent &event);
            void OnReadFile(wxCommandEvent &event);
            // Path of the Project-tree file right-clicked last (set by
            // OnProjectTreeFileContextMenu(), consumed by OnReadFile()).
            wxString m_context_menu_file_path;

            // Model menu: "Create..." opens a small form mirroring the TUI's
            // "/model create" flow and writes a new model connection file
            // into the workdir's models directory.
            void OnCreateModel(wxCommandEvent &event);

            // Toolbar handlers: all act on the currently active (selected)
            // dialogue tab - see GetActiveDialogueTab().
            void OnOpenDialogue(wxCommandEvent &event);
            void OnSaveDialogue(wxCommandEvent &event);
            void OnExportDialogue(wxCommandEvent &event);
            void OnToggleReasoning(wxCommandEvent &event);
            // Keeps the "Show reasoning" tool's checked state in sync with
            // the newly-activated tab (each DialogueTab tracks its own
            // visibility flag independently).
            void OnDialogueTabChanged(wxAuiNotebookEvent &event);

            // Returns the DialogueTab in the currently selected dialogue
            // tab, or nullptr if there is none (e.g. no tabs open).
            class DialogueTab* GetActiveDialogueTab() const;

            // Re-badges the sidebar trees so they reflect the active
            // dialogue tab: the Models tree badges its active connection
            // file (only), the Rules tree badges the rule file whose
            // content matches the tab's current agent rules. Attached to
            // every tab's state-changed callback; skipped while that tab
            // has a query running (mid-stream rules readings vary).
            void RefreshTreeMarks();

            // Path of the rule file last right-clicked in the Rules tree
            // (set by OnRulesTreeContextMenu(), consumed by OnSetRule()).
            wxString m_context_menu_rule_path;

            // Cache of the agent-rules (system message) text the Rules tree
            // was last badged against, so equal-content re-badges (e.g. two
            // consecutive tab activations of tabs with identical rules) skip
            // the file reads entirely.
            std::string m_last_rules_cache;

            // Path of the model file last right-clicked in the Models tree
            // (set by OnModelsTreeContextMenu(), consumed by OnSetModel()).
            wxString m_context_menu_model_path;

            wxAuiManager m_aui_manager;

            wxNotebook *m_sidebar_notebook = nullptr;
            ProjectTreeCtrl *m_project_tree = nullptr;
            ProjectTreeCtrl *m_models_tree = nullptr;
            ProjectTreeCtrl *m_settings_tree = nullptr;

            wxAuiNotebook *m_dialogue_notebook = nullptr;

            wxAuiToolBar *m_tool_bar = nullptr;

            int m_dialogue_counter = 0;

            wxDECLARE_EVENT_TABLE();
    };

    // Simple menu / control identifiers
    enum
    {
        ID_NewDialogue = wxID_HIGHEST + 1,
        ID_SetModel,
        ID_SetRule,
        ID_OpenDialogue,
        ID_SaveDialogue,
        ID_ExportDialogue,
        ID_ToggleReasoning,
        ID_ChooseProjectDir,
        ID_ReadFile,
        ID_CreateModel
    };

} // namespace gui

#endif // GUI_MAIN_FRAME_INCLUDED_H
