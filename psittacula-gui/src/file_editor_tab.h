#ifndef GUI_FILE_EDITOR_TAB_INCLUDED_H
#define GUI_FILE_EDITOR_TAB_INCLUDED_H

#include <wx/panel.h>
#include <wx/string.h>

class wxTextCtrl;
class wxButton;
class wxStaticText;

namespace gui {

    /// A plain-text editor tab for the dialogue notebook: opens a file
    /// (rule files from the "Rules" sidebar tab are the intended use), lets
    /// the user edit it in a multiline control and save it back (Ctrl+S or
    /// the Save button), with a modified flag (*) in the tab caption and
    /// dirty-mark tracking for MainFrame's close-all-dirty confirmation.
    ///
    /// The file is re-read from disk on re-activation (MainFrame calls
    /// ReloadFromDisk() when switching editor tabs) only when unmodified -
    /// a buffer with unsaved edits is left alone, so switching tabs never
    /// pulls unsaved content out from under the user.
    ///
    /// Saving keeps the original encoding for now: files are handled as
    /// UTF-8 on write when the content holds non-ASCII wx data (the same
    /// convention DialogueTab uses for message text), and the on-disk bytes
    /// are replaced wholesale (no backup mechanism - these are user-authored
    /// rule files, not the agent's own file-tool targets).
    class FileEditorTab : public wxPanel
    {
        public:
            /// Loads 'file_path' and builds the tab UI. 'label' is the base
            /// tab caption (normally the file name).
            FileEditorTab(wxWindow *parent, const wxString &file_path);

            ~FileEditorTab() override;

            FileEditorTab(const FileEditorTab&) = delete;
            FileEditorTab& operator=(const FileEditorTab&) = delete;

            /// Caption for this tab in the notebook: the file name, plus a
            /// "*" marker while the buffer has unsaved modifications.
            wxString GetTabTitle() const;

            /// Full absolute path of the file being edited.
            const wxString& GetFilePath() const { return m_file_path; }

            /// True while the buffer differs from the file on disk (edits
            /// since the last successful save/load).
            bool IsModified() const { return m_dirty; }

            /// Writes the current buffer back to the file on disk (clears
            /// the modified state on success, reports failures with a
            /// message box). Returns false on failure. Also refreshes the
            /// tab caption.
            bool Save();

            /// Re-reads the file from disk into the buffer, discarding any
            /// unsaved modifications without asking. Skipped when the
            /// buffer is dirty (callers decide what to do first).
            void ReloadFromDiskIfClean();

        private:
            void BuildUi();

            // Reads the file into the buffer; false on failure (reported
            // through a message box by the callers that need it).
            bool LoadFile();

            void OnSaveClicked(wxCommandEvent &event);
            void OnText(wxCommandEvent &event);
            void OnKeyDown(wxKeyEvent &event);

            void SetDirty(bool dirty);

            // Pushes GetTabTitle() into the owning dialogue notebook
            // (wxAuiNotebook::SetPageText()) - same pattern as DialogueTab;
            // silently skipped if no notebook is found (defensive).
            void UpdateNotebookPageTitle();

            wxString m_file_path;

            wxTextCtrl *m_editor = nullptr;
            wxButton *m_save_button = nullptr;
            wxStaticText *m_status_label = nullptr;

            bool m_dirty = false;
            bool m_suppress_dirty_tracking = false;
    };

} // namespace gui

#endif // GUI_FILE_EDITOR_TAB_INCLUDED_H
