#include "file_editor_tab.h"

#include <wx/textctrl.h>
#include <wx/button.h>
#include <wx/stattext.h>
#include <wx/sizer.h>
#include <wx/msgdlg.h>
#include <wx/ffile.h>
#include <wx/aui/auibook.h>
#include <wx/filename.h>

namespace gui {

FileEditorTab::FileEditorTab(wxWindow *parent, const wxString &file_path)
    : wxPanel(parent, wxID_ANY),
      m_file_path(file_path)
{
    BuildUi();
    LoadFile();
}

FileEditorTab::~FileEditorTab() = default;

void FileEditorTab::BuildUi()
{
    wxBoxSizer *sizer = new wxBoxSizer(wxVERTICAL);

    // Top row: Save button + status text (file path / "Saved ..." marker)
    wxBoxSizer *top = new wxBoxSizer(wxHORIZONTAL);
    m_save_button = new wxButton(this, wxID_ANY, "Save");
    m_save_button->Enable(false);
    m_status_label = new wxStaticText(this, wxID_ANY, wxEmptyString);
    top->Add(m_save_button, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
    top->Add(m_status_label, 1, wxALIGN_CENTER_VERTICAL);

    // Multiline editor: TAB stays in the text (rule prompts may contain
    // tabs), no soft wrap (rule files are plain text), RICH2 so huge files
    // still behave (the control uses the platform rich-edit backend).
    m_editor = new wxTextCtrl(
        this, wxID_ANY, wxEmptyString,
        wxDefaultPosition, wxDefaultSize,
        wxTE_MULTILINE | wxTE_PROCESS_TAB | wxTE_DONTWRAP | wxTE_RICH2);

    sizer->Add(top, 0, wxEXPAND | wxALL, 4);
    sizer->Add(m_editor, 1, wxEXPAND | wxALL, 4);

    SetSizer(sizer);

    m_save_button->Bind(wxEVT_BUTTON, &FileEditorTab::OnSaveClicked, this);
    m_editor->Bind(wxEVT_TEXT, &FileEditorTab::OnText, this);
    m_editor->Bind(wxEVT_KEY_DOWN, &FileEditorTab::OnKeyDown, this);
}

bool FileEditorTab::LoadFile()
{
    wxFFile file(m_file_path, "rb");
    if (!file.IsOpened())
    {
        wxMessageBox(
            wxString::Format("Failed to open file for reading:\n%s", m_file_path),
            "Psittacula", wxOK | wxICON_ERROR, this
        );
        return false;
    }

    wxString content;
    if (!file.ReadAll(&content, wxConvUTF8))
    {
        wxMessageBox(
            wxString::Format("Failed to read file:\n%s", m_file_path),
            "Psittacula", wxOK | wxICON_ERROR, this
        );
        return false;
    }

    // ChangeValue() (not SetValue()) sets the text without generating
    // wxEVT_TEXT and without marking the control modified; the flag guard
    // is kept until the end of the event-loop round for safety.
    m_suppress_dirty_tracking = true;
    m_editor->ChangeValue(content);
    CallAfter([this]() { m_suppress_dirty_tracking = false; });

    m_dirty = false;
    m_save_button->Enable(false);
    m_status_label->SetLabel(m_file_path);
    return true;
}

bool FileEditorTab::Save()
{
    const wxString content = m_editor->GetValue();

    wxFFile file(m_file_path, "wb");
    if (!file.IsOpened())
    {
        wxMessageBox(
            wxString::Format("Failed to open file for writing:\n%s", m_file_path),
            "Psittacula", wxOK | wxICON_ERROR, this
        );
        return false;
    }

    // UTF-8 out: rule files are consumed as opaque bytes by the engine
    // (DefaultRuleProvider / DialogueTab::SetRuleFile()), and non-ASCII
    // prompt text must reach the JSON request body as UTF-8 - the same
    // convention the rest of the GUI uses for user-entered text.
    if (!file.Write(content, wxConvUTF8))
    {
        wxMessageBox(
            wxString::Format("Failed to write file:\n%s", m_file_path),
            "Psittacula", wxOK | wxICON_ERROR, this
        );
        return false;
    }

    file.Close();

    m_dirty = false;
    m_save_button->Enable(false);
    m_editor->DiscardEdits();
    m_status_label->SetLabel("Saved: " + m_file_path);
    UpdateNotebookPageTitle();
    return true;
}

void FileEditorTab::ReloadFromDiskIfClean()
{
    if (m_dirty)
        return;

    LoadFile();
}

void FileEditorTab::OnSaveClicked(wxCommandEvent &)
{
    Save();
}

void FileEditorTab::OnText(wxCommandEvent &)
{
    if (m_suppress_dirty_tracking)
        return;

    SetDirty(true);
}

void FileEditorTab::OnKeyDown(wxKeyEvent &event)
{
    if (event.GetKeyCode() == 'S' && event.GetModifiers() == wxMOD_CONTROL)
    {
        Save();
        return;
    }

    event.Skip();
}

void FileEditorTab::SetDirty(bool dirty)
{
    if (m_dirty == dirty)
        return;

    m_dirty = dirty;
    m_save_button->Enable(dirty);
    UpdateNotebookPageTitle();
}

wxString FileEditorTab::GetTabTitle() const
{
    // File name (name + extension, no directory), with a "*" marker while
    // there are unsaved edits
    wxFileName fn(m_file_path);
    const wxString title = fn.GetFullName();

    return m_dirty ? title + " *" : title;
}

void FileEditorTab::UpdateNotebookPageTitle()
{
    // Same pattern as DialogueTab::UpdateNotebookPageTitle(): the owning
    // wxAuiNotebook is somewhere along the parent chain; find it and push
    // the caption into the matching page.
    for (wxWindow *window = GetParent(); window; window = window->GetParent())
    {
        if (auto *notebook = dynamic_cast<wxAuiNotebook *>(window))
        {
            const int page = notebook->GetPageIndex(this);
            if (page != wxNOT_FOUND)
                notebook->SetPageText(page, GetTabTitle());
            return;
        }
    }
}

} // namespace gui
