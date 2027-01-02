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
    ///  - left pane:  a tab widget (wxNotebook) with four directory trees,
    ///                each one strictly rooted at its own Psittacula directory
    ///                (ProjectTreeCtrl - no outer / parent directories are
    ///                shown or reachable):
    ///                  - "Project"  - the project (sandbox) directory
    ///                  - "Models"   - the workdir's models directory;
    ///                                 right-clicking a model connection
    ///                                 file offers a "Set model" context
    ///                                 menu entry that connects it to the
    ///                                 currently active dialogue tab
    ///                  - "Rules"    - the workdir's settings (agent rules) directory
    ///                  - "Skills"   - the workdir's skills directory;
    ///                                 right-clicking a skill manifest offers
    ///                                 a "Load skill" context menu entry that
    ///                                 adds a 'Load skill <name>' line to the
    ///                                 currently active dialogue tab's input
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
            void LoadFrameIcon();
            wxWindow* CreateSidebar();

            void OnClose(wxCloseEvent &event);
            void OnExit(wxCommandEvent &event);
            void OnNewDialogue(wxCommandEvent &event);
            void OnAbout(wxCommandEvent &event);

            // Shared implementation of the zoom actions: adjusts the
            // persisted delta, pushes the new size into every open
            // dialogue tab and reports the result in the status bar
            void ChangeDialogueZoom(int delta_change);
            void OnZoomIn(wxCommandEvent &event);
            void OnZoomOut(wxCommandEvent &event);
            void OnZoomReset(wxCommandEvent &event);
            void OnShowWelcome(wxCommandEvent &event);
            void OnTreeSelectionChanged(wxTreeEvent &event);

            // Rules tree: double-click on a rule file opens it in a
            // separate editor tab in the dialogue notebook (where it can
            // be edited and saved, see FileEditorTab). The Skills tree
            // behaves the same way for skill manifests.
            void OnRulesTreeDoubleClicked(wxTreeEvent &event);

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

            // Rules tree root context menu / Model menu: "Create rule"
            // opens a small form (file name, ".txt" added automatically,
            // open-in-editor checkbox) and writes a new empty rule file
            // into the workdir's settings directory - the GUI counterpart
            // of hand-creating a /rules candidate.
            void OnCreateRule(wxCommandEvent &event);

            // Skills tree: right-click context menu offering "Load skill",
            // which adds a 'Load skill <name>' line into the active dialogue
            // tab's message input (for the user to review and send, mirroring
            // the Project tree's "Read" entry) - the model picks the skill up
            // through its load_skill tool at its discretion.
            void OnSkillsTreeContextMenu(wxTreeEvent &event);
            void OnLoadSkill(wxCommandEvent &event);
            // Path of the skill manifest last right-clicked in the Skills
            // tree (set by OnSkillsTreeContextMenu(), consumed by OnLoadSkill()).
            wxString m_context_menu_skill_path;

            // Project tree: right-click on the tree's root (the project
            // folder itself) opens a context menu offering to pick a new
            // project (sandbox) directory.
            void OnProjectTreeContextMenu(wxTreeEvent &event);
            // Shows a directory picker and re-roots the Project tree (and
            // re-points WorkingDir's sandbox, so the agent's file tools follow)
            // at the chosen directory.
            void OnChooseProjectDir(wxCommandEvent &event);
            void OnRescanProjectDir(wxCommandEvent &event);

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

            // Window menu: one of its per-tab entries was selected - select
            // the matching notebook page (the entry id encodes the page
            // index, see RebuildWindowMenu() / ID_WindowTabBase).
            void OnWindowMenuTab(wxCommandEvent &event);

            // Window menu: "Close tab" - closes the active dialogue/editor
            // page; an editor tab with unsaved edits is offered to be saved
            // first (Yes / No-discard / Cancel).
            void OnCloseTab(wxCommandEvent &event);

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

            // Returns the editor tab currently editing the given file, or
            // nullptr if there is none (used to re-activate an already
            // open editor instead of opening a second one).
            class FileEditorTab* FindEditorTab(const wxString &file_path) const;

            // Opens (or re-activates) an editor tab for the given file.
            void OpenEditorTab(const wxString &file_path);

            // Iterates all editor tabs: refreshes an unmodified one from
            // disk (its file may have changed elsewhere).
            void RefreshEditorTabsFromDisk();

            // Shared close flow for both close affordances (Window menu's
            // "Close tab" - OnCloseTab() - and wxAUI's own tab "x" -
            // OnDialogueTabClosing()): saves a dirty editor on request,
            // removes the page (deferred-destroyed), re-selects a neighbor
            // and rebuilds the Window menu. False only when the user
            // aborted (or a save failed) and the page stays.
            bool CloseTabByIndex(int index);

            // wxAUI's own per-tab close ("x") handler: always runs the
            // shared CloseTabByIndex() flow and vetoes, so wxAUI's default
            // immediate page removal never happens behind our back.
            void OnDialogueTabClosing(wxAuiNotebookEvent &event);

            // True when at least one open editor tab has unsaved edits.
            bool HasDirtyEditorTabs() const;

            // Window menu: rebuilt whenever a dialogue/editor tab opens or
            // closes - one entry per open tab ("1 Dialogue 2",
            // "2 default.txt *" - the same caption the tab itself shows),
            // activating the tab it lists. Entries carry page indexes as
            // ids (base ID_WindowTabBase).
            void RebuildWindowMenu();

            // Saves all dirty editor tabs (no prompt each); false when at
            // least one save failed (e.g. denied file access).
            bool SaveAllDirtyEditorTabs();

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
            ProjectTreeCtrl *m_skills_tree = nullptr;

            wxAuiNotebook *m_dialogue_notebook = nullptr;

            wxAuiToolBar *m_tool_bar = nullptr;

            int m_dialogue_counter = 0;

            // Guard for the "save unsaved editor tabs?" prompt in OnClose():
            // true once the user has already answered it for this close
            // attempt, so the question is not re-raised by a nested close.
            bool m_closing_confirmed = false;

            // True from MainFrame::OnClose() (before the AUI panes are
            // destroyed) until the end of teardown. wxAUI's UnInit()
            // synchronously deletes the pane windows en route, which fires
            // spurious page-changed events and tab-destruction callbacks;
            // handlers seeing this flag must not touch the sidebar trees
            // or the notebook (their pointers are dropped right after
            // UnInit(), so the regular null guards stop them too).
            bool m_shutting_down = false;

            // Extra menu ids for the Window menu's per-tab entries (the
            // entry with id = base + page index activates that page).
            static const int ID_WindowTabBase = wxID_HIGHEST + 1000;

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
        ID_RescanProjectDir,
        ID_ReadFile,
        ID_CreateModel,
        ID_CloseTab,
        ID_CreateRule,
        ID_LoadSkill,
        ID_ZoomIn,
        ID_ZoomOut,
        ID_ZoomReset,
        ID_ShowWelcome
    };

} // namespace gui

#endif // GUI_MAIN_FRAME_INCLUDED_H
