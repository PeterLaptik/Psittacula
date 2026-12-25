#include "main_frame.h"
#include "working_dir.h"
#include "dialogue_tab.h"

#include <wx/menu.h>
#include <wx/msgdlg.h>
#include <wx/filedlg.h>
#include <wx/artprov.h>

namespace gui {

wxBEGIN_EVENT_TABLE(MainFrame, wxFrame)
    EVT_CLOSE(MainFrame::OnClose)
    EVT_MENU(wxID_EXIT, MainFrame::OnExit)
    EVT_MENU(wxID_ABOUT, MainFrame::OnAbout)
    EVT_MENU(ID_NewDialogue, MainFrame::OnNewDialogue)
    EVT_MENU(ID_SetModel, MainFrame::OnSetModel)
    EVT_TOOL(ID_NewDialogue, MainFrame::OnNewDialogue)
    EVT_TOOL(ID_OpenDialogue, MainFrame::OnOpenDialogue)
    EVT_TOOL(ID_SaveDialogue, MainFrame::OnSaveDialogue)
    EVT_TOOL(ID_ExportDialogue, MainFrame::OnExportDialogue)
    EVT_TOOL(ID_ToggleReasoning, MainFrame::OnToggleReasoning)
    EVT_TREE_SEL_CHANGED(wxID_ANY, MainFrame::OnTreeSelectionChanged)
    EVT_AUINOTEBOOK_PAGE_CHANGED(wxID_ANY, MainFrame::OnDialogueTabChanged)
wxEND_EVENT_TABLE()

MainFrame::MainFrame(const wxString &title)
    : wxFrame(nullptr, wxID_ANY, title, wxDefaultPosition, wxSize(1024, 720))
{
    m_aui_manager.SetManagedWindow(this);

    CreateMenuBar();
    CreateToolBar();
    CreateLayout();

    m_aui_manager.Update();

    CreateStatusBar();
    SetStatusText("Ready");
}

MainFrame::~MainFrame()
{
    m_aui_manager.UnInit();
}

void MainFrame::CreateMenuBar()
{
    wxMenu *menu_file = new wxMenu();
    menu_file->Append(ID_NewDialogue, "&New dialogue tab\tCtrl+T", "Open a new AI dialogue tab");
    menu_file->AppendSeparator();
    menu_file->Append(wxID_EXIT);

    wxMenu *menu_help = new wxMenu();
    menu_help->Append(wxID_ABOUT);

    wxMenuBar *menu_bar = new wxMenuBar();
    menu_bar->Append(menu_file, "&File");
    menu_bar->Append(menu_help, "&Help");

    SetMenuBar(menu_bar);
}

void MainFrame::CreateToolBar()
{
    // A wxAuiToolBar (rather than wxFrame's built-in wxToolBar) so it can be
    // managed as just another wxAuiManager pane alongside the sidebar /
    // dialogue notebook panes.
    m_tool_bar = new wxAuiToolBar(
        this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
        wxAUI_TB_DEFAULT_STYLE | wxAUI_TB_HORZ_TEXT
    );

    m_tool_bar->AddTool(
        ID_NewDialogue, "New",
        wxArtProvider::GetBitmap(wxART_NEW, wxART_TOOLBAR),
        "New dialogue tab"
    );
    m_tool_bar->AddTool(
        ID_OpenDialogue, "Open",
        wxArtProvider::GetBitmap(wxART_FILE_OPEN, wxART_TOOLBAR),
        "Open a saved dialogue into the active tab"
    );
    m_tool_bar->AddTool(
        ID_SaveDialogue, "Save",
        wxArtProvider::GetBitmap(wxART_FILE_SAVE, wxART_TOOLBAR),
        "Save the active tab's dialogue"
    );
    m_tool_bar->AddTool(
        ID_ExportDialogue, "Export",
        wxArtProvider::GetBitmap(wxART_FILE_SAVE_AS, wxART_TOOLBAR),
        "Export the active tab's dialogue as Markdown"
    );

    m_tool_bar->AddSeparator();

    m_tool_bar->AddTool(
        ID_ToggleReasoning, "Show reasoning",
        wxArtProvider::GetBitmap(wxART_TIP, wxART_TOOLBAR),
        "Show / hide reasoning text in the active tab",
        wxITEM_CHECK
    );
    m_tool_bar->ToggleTool(ID_ToggleReasoning, true);

    m_tool_bar->Realize();

    wxAuiPaneInfo pane_tool_bar;
    pane_tool_bar.Name("tool_bar")
        .Caption("Toolbar")
        .ToolbarPane()
        .Top()
        .CloseButton(false)
        .Gripper(false);

    m_aui_manager.AddPane(m_tool_bar, pane_tool_bar);
}

void MainFrame::CreateLayout()
{
    wxWindow *sidebar = CreateSidebar();

    // Right pane: tab widget for dialogues with AI
    m_dialogue_notebook = new wxAuiNotebook(
        this,
        wxID_ANY,
        wxDefaultPosition,
        wxDefaultSize,
        wxAUI_NB_TOP | wxAUI_NB_TAB_MOVE | wxAUI_NB_CLOSE_ON_ACTIVE_TAB | wxAUI_NB_SCROLL_BUTTONS
    );

    // Start with one empty dialogue tab
    m_dialogue_notebook->AddPage(new DialogueTab(m_dialogue_notebook, "Dialogue 1"), "Dialogue 1", true);

    // wxAUI panes: left = sidebar (Project / Models / Rules tabs), center = dialogue tabs
    wxAuiPaneInfo pane_left;
    pane_left.Name("sidebar")
        .Caption("Explorer")
        .Left()
        .Layer(1)
        .MinSize(200, -1)
        .BestSize(280, -1)
        .CloseButton(false)
        .MaximizeButton(true);

    wxAuiPaneInfo pane_center;
    pane_center.Name("dialogues")
        .Caption("AI dialogues")
        .CenterPane();

    m_aui_manager.AddPane(sidebar, pane_left);
    m_aui_manager.AddPane(m_dialogue_notebook, pane_center);
}

wxWindow* MainFrame::CreateSidebar()
{
    WorkingDir &working_dir = WorkingDir::GetInstance();

    m_sidebar_notebook = new wxNotebook(this, wxID_ANY);

    // "Project" tab: the project (sandbox) directory - files the agent's
    // tools are allowed to read/create/modify.
    m_project_tree = new ProjectTreeCtrl(
        m_sidebar_notebook, wxID_ANY,
        wxString::FromUTF8(working_dir.GetProjectDir())
    );
    m_sidebar_notebook->AddPage(m_project_tree, "Project");

    // "Models" tab: model connection files (Psittacula/models/*.txt).
    // Right-clicking a model file offers a "Set model" context menu entry
    // (bound directly on this instance, rather than via the class-wide
    // event table, since the Project/Settings trees should not have it).
    m_models_tree = new ProjectTreeCtrl(
        m_sidebar_notebook, wxID_ANY,
        wxString::FromUTF8(working_dir.GetModelsDir())
    );
    m_models_tree->Bind(wxEVT_TREE_ITEM_RIGHT_CLICK, &MainFrame::OnModelsTreeContextMenu, this);
    m_sidebar_notebook->AddPage(m_models_tree, "Models");

    // "Settings" tab: agent rules / system prompts (Psittacula/settings/*.txt).
    m_settings_tree = new ProjectTreeCtrl(
        m_sidebar_notebook, wxID_ANY,
        wxString::FromUTF8(working_dir.GetSettingsDir())
    );
    m_sidebar_notebook->AddPage(m_settings_tree, "Rules");

    return m_sidebar_notebook;
}

void MainFrame::OnClose(wxCloseEvent &event)
{
    m_aui_manager.UnInit();
    event.Skip();
}

void MainFrame::OnExit(wxCommandEvent &)
{
    Close(true);
}

void MainFrame::OnNewDialogue(wxCommandEvent &)
{
    ++m_dialogue_counter;
    wxString label = wxString::Format("Dialogue %d", m_dialogue_counter + 1);
    m_dialogue_notebook->AddPage(new DialogueTab(m_dialogue_notebook, label), label, true);
}

void MainFrame::OnAbout(wxCommandEvent &)
{
    wxMessageBox(
        "Psittacula GUI client\n"
        "A wxWidgets front-end for the Psittacula AI agent.",
        "About Psittacula GUI",
        wxOK | wxICON_INFORMATION,
        this
    );
}

void MainFrame::OnTreeSelectionChanged(wxTreeEvent &event)
{
    // Three ProjectTreeCtrl instances (Project / Models / Settings tabs) share
    // this one handler (EVT_TREE_SEL_CHANGED(wxID_ANY, ...)); pick the path
    // from whichever one raised the event.
    auto *tree = dynamic_cast<ProjectTreeCtrl *>(event.GetEventObject());
    if (!tree)
        return;

    wxString path = tree->GetSelectedPath();
    if (!path.IsEmpty())
        SetStatusText(path);
}

void MainFrame::OnModelsTreeContextMenu(wxTreeEvent &event)
{
    wxTreeItemId item = event.GetItem();
    if (!item.IsOk() || m_models_tree->IsItemDir(item))
        return;

    wxString path = m_models_tree->GetItemPath(item);
    if (path.IsEmpty())
        return;

    // Select the right-clicked item too, so it is visually obvious which
    // file the menu (and the status bar) refer to.
    m_models_tree->SelectItem(item);
    m_context_menu_model_path = path;

    wxMenu menu;
    menu.Append(ID_SetModel, "Set model", "Connect the active dialogue tab to this model");
    m_models_tree->PopupMenu(&menu);
}

void MainFrame::OnSetModel(wxCommandEvent &)
{
    if (m_context_menu_model_path.IsEmpty())
        return;

    DialogueTab *tab = GetActiveDialogueTab();
    if (!tab)
    {
        wxMessageBox(
            "No active dialogue tab. Open a dialogue tab first (Ctrl+T).",
            "Psittacula", wxOK | wxICON_WARNING, this
        );
        return;
    }

    tab->SetModelFile(m_context_menu_model_path);
}

DialogueTab* MainFrame::GetActiveDialogueTab() const
{
    if (!m_dialogue_notebook)
        return nullptr;

    int selection = m_dialogue_notebook->GetSelection();
    if (selection == wxNOT_FOUND)
        return nullptr;

    return dynamic_cast<DialogueTab *>(m_dialogue_notebook->GetPage(selection));
}

void MainFrame::OnOpenDialogue(wxCommandEvent &)
{
    DialogueTab *tab = GetActiveDialogueTab();
    if (!tab)
    {
        wxMessageBox(
            "No active dialogue tab. Open a dialogue tab first (Ctrl+T).",
            "Psittacula", wxOK | wxICON_WARNING, this
        );
        return;
    }

    wxString logs_dir = wxString::FromUTF8(WorkingDir::GetInstance().GetLogsDir());
    wxFileDialog dialog(
        this, "Open dialogue", logs_dir, wxEmptyString,
        "Dialogue files (*.txt)|*.txt|All files (*.*)|*.*",
        wxFD_OPEN | wxFD_FILE_MUST_EXIST
    );

    if (dialog.ShowModal() != wxID_OK)
        return;

    tab->OpenDialogueFile(dialog.GetPath());
}

void MainFrame::OnSaveDialogue(wxCommandEvent &)
{
    DialogueTab *tab = GetActiveDialogueTab();
    if (!tab)
    {
        wxMessageBox(
            "No active dialogue tab. Open a dialogue tab first (Ctrl+T).",
            "Psittacula", wxOK | wxICON_WARNING, this
        );
        return;
    }

    wxString logs_dir = wxString::FromUTF8(WorkingDir::GetInstance().GetLogsDir());
    wxFileDialog dialog(
        this, "Save dialogue", logs_dir, "dialogue.txt",
        "Dialogue files (*.txt)|*.txt|All files (*.*)|*.*",
        wxFD_SAVE | wxFD_OVERWRITE_PROMPT
    );

    if (dialog.ShowModal() != wxID_OK)
        return;

    tab->SaveDialogueFile(dialog.GetPath());
}

void MainFrame::OnExportDialogue(wxCommandEvent &)
{
    DialogueTab *tab = GetActiveDialogueTab();
    if (!tab)
    {
        wxMessageBox(
            "No active dialogue tab. Open a dialogue tab first (Ctrl+T).",
            "Psittacula", wxOK | wxICON_WARNING, this
        );
        return;
    }

    wxString logs_dir = wxString::FromUTF8(WorkingDir::GetInstance().GetLogsDir());
    wxFileDialog dialog(
        this, "Export dialogue", logs_dir, "dialogue.md",
        "Markdown files (*.md)|*.md|All files (*.*)|*.*",
        wxFD_SAVE | wxFD_OVERWRITE_PROMPT
    );

    if (dialog.ShowModal() != wxID_OK)
        return;

    tab->ExportDialogueFile(dialog.GetPath());
}

void MainFrame::OnToggleReasoning(wxCommandEvent &event)
{
    DialogueTab *tab = GetActiveDialogueTab();
    if (!tab)
        return;

    tab->SetReasoningVisible(event.IsChecked());
}

void MainFrame::OnDialogueTabChanged(wxAuiNotebookEvent &event)
{
    event.Skip();

    DialogueTab *tab = GetActiveDialogueTab();
    if (tab && m_tool_bar)
        m_tool_bar->ToggleTool(ID_ToggleReasoning, tab->IsReasoningVisible());
}

} // namespace gui
