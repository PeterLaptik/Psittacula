#ifndef GUI_MAIN_FRAME_INCLUDED_H
#define GUI_MAIN_FRAME_INCLUDED_H

#include <wx/frame.h>
#include <wx/aui/aui.h>
#include <wx/aui/auibook.h>
#include <wx/aui/auibar.h>
#include <wx/notebook.h>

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
        ID_OpenDialogue,
        ID_SaveDialogue,
        ID_ExportDialogue,
        ID_ToggleReasoning
    };

} // namespace gui

#endif // GUI_MAIN_FRAME_INCLUDED_H
