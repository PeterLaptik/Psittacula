#include "main_frame.h"
#include "working_dir.h"
#include "dialogue_tab.h"
#include "welcome_tab.h"
#include "file_editor_tab.h"
#include "about_dialogue.h"

#include <wx/menu.h>
#include <wx/msgdlg.h>
#include <wx/filedlg.h>
#include <wx/dirdlg.h>
#include <wx/artprov.h>
#include <wx/dialog.h>
#include <wx/gbsizer.h>
#include <wx/textctrl.h>
#include <wx/stattext.h>
#include <wx/checkbox.h>
// For wxIconBundle's (resource name, HINSTANCE) constructor, used by
// LoadFrameIcon() to load every size stored in the exe's icon resource;
// wx/msw/wrapwin.h includes <windows.h> (with the usual wx wrappers) for
// GetModuleHandle(), used to pass the exe module handle to the bundle.
#include <wx/iconbndl.h>
#include <wx/msw/wrapwin.h>

#include <fstream>
#include <filesystem>
#include <system_error>
#include <algorithm>

#include <wx/filename.h>

namespace gui {

namespace {

    // Line-ending / trailing-whitespace-insensitive form of an agent-rules
    // text: CRLF (and stray CR) become LF and trailing whitespace is
    // dropped. Needed because the two sources of the "current rules" text
    // disagree on endings: DefaultRuleProvider reads default.txt in text
    // mode (CRLF -> LF), while the GUI's own SetRuleFile() reads files in
    // binary mode and the TUI's raw strings embed the editor's endings.
    std::string NormalizeRuleText(std::string text)
    {
        std::string out;
        out.reserve(text.size());
        for (size_t i = 0; i < text.size(); ++i)
        {
            if (text[i] == '\r')
            {
                if (i + 1 < text.size() && text[i + 1] == '\n')
                    ++i;
                out.push_back('\n');
            }
            else
            {
                out.push_back(text[i]);
            }
        }

        while (!out.empty() &&
               (out.back() == '\n' || out.back() == '\t' || out.back() == ' '))
            out.pop_back();
        return out;
    }

    // Reads a whole file as raw bytes; an empty result also stands for any
    // read failure (empty rule files simply never match a non-empty
    // system message).
    std::string ReadFileBytes(const std::filesystem::path &path)
    {
        std::ifstream in(path, std::ios::in | std::ios::binary);
        if (!in)
            return {};
        return std::string(
            std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }

    // Rule files (*.txt directly in the settings directory, like the TUI's
    // /rules listing) whose content matches the given *already normalized*
    // rules text, as absolute paths - built in the same fs::path().wstring()
    // form ProjectTreeCtrl uses for its tree item paths, so mark comparison
    // is exact.
    std::vector<wxString> FindMatchingRuleFiles(
        const wxString &settings_dir, const std::string &normalized_rules)
    {
        std::vector<wxString> matches;
        if (normalized_rules.empty() || settings_dir.IsEmpty())
            return matches;

        namespace fs = std::filesystem;
        std::error_code ec;
        for (const auto &entry : fs::directory_iterator(
                 fs::path(settings_dir.ToStdWstring()),
                 fs::directory_options::skip_permission_denied, ec))
        {
            if (ec)
                break;
            if (!entry.is_regular_file(ec) || entry.path().extension() != L".txt")
                continue;

            if (NormalizeRuleText(ReadFileBytes(entry.path())) == normalized_rules)
                matches.push_back(wxString(entry.path().wstring()));
        }
        return matches;
    }

    // Skill name for a manifest path, matching the load_skill tool's lookup:
    // a manifest in its own per-skill directory is addressed by the
    // directory's name (skills/<name>/SKILL.md -> "<name>"), while a
    // top-level file is addressed by its stem (skills/<name>.md -> "<name>").
    wxString SkillNameFromManifestPath(const wxString &manifest_path)
    {
        wxFileName fn(manifest_path);

        const wxArrayString &dirs = fn.GetDirs();
        if (!dirs.IsEmpty())
            return dirs.Last(); // skills/<name>/SKILL.md -> "<name>"

        return fn.GetName(); // top-level file: skills/<name>.md -> "<name>"
    }

    // Appends a plain menu item carrying a stock-art icon. The icon id goes
    // through the art provider with the wxART_MENU client hint so the size
    // appropriate for a menu row is picked; the same stock ids are used by
    // the toolbar, keeping a menu row visually paired with its toolbar
    // sibling. wxMenuItem bitmaps render in native menus on wxMSW since
    // 3.1.2 (and GTK/OSX), so no port falls back to a missing glyph.
    void AppendWithArt(wxMenu *menu, int id, const wxString &label,
        const wxString &help, const wxString &art_id)
    {
        wxMenuItem *item = menu->Append(id, label, help);
        item->SetBitmap(wxArtProvider::GetBitmap(art_id, wxART_MENU));
    }

} // namespace

wxBEGIN_EVENT_TABLE(MainFrame, wxFrame)
    EVT_CLOSE(MainFrame::OnClose)
    EVT_MENU(wxID_EXIT, MainFrame::OnExit)
    EVT_MENU(wxID_ABOUT, MainFrame::OnAbout)
    EVT_MENU(ID_NewDialogue, MainFrame::OnNewDialogue)
    EVT_MENU(ID_SetModel, MainFrame::OnSetModel)
    EVT_MENU(ID_SetRule, MainFrame::OnSetRule)
    EVT_MENU(ID_CreateRule, MainFrame::OnCreateRule)
    EVT_MENU(ID_LoadSkill, MainFrame::OnLoadSkill)
    EVT_MENU(ID_ChooseProjectDir, MainFrame::OnChooseProjectDir)
    EVT_MENU(ID_RescanProjectDir, MainFrame::OnRescanProjectDir)
    EVT_MENU(ID_ReadFile, MainFrame::OnReadFile)
    EVT_MENU(ID_CreateModel, MainFrame::OnCreateModel)
    EVT_MENU(ID_ZoomIn, MainFrame::OnZoomIn)
    EVT_MENU(ID_ZoomOut, MainFrame::OnZoomOut)
    EVT_MENU(ID_ZoomReset, MainFrame::OnZoomReset)
    EVT_MENU(ID_ShowWelcome, MainFrame::OnShowWelcome)
    EVT_TOOL(ID_NewDialogue, MainFrame::OnNewDialogue)
    EVT_TOOL(ID_OpenDialogue, MainFrame::OnOpenDialogue)
    EVT_TOOL(ID_SaveDialogue, MainFrame::OnSaveDialogue)
    EVT_TOOL(ID_ExportDialogue, MainFrame::OnExportDialogue)
    EVT_TOOL(ID_ToggleReasoning, MainFrame::OnToggleReasoning)
    EVT_TOOL(ID_ZoomIn, MainFrame::OnZoomIn)
    EVT_TOOL(ID_ZoomOut, MainFrame::OnZoomOut)
    EVT_TOOL(ID_ShowWelcome, MainFrame::OnShowWelcome)
    EVT_TREE_SEL_CHANGED(wxID_ANY, MainFrame::OnTreeSelectionChanged)
    // Note: no class-wide EVT_TREE_ITEM_ACTIVATED here - the editor-opening
    // activation belongs to the Rules tree only, and it is bound per instance
    // in CreateSidebar(); a table-wide binding would also catch double-clicks
    // in the Project/Models trees and feed foreign tree items to
    // OnRulesTreeDoubleClicked().
    EVT_MENU(ID_CloseTab, MainFrame::OnCloseTab)
    EVT_MENU_RANGE(ID_WindowTabBase, ID_WindowTabBase + 64, MainFrame::OnWindowMenuTab)
    // wxAUI's own "x" on the active tab: intercepted in
    // OnDialogueTabClosing(), which always vetoes and runs the shared
    // CloseTabByIndex() flow instead
    EVT_AUINOTEBOOK_PAGE_CLOSE(wxID_ANY, MainFrame::OnDialogueTabClosing)
    EVT_AUINOTEBOOK_PAGE_CHANGED(wxID_ANY, MainFrame::OnDialogueTabChanged)
wxEND_EVENT_TABLE()

// Frame icon: the same Psittacula logo the exe already carries as a Win32
// resource (created from ../../share/logo_ft.ico via `1 ICON` in app.rc).
// Without this call the top-level window gets whatever wx uses as its class
// fallback (no icon at all: the title bar and taskbar showed a blank/generic
// glyph). LoadFrameIcon() is called from the MainFrame constructor, so the
// icon is in place before the window is shown.
void MainFrame::LoadFrameIcon()
{
    // As a resource bundle: the RC file exposes the exe's own .ico (the one
    // already carried as resource 1) also under the string name "psittacula".
    // The MSW-only bundle ctor below parses the group-icon resource and adds
    // one wxIcon per stored size, so the system can pick the best match
    // (16x16 for the title bar/taskbar button, 32x32 for Alt-Tab) instead of
    // scaling a single bitmap.
    // GetModuleHandle(nullptr) = the exe's HINSTANCE (what WinMain receives),
    // i.e. the module whose resources the RC file was compiled into.
    wxIconBundle icons("psittacula", ::GetModuleHandle(nullptr));
    if (!icons.IsEmpty())
    {
        SetIcons(icons);
        return;
    }

    // Fallbacks in case the named resource cannot be loaded: the same
    // resource through the single-icon resource handler, then the source
    // .ico file directly (handy for unusual build layouts).
    wxIcon from_resource(wxT("psittacula"), wxBITMAP_TYPE_ICO_RESOURCE);
    if (from_resource.IsOk())
    {
        SetIcon(from_resource);
        return;
    }

    wxIcon from_file("../../share/logo_ft.ico", wxBITMAP_TYPE_ICO, 32, 32);
    if (from_file.IsOk())
        SetIcon(from_file);
}

MainFrame::MainFrame(const wxString &title)
    : wxFrame(nullptr, wxID_ANY, title, wxDefaultPosition, wxSize(1024, 720))
{
    m_aui_manager.SetManagedWindow(this);

    CreateMenuBar();
    CreateToolBar();
    CreateLayout();
    LoadFrameIcon();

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
    // Stock icons on the File menu rows: the same ids as their toolbar
    // siblings in CreateToolBar() (New/Open/Save/Export), so the menu and
    // the toolbar read as one set of actions. AppendWithArt() requests the
    // bitmaps with the wxART_MENU client hint (menu-sized variants).
    wxMenu *menu_file = new wxMenu();
    AppendWithArt(menu_file, ID_NewDialogue,
        "&New dialogue tab\tCtrl+T", "Open a new AI dialogue tab", wxART_NEW);
    AppendWithArt(menu_file, ID_OpenDialogue,
        "&Open dialogue...", "Open a saved dialogue into the active tab", wxART_FILE_OPEN);
    AppendWithArt(menu_file, ID_SaveDialogue,
        "&Save dialogue...", "Save the active tab's dialogue", wxART_FILE_SAVE);
    AppendWithArt(menu_file, ID_ExportDialogue,
        "&Export dialogue...", "Export the active tab's dialogue as Markdown", wxART_FILE_SAVE_AS);

    wxMenu *menu_model = new wxMenu();
    menu_model->Append(ID_CreateModel, "&Create...", "Create a new model connection file");

    // Same "Create rule" dialog as the Rules tree's root context menu
    // (shared ID_CreateRule handler: OnCreateRule)
    wxMenu *menu_rules = new wxMenu();
    menu_rules->Append(ID_CreateRule, "&Create...", "Create a new rule file in the settings directory");

    wxMenu *menu_window = new wxMenu();
    // Populated by RebuildWindowMenu() right after the layout (and after
    // every tab open/close) with one entry per open tab; this same menu
    // also gets the standard "Close tab" entry.
    menu_window->Append(ID_CloseTab, "&Close tab",
        "Close the active dialogue/editor tab (will offer to save unsaved editor edits)");
    menu_window->AppendSeparator();

    // Dialogue text zoom, also available via the toolbar +/- buttons
    wxMenu *menu_view = new wxMenu();
    menu_view->Append(ID_ZoomIn, "Zoom &in\tCtrl++",
        "Increase the dialogue font size (history and input)");
    menu_view->Append(ID_ZoomOut, "Zoom &out\tCtrl+-",
        "Decrease the dialogue font size (history and input)");
    menu_view->Append(ID_ZoomReset, "Zoom &reset\tCtrl+0",
        "Restore the default dialogue font size");

    wxMenu *menu_help = new wxMenu();
    menu_help->Append(ID_ShowWelcome, "&Welcome tab help\tF1",
        "Show the Welcome tab with usage instructions");
    menu_help->AppendSeparator();
    menu_help->Append(wxID_ABOUT);

    wxMenuBar *menu_bar = new wxMenuBar();
    menu_bar->Append(menu_file, "&File");
    menu_bar->Append(menu_model, "&Model");
    menu_bar->Append(menu_rules, "&Rules");
    menu_bar->Append(menu_window, "&Window");
    menu_bar->Append(menu_view, "&View");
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
    m_tool_bar->ToggleTool(ID_ToggleReasoning, false);

    m_tool_bar->AddSeparator();

    // Dialogue text zoom: affects both the history renderer and the
    // input box of every open dialogue tab (see DialogueTab::ApplyZoom())
    m_tool_bar->AddTool(
        ID_ZoomOut, "Zoom out",
        wxArtProvider::GetBitmap(wxART_MINUS, wxART_TOOLBAR),
        "Decrease the dialogue font size"
    );
    m_tool_bar->AddTool(
        ID_ZoomIn, "Zoom in",
        wxArtProvider::GetBitmap(wxART_PLUS, wxART_TOOLBAR),
        "Increase the dialogue font size"
    );

    m_tool_bar->AddSeparator();

    m_tool_bar->AddTool(
        ID_ShowWelcome, "Help",
        wxArtProvider::GetBitmap(wxART_HELP, wxART_TOOLBAR),
        "Show the Welcome tab (usage instructions)"
    );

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

    // Welcome tab: instructions on how to use the app, always present at
    // startup (the fixed first tab). It is a plain wxPanel - GetActive
    // DialogueTab()'s dynamic_cast never returns it, so frame actions that
    // need a real dialogue tab warn about "no active dialogue tab" while
    // the Welcome page stays in front.
    WelcomeTab *welcome = new WelcomeTab(m_dialogue_notebook);
    m_dialogue_notebook->AddPage(welcome, welcome->GetTabTitle(), false);

    // Start with one empty dialogue tab next to it
    DialogueTab *first_tab = new DialogueTab(m_dialogue_notebook, "Dialogue 1");
    first_tab->SetModelChangedCallback([this]() { RefreshTreeMarks(); });    m_dialogue_notebook->AddPage(first_tab, first_tab->GetTabTitle(), true);

    // Connect the tab to the default (first available) model right away
    // instead of waiting for the first message: the tab then shows the
    // connected LLM in its caption immediately, and once activated its
    // Models/Rules tree check marks (including the default.txt rules the
    // engine installs for a fresh client) are derived from real state.
    // A silent no-op when no model connections exist yet.
    first_tab->ConnectDefaultModel();

    RebuildWindowMenu();

    // Show the instructions first: the Welcome tab opens in front, the
    // already-created "Dialogue 1" waits one tab to the right (the setup
    // dialog is not disturbed - it belongs to tab activation, not creation).
    m_dialogue_notebook->SetSelection(0);

    // wxAUI panes: left = sidebar (Project / Models / Rules tabs), center = dialogue tabs
    wxAuiPaneInfo pane_left;
    pane_left.Name("sidebar")
        .Caption("Explorer")
        .Left()
        .Layer(1)
        .MinSize(200, -1)
        .BestSize(280, -1)
        .CloseButton(false)
        .MaximizeButton(false); // no maximize button on the pane caption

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
    // tools are allowed to read/create/modify. Right-clicking the tree's
    // root (the project folder itself) offers picking a different project
    // directory.
    m_project_tree = new ProjectTreeCtrl(
        m_sidebar_notebook, wxID_ANY,
        wxString::FromUTF8(working_dir.GetProjectDir())
    );
    m_project_tree->Bind(wxEVT_TREE_ITEM_RIGHT_CLICK, &MainFrame::OnProjectTreeContextMenu, this);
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
    // Right-clicking a rule file offers a "Set rule" context menu entry
    // (bound directly on this instance, mirroring the Models tree).
    m_settings_tree = new ProjectTreeCtrl(
        m_sidebar_notebook, wxID_ANY,
        wxString::FromUTF8(working_dir.GetSettingsDir())
    );
    m_settings_tree->Bind(wxEVT_TREE_ITEM_RIGHT_CLICK, &MainFrame::OnRulesTreeContextMenu, this);
    m_settings_tree->Bind(wxEVT_TREE_ITEM_ACTIVATED, &MainFrame::OnRulesTreeDoubleClicked, this);
    m_sidebar_notebook->AddPage(m_settings_tree, "Rules");

    // "Skills" tab: the agent skills library (Psittacula/skills/, managed by
    // the load_skill / read_skill_resource tools). Right-clicking a skill
    // manifest offers a "Load skill" entry that adds a 'Load skill <name>'
    // line into the active dialogue tab's input (bound directly on this
    // instance, mirroring the other trees); double-clicking opens the
    // manifest in a shared editor tab (OnRulesTreeDoubleClicked).
    m_skills_tree = new ProjectTreeCtrl(
        m_sidebar_notebook, wxID_ANY,
        wxString::FromUTF8(working_dir.GetSkillsDir())
    );
    m_skills_tree->Bind(wxEVT_TREE_ITEM_RIGHT_CLICK, &MainFrame::OnSkillsTreeContextMenu, this);
    m_skills_tree->Bind(wxEVT_TREE_ITEM_ACTIVATED, &MainFrame::OnRulesTreeDoubleClicked, this);
    m_sidebar_notebook->AddPage(m_skills_tree, "Skills");

    return m_sidebar_notebook;
}

void MainFrame::OnClose(wxCloseEvent &event)
{
    // Unsaved editor buffers: offer to save before the window goes away
    if (HasDirtyEditorTabs())
    {
        // The prompt must not appear while already going down this path
        // from a previous confirmation (e.g. Exit menu -> Close(true) ->
        // OnClose again - only one OnClose runs per real close; this guard
        // is mostly documentation of intent).
        if (!m_closing_confirmed)
        {
            const int answer = wxMessageBox(
                "One or more editor tabs contain unsaved changes.\n"
                "Save them before exiting?",
                "Unsaved changes", wxYES_NO | wxCANCEL | wxICON_QUESTION, this
            );
            if (answer == wxCANCEL)
            {
                event.Veto();
                return;
            }
            if (answer == wxYES && !SaveAllDirtyEditorTabs())
            {
                event.Veto();
                return;
            }
        }

        m_closing_confirmed = true;
    }

    // Flag BEFORE UnInit(): destroying the panes fires spurious
    // EVT_AUINOTEBOOK_PAGE_CHANGED events and tab callbacks (whose
    // handlers refresh the tree marks); with the flag set, all of those
    // are no-ops instead of touching windows that are dying right now.
    m_shutting_down = true;

    m_aui_manager.UnInit();

    // UnInit() has destroyed the managed panes (sidebar trees, dialogue
    // notebook, toolbar). Drop the stale pointers so every existing
    // "if (!m_xxx) return;" guard stays effective for the remainder of
    // teardown - including the tab destructor callbacks.
    m_project_tree = nullptr;
    m_models_tree = nullptr;
    m_settings_tree = nullptr;
    m_skills_tree = nullptr;
    m_sidebar_notebook = nullptr;
    m_dialogue_notebook = nullptr;
    m_tool_bar = nullptr;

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
    DialogueTab *tab = new DialogueTab(m_dialogue_notebook, label);
    tab->SetModelChangedCallback([this]() { RefreshTreeMarks(); });
    // GetTabTitle() = base label, plus the connected model's name once the
    // tab connects; ConnectDefaultModel() runs while the page is already
    // in the notebook, so the caption updates immediately and the default
    // model + default.txt rules are visible in the trees on activation.
    m_dialogue_notebook->AddPage(tab, tab->GetTabTitle(), true);

    // Show the connected LLM from birth (see CreateLayout(): a no-op when
    // no model connections exist, and never overriding an explicit choice)
    tab->ConnectDefaultModel();

    RebuildWindowMenu();
}

void MainFrame::OnAbout(wxCommandEvent &)
{
    // The dedicated About dialogue (about_dialogue.h/.cpp) instead of a
    // plain message box; modal, so the call blocks until it is closed.
    AboutDialogue about(this);
    about.ShowModal();
}

// Toolbar / View-menu zoom: one shared implementation. The delta is a
// per-application persisted setting (markdown_renderer.h); the new size
// is pushed into *every* open dialogue tab.
void MainFrame::ChangeDialogueZoom(int delta_change)
{
    // Zoom buttons are unreachable while the panes are being destroyed;
    // the guard is for the symmetric-shape of every handler here.
    if (m_shutting_down)
        return;

    SetDialogueFontSizeDelta(GetDialogueFontSizeDelta() + delta_change);

    if (m_dialogue_notebook)
    {
        for (size_t i = 0; i < m_dialogue_notebook->GetPageCount(); ++i)
        {
            if (auto *tab = dynamic_cast<DialogueTab *>(m_dialogue_notebook->GetPage(static_cast<int>(i))))
                tab->ApplyZoom();
        }
    }

    SetStatusText(
        wxString::Format("Dialogue font: %s", DialogueTab::DescribeZoom()),
        0 // transient status update, no pane number needed for default bar
    );
}

void MainFrame::OnZoomIn(wxCommandEvent &)
{
    ChangeDialogueZoom(+1);
}

void MainFrame::OnZoomOut(wxCommandEvent &)
{
    ChangeDialogueZoom(-1);
}

void MainFrame::OnZoomReset(wxCommandEvent &)
{
    // Back to the compiled-in default delta
    ChangeDialogueZoom(kDefaultDialogueFontSizeDelta - GetDialogueFontSizeDelta());
}

void MainFrame::OnShowWelcome(wxCommandEvent &)
{
    // The Welcome tab is the fixed first tab at startup, but tabs can be
    // reordered/moved (wxAUI tab drag), so it is located by type rather
    // than by index.
    if (!m_dialogue_notebook || m_shutting_down)
        return;

    for (size_t i = 0; i < m_dialogue_notebook->GetPageCount(); ++i)
    {
        if (dynamic_cast<WelcomeTab *>(m_dialogue_notebook->GetPage(static_cast<int>(i))))
        {
            m_dialogue_notebook->SetSelection(static_cast<int>(i));
            return;
        }
    }

    // Not open: the Welcome tab can be closed like any other tab (the
    // notebook's active-tab "x" / the "Close tab" menu entry), so Help
    // recreates it in its original first position and shows it right
    // away (InsertPage's select = true).
    WelcomeTab *welcome = new WelcomeTab(m_dialogue_notebook);
    m_dialogue_notebook->InsertPage(0, welcome, welcome->GetTabTitle(), true);
    RebuildWindowMenu();
}

void MainFrame::OnTreeSelectionChanged(wxTreeEvent &event)
{
    // Trees are destroyed by AUI UnInit() during shutdown; a selection
    // event surfacing after their deletion must not dereference them.
    if (m_shutting_down)
        return;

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

void MainFrame::OnProjectTreeContextMenu(wxTreeEvent &event)
{
    wxTreeItemId item = event.GetItem();
    if (!item.IsOk())
        return;

    wxString path = m_project_tree->GetItemPath(item);
    if (path.IsEmpty())
        return;

    // Select the right-clicked item so the status bar reflects it
    m_project_tree->SelectItem(item);

    // The tree is strictly rooted at the project folder; only the root
    // item itself represents "the project directory" as a whole (its
    // children are contents *inside* the current sandbox), so the
    // "choose project directory" entry is offered for the root only,
    // while plain files additionally get a "Read" entry.
    wxMenu menu;
    if (path == m_project_tree->GetRootPath())
    {
        menu.Append(
            ID_ChooseProjectDir,
            "Choose project directory...",
            "Pick a new project (sandbox) directory"
        );
        // Reload the tree from disk: files created/removed outside this
        // window (or by the agent's file tools) do not appear or disappear
        // in the lazily populated tree until it is re-read.
        menu.Append(
            ID_RescanProjectDir,
            "Rescan",
            "Re-read the project directory contents from disk"
        );
    }
    else if (!m_project_tree->IsItemDir(item))
    {
        m_context_menu_file_path = path;
        menu.Append(
            ID_ReadFile,
            "Read",
            "Add a 'Read <path>' line to the active dialogue tab's input"
        );
    }
    else
    {
        return; // no entries for plain subdirectories
    }

    m_project_tree->PopupMenu(&menu);
}

void MainFrame::OnChooseProjectDir(wxCommandEvent &)
{
    // Default the picker to the current project directory
    wxDirDialog dialog(
        this,
        "Choose project directory",
        m_project_tree->GetRootPath(),
        wxDD_DEFAULT_STYLE | wxDD_DIR_MUST_EXIST
    );

    if (dialog.ShowModal() != wxID_OK)
        return;

    const wxString new_path = dialog.GetPath();
    if (new_path.IsEmpty() || new_path == m_project_tree->GetRootPath())
        return;

    // Re-point the engine's sandbox (file-tool root, project memory
    // location) at the chosen directory...
    WorkingDir::GetInstance().SetProjectDir(new_path.ToStdString());

    // ...and re-root the tree there (discards and re-reads the old tree)
    m_project_tree->SetRootPath(new_path);

    SetStatusText(new_path);
}

void MainFrame::OnRescanProjectDir(wxCommandEvent &)
{
    // Full re-read of the current project directory; SetRootPath() keeps
    // the root, marks are re-applied (compare the Models tree check-marks,
    // which survived the same call during directory switches).
    m_project_tree->Rescan();
    SetStatusText(m_project_tree->GetRootPath());
}

void MainFrame::OnReadFile(wxCommandEvent &)
{
    if (m_context_menu_file_path.IsEmpty())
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

    tab->AppendInputLine("Read " + m_context_menu_file_path);
}

void MainFrame::OnCreateModel(wxCommandEvent &)
{
    // A small modal form mirroring the TUI's "/model create" prompts:
    // every field maps 1:1 to a line of the TUI-created connection file.
    wxDialog dialog(this, wxID_ANY, "Create model connection",
        wxDefaultPosition, wxDefaultSize,
        wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);

    // NOTE: every control (labels, text fields and the OK/Cancel buttons)
    // is parented to the dialog itself and laid out by the dialog's own
    // sizer. Do NOT introduce an intermediate wxPanel here: the standard
    // button sizer returned by CreateStdDialogButtonSizer() parents its
    // buttons to the dialog, so it must be attached to the dialog's sizer -
    // putting it into another window's sizer trips a wxASSERT in debug
    // builds ("a window must not be laid out by a sizer owned by a
    // different window").
    wxGridBagSizer *grid = new wxGridBagSizer(6, 6);

    auto make_text = [&dialog](const wxString &value = wxEmptyString) {
        return new wxTextCtrl(&dialog, wxID_ANY, value,
            wxDefaultPosition, wxSize(360, -1));
    };

    auto *file_name = make_text();
    auto *model_name = make_text();
    auto *host = make_text("http://localhost:8080");
    auto *chat_endpoint = make_text("/v1/chat/completions");
    auto *context_size = make_text();
    auto *api_key_env = make_text();

    int row = 0;
    auto add_row = [&](const wxString &label_text, wxTextCtrl *ctrl, const wxString &hint) {
        grid->Add(new wxStaticText(&dialog, wxID_ANY, label_text),
            wxGBPosition(row, 0), wxDefaultSpan, wxALIGN_CENTER_VERTICAL);
        grid->Add(ctrl, wxGBPosition(row, 1), wxDefaultSpan, wxEXPAND);
        grid->Add(new wxStaticText(&dialog, wxID_ANY, hint),
            wxGBPosition(row, 2), wxDefaultSpan, wxALIGN_CENTER_VERTICAL);
        ++row;
    };

    add_row("File name:", file_name, "*.txt");
    add_row("Model name:", model_name, "e.g. gpt-4o");
    add_row("Host:", host, "e.g. http://localhost:8080");
    add_row("Chat endpoint:", chat_endpoint, "optional; default /v1/chat/completions");
    add_row("Context size:", context_size, "optional; empty for llama.cpp");
    add_row("API key env var:", api_key_env, "optional; e.g. MY_API_KEY");

    grid->AddGrowableCol(1);

    // The whole dialog is laid out by one dialog-owned sizer: the field
    // grid on top, the standard OK/Cancel row (whose buttons are children
    // of the dialog) below.
    wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
    top->Add(grid, 1, wxEXPAND | wxALL, 12);

    wxBoxSizer *buttons = dialog.CreateStdDialogButtonSizer(wxOK | wxCANCEL);
    top->Add(buttons, 0, wxALIGN_RIGHT | wxLEFT | wxRIGHT | wxBOTTOM, 12);

    dialog.SetSizer(top);
    dialog.Fit();

    if (dialog.ShowModal() != wxID_OK)
        return;

    // Trim() is a non-const modifier, so work on mutable copies
    auto trimmed = [](wxString s) {
        s.Trim(true);
        s.Trim(false);
        return s;
    };

    const wxString file_name_v = trimmed(file_name->GetValue());
    const wxString model_name_v = trimmed(model_name->GetValue());
    const wxString host_v = trimmed(host->GetValue());
    const wxString chat_endpoint_v = trimmed(chat_endpoint->GetValue());
    const wxString context_size_v = trimmed(context_size->GetValue());
    const wxString api_key_env_v = trimmed(api_key_env->GetValue());

    if (file_name_v.IsEmpty() || model_name_v.IsEmpty() || host_v.IsEmpty())
    {
        wxMessageBox(
            "File name, model name and host are required.",
            "Create model connection", wxOK | wxICON_WARNING, this
        );
        return;
    }

    // Sanitize the file name (strip path separators/whitespace)
    wxString safe_name = file_name_v;
    safe_name.Replace(" ", "_");
    safe_name.Replace(":", "_");
    safe_name.Replace("\\", "_");
    safe_name.Replace("/", "_");
    if (!safe_name.EndsWith(".txt"))
        safe_name << ".txt";

    const std::string models_dir = WorkingDir::GetInstance().GetModelsDir();
    const std::string file_path =
        (std::filesystem::path(models_dir) / safe_name.ToStdString()).string();

    std::ofstream out(file_path, std::ios::out | std::ios::trunc);
    if (!out)
    {
        wxMessageBox(
            wxString::Format("Failed to open file for writing:\n%s", file_path),
            "Create model connection", wxOK | wxICON_ERROR, this
        );
        return;
    }

    // Same key = value layout the TUI wizard (and Model::FromFile) expect.
    // Values (name/host/...) are written as UTF-8: Model::FromFile() reads
    // the file as opaque bytes and passes them straight into the JSON
    // request body, which is UTF-8 - plain ToStdString() would emit ANSI
    // (CP1251) bytes and corrupt e.g. a Cyrillic model name.
    out << "# Model name\n";
    out << "name=" << model_name_v.ToStdString(wxConvUTF8) << "\n\n";

    out << "# Host\n";
    out << "# The value will be concatenated with the chat completion endpoint for requests\n";
    out << "host=" << host_v.ToStdString(wxConvUTF8) << "\n\n";

    out << "# Chat completion endpoint (optional)\n";
    if (!chat_endpoint_v.IsEmpty())
        out << "chat_endpoint=" << chat_endpoint_v.ToStdString(wxConvUTF8) << "\n\n";
    else
        out << "# chat_endpoint=/v1/chat/completions\n\n";

    out << "# Context size: maximum context length for the model (optional)\n";
    if (!context_size_v.IsEmpty())
        out << "context_size=" << context_size_v.ToStdString(wxConvUTF8) << "\n";
    else
        out << "# context_size=\n";

    out << "# Bearer key comes from the environment only; it is never stored in this file.\n";
    if (!api_key_env_v.IsEmpty())
        out << "api_key_env=" << api_key_env_v.ToStdString(wxConvUTF8) << "\n";
    else
        out << "# api_key_env=MY_API_KEY\n";
    out.close();

    WorkingDir::GetInstance().UpdateModels();

    // Re-root the Models sidebar tree so the new file shows up immediately
    if (m_models_tree)
        m_models_tree->SetRootPath(wxString::FromUTF8(models_dir));

    SetStatusText(wxString::Format("Model connection created: %s", file_path));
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

void MainFrame::RefreshTreeMarks()
{
    // Teardown in progress (or already past the point where the panes'
    // memory went away): never touch the trees from here
    if (m_shutting_down || !m_models_tree || !m_dialogue_notebook)
        return;

    DialogueTab *tab = GetActiveDialogueTab();
    const bool any_dialogue_tabs = m_dialogue_notebook->GetPageCount() > 0;

    // The model check mark goes to the connection file of the *active* tab
    // only: the real model state lives in the tabs, so closing/removing a
    // tab naturally drops its mark too. When an editor tab is in front
    // (dialogue tabs still exist behind it) the badges are left untouched -
    // they keep describing the last active dialogue.
    if (tab || !any_dialogue_tabs)
    {
        std::vector<wxString> marked;
        if (tab && !tab->GetModelFilePath().IsEmpty())
            marked.push_back(tab->GetModelFilePath());

        m_models_tree->SetMarkedPaths(marked);
    }

    if (!m_settings_tree)
        return;

    // The rule check mark (checked rule file of the active tab): the file
    // whose content equals the tab's current agent rules - the badge is
    // derived from the client's live system message, so it stays truthful
    // no matter how the rules got there (auto-loaded default, GUI/TUI
    // selection, restored dialogue). Skipped mid-query (the worker thread
    // mutates the dialogue body) - OnQueryFinished() re-runs this after
    // the query settles; cheap equal-content runs are filtered by cache.
    if (!tab)
    {
        // No DialogueTab is active: either an editor tab is in front
        // (dialogue tabs still exist - keep the current badges) or every
        // tab is closed (drop the stale rule badge and re-sync the cache;
        // otherwise the mark of the closed tab would linger on the tree).
        if (!any_dialogue_tabs && !m_last_rules_cache.empty())
        {
            m_last_rules_cache.clear();
            m_settings_tree->SetMarkedPaths({});
        }
        return;
    }

    if (tab->IsQueryRunning())
        return;

    const std::string rules = NormalizeRuleText(tab->GetAgentRules());
    if (rules == m_last_rules_cache)
        return;

    m_last_rules_cache = rules;
    m_settings_tree->SetMarkedPaths(FindMatchingRuleFiles(
        wxString::FromUTF8(WorkingDir::GetInstance().GetSettingsDir()), rules));
}

bool MainFrame::CloseTabByIndex(int index)
{
    if (!m_dialogue_notebook || index < 0 ||
        index >= static_cast<int>(m_dialogue_notebook->GetPageCount()))
        return false;

    wxWindow *page = m_dialogue_notebook->GetPage(static_cast<size_t>(index));

    // An editor tab with unsaved edits: offer to save first
    if (auto *editor = dynamic_cast<FileEditorTab *>(page); editor && editor->IsModified())
    {
        wxFileName fn(editor->GetFilePath());
        const int answer = wxMessageBox(
            wxString::Format(
                "The file '%s' has unsaved changes.\n\nSave before closing?",
                fn.GetFullName()),
            "Unsaved changes", wxYES_NO | wxCANCEL | wxICON_QUESTION, this
        );

        if (answer == wxCANCEL)
            return false; // abort the close (and a queued tab-close chain)

        if (answer == wxYES && !editor->Save())
            return false; // save failed: leave the tab open
    }

    m_dialogue_notebook->RemovePage(static_cast<size_t>(index));

    // The page is now parentless; destroy it deferred (it may still be
    // inside event handling)
    page->Destroy();

    if (m_dialogue_notebook->GetPageCount() > 0)
    {
        const int previous =
            std::min(index, static_cast<int>(m_dialogue_notebook->GetPageCount()) - 1);
        m_dialogue_notebook->SetSelection(previous);
    }

    RebuildWindowMenu();
    return true;
}

void MainFrame::OnDialogueTabClosing(wxAuiNotebookEvent &event)
{
    // Spurious event during shutdown (UnInit() destroying the pages):
    // the shared close flow would re-enter the notebook/trees mid-death.
    if (m_shutting_down)
    {
        event.Veto();
        return;
    }

    // wxAUI's own "x" on the active tab: run the shared close flow here and
    // veto regardless of the outcome, so wxAUI's default (immediate) page
    // removal never races the undo-survivable close above.
    CloseTabByIndex(event.GetSelection());
    event.Veto();
}

void MainFrame::OnCloseTab(wxCommandEvent &)
{
    if (!m_dialogue_notebook)
        return;

    const int selection = m_dialogue_notebook->GetSelection();
    if (selection != wxNOT_FOUND)
        CloseTabByIndex(selection);
}

void MainFrame::RebuildWindowMenu()
{
    wxMenuBar *menu_bar = GetMenuBar();
    if (!menu_bar)
        return;

    const int pos = menu_bar->FindMenu("&Window");
    if (pos == wxNOT_FOUND)
        return;

    wxMenu *window_menu = menu_bar->GetMenu(pos);

    // Delete (not Remove) the trailing per-tab entries: Delete destroys the
    // menu-owned wxMenuItem and frees its label/help strings; Remove would
    // only unparent the items and leak them (the leak shows up in debug
    // builds after the first Window-menu rebuild, e.g. after opening a rule
    // editor tab). Deleting is safe for these entries: the activation
    // handler lives in the frame's event table (EVT_MENU_RANGE on
    // ID_WindowTabBase), not inside the items themselves, and only
    // entries appended by the previous rebuild (below the leading
    // "Close tab" + separator) reach this loop.
    while (window_menu->GetMenuItemCount() > 2)
    {
        wxMenuItem *item = window_menu->FindItemByPosition(
            window_menu->GetMenuItemCount() - 1);
        if (!item)
            break;
        window_menu->Delete(item);
    }

    if (!m_dialogue_notebook)
        return;

    for (size_t i = 0; i < m_dialogue_notebook->GetPageCount(); ++i)
    {
        // The entry id encodes the page index (OnWindowMenuTab decodes it).
        // Ids are reused by design: the EVT_MENU_RANGE handler is looked up
        // in the frame's event table at dispatch time, so freshly appended
        // items with recycled ids work exactly like the previous ones.
        window_menu->Append(
            ID_WindowTabBase + static_cast<int>(i),
            wxString::Format("&%d %s", static_cast<int>(i) + 1,
                m_dialogue_notebook->GetPageText(i)),
            "Activates this tab");
    }
}

void MainFrame::OnWindowMenuTab(wxCommandEvent &event)
{
    if (!m_dialogue_notebook)
        return;

    const int index = event.GetId() - ID_WindowTabBase;
    if (index >= 0 && index < static_cast<int>(m_dialogue_notebook->GetPageCount()))
        m_dialogue_notebook->SetSelection(index);
}

bool MainFrame::HasDirtyEditorTabs() const
{
    if (!m_dialogue_notebook)
        return false;

    for (size_t i = 0; i < m_dialogue_notebook->GetPageCount(); ++i)
    {
        auto *editor = dynamic_cast<FileEditorTab *>(m_dialogue_notebook->GetPage(i));
        if (editor && editor->IsModified())
            return true;
    }
    return false;
}

bool MainFrame::SaveAllDirtyEditorTabs()
{
    if (!m_dialogue_notebook)
        return true;

    bool all_saved = true;
    for (size_t i = 0; i < m_dialogue_notebook->GetPageCount(); ++i)
    {
        auto *editor = dynamic_cast<FileEditorTab *>(m_dialogue_notebook->GetPage(i));
        if (editor && editor->IsModified() && !editor->Save())
            all_saved = false; // keep going: save as much as possible
    }
    return all_saved;
}

void MainFrame::RefreshEditorTabsFromDisk()
{
    if (!m_dialogue_notebook)
        return;

    for (size_t i = 0; i < m_dialogue_notebook->GetPageCount(); ++i)
    {
        auto *editor = dynamic_cast<FileEditorTab *>(m_dialogue_notebook->GetPage(i));
        if (editor)
            editor->ReloadFromDiskIfClean();
    }
}

FileEditorTab* MainFrame::FindEditorTab(const wxString &file_path) const
{
    if (!m_dialogue_notebook)
        return nullptr;

    for (size_t i = 0; i < m_dialogue_notebook->GetPageCount(); ++i)
    {
        auto *editor = dynamic_cast<FileEditorTab *>(
            m_dialogue_notebook->GetPage(i));
        if (editor && editor->GetFilePath() == file_path)
            return editor;
    }
    return nullptr;
}

void MainFrame::OpenEditorTab(const wxString &file_path)
{
    if (!m_dialogue_notebook)
        return;

    // Re-activate an already-open editor for the same file...
    if (FileEditorTab *existing = FindEditorTab(file_path))
    {
        const int index = m_dialogue_notebook->GetPageIndex(existing);
        if (index != wxNOT_FOUND)
            m_dialogue_notebook->SetSelection(index);
        return;
    }

    // ...or create a new one (the tab caption is the file name, possibly
    // with the "*" dirty marker; see FileEditorTab::GetTabTitle())
    FileEditorTab *editor = new FileEditorTab(m_dialogue_notebook, file_path);
    if (m_dialogue_notebook->AddPage(editor, editor->GetTabTitle(), true) == false)
    {
        editor->Destroy();
        return;
    }

    RebuildWindowMenu();
}

void MainFrame::OnRulesTreeContextMenu(wxTreeEvent &event)
{
    wxTreeItemId item = event.GetItem();
    if (!item.IsOk())
        return;

    // Right-clicking the root (the rules directory itself) offers creating
    // a new rule file; plain subdirectories get no menu (only the flat
    // top-level *.txt files are /rules candidates).
    if (item == m_settings_tree->GetRootItem())
    {
        m_settings_tree->SelectItem(item);

        wxMenu menu;
        menu.Append(ID_CreateRule, "Create rule",
            "Create a new rule file in the settings directory");
        m_settings_tree->PopupMenu(&menu);
        return;
    }

    if (m_settings_tree->IsItemDir(item))
        return;

    wxString path = m_settings_tree->GetItemPath(item);
    if (path.IsEmpty())
        return;

    // Select the right-clicked item too, so it is visually obvious which
    // file the menu (and the status bar) refer to.
    m_settings_tree->SelectItem(item);
    m_context_menu_rule_path = path;

    wxMenu menu;
    menu.Append(ID_SetRule, "Set rule", "Apply this rule file to the active dialogue tab");
    m_settings_tree->PopupMenu(&menu);
}

void MainFrame::OnSetRule(wxCommandEvent &)
{
    if (m_context_menu_rule_path.IsEmpty())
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

    tab->SetRuleFile(m_context_menu_rule_path);
}

void MainFrame::OnSkillsTreeContextMenu(wxTreeEvent &event)
{
    wxTreeItemId item = event.GetItem();
    if (!item.IsOk() || m_skills_tree->IsItemDir(item))
        return; // no entries for the root or for subdirectories (resources)

    wxString path = m_skills_tree->GetItemPath(item);
    if (path.IsEmpty())
        return;

    // Select the right-clicked item too, so it is visually obvious which
    // manifest the menu (and the status bar) refer to.
    m_skills_tree->SelectItem(item);
    m_context_menu_skill_path = path;

    wxMenu menu;
    menu.Append(ID_LoadSkill, "Load skill",
        "Add a 'Load skill <name>' line to the active dialogue tab's input");
    m_skills_tree->PopupMenu(&menu);
}

void MainFrame::OnLoadSkill(wxCommandEvent &)
{
    if (m_context_menu_skill_path.IsEmpty())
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

    tab->AppendInputLine(
        "Load skill " + SkillNameFromManifestPath(m_context_menu_skill_path));
}

void MainFrame::OnCreateRule(wxCommandEvent &)
{
    // A small modal form; every control is parented to the dialog itself
    // and laid out by dialog-owned sizers (an intermediate wxPanel trips a
    // wxASSERT in debug builds - see the comment on OnCreateModel()).
    wxDialog dialog(this, wxID_ANY, "Create rule file",
        wxDefaultPosition, wxDefaultSize,
        wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);

    wxFlexGridSizer *grid = new wxFlexGridSizer(2, 6, 6);
    grid->AddGrowableCol(1);

    grid->Add(new wxStaticText(&dialog, wxID_ANY, "File name:"),
        0, wxALIGN_CENTER_VERTICAL);
    wxTextCtrl *file_name = new wxTextCtrl(
        &dialog, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize(320, -1));
    grid->Add(file_name, 1, wxEXPAND);

    grid->Add(new wxStaticText(&dialog, wxID_ANY, wxEmptyString), 0);
    grid->Add(new wxStaticText(&dialog, wxID_ANY,
        "\".txt\" is added automatically; the file starts empty."),
        0, wxALIGN_CENTER_VERTICAL);

    wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
    top->Add(grid, 0, wxEXPAND | wxALL, 12);

    wxCheckBox *open_in_editor = new wxCheckBox(
        &dialog, wxID_ANY, "Open the new rule in an editor tab");
    open_in_editor->SetValue(true);
    top->Add(open_in_editor, 0, wxLEFT | wxRIGHT, 12);

    wxBoxSizer *buttons = dialog.CreateStdDialogButtonSizer(wxOK | wxCANCEL);
    top->Add(buttons, 0, wxALIGN_RIGHT | wxLEFT | wxRIGHT | wxBOTTOM, 12);

    dialog.SetSizer(top);
    dialog.Fit();

    if (dialog.ShowModal() != wxID_OK)
        return;

    // Trim() is a non-const modifier, so work on a mutable copy; sanitize
    // the name the same way OnCreateModel() does (strip separators and
    // whitespace, always end in .txt)
    wxString name = file_name->GetValue();
    name.Trim(true);
    name.Trim(false);
    name.Replace(" ", "_");
    name.Replace(":", "_");
    name.Replace("\\", "_");
    name.Replace("/", "_");

    if (name.IsEmpty())
    {
        wxMessageBox(
            "The file name is required.",
            "Create rule", wxOK | wxICON_WARNING, this
        );
        return;
    }
    if (!name.EndsWith(".txt"))
        name << ".txt";

    const std::string settings_dir = WorkingDir::GetInstance().GetSettingsDir();

    // A fresh workdir may not have materialized its settings directory yet
    std::error_code fs_ec;
    std::filesystem::create_directories(settings_dir, fs_ec);

    // Plain narrow-path convention, with the name UTF-8-encoded exactly as
    // OnCreateModel() writes its model file names (and the trees decode the
    // paths back with FromUTF8) - only the file *content* is a separate
    // concern here, and a new rule file starts empty.
    const std::string file_path =
        (std::filesystem::path(settings_dir) / name.ToStdString(wxConvUTF8)).string();

    if (std::filesystem::exists(std::filesystem::path(file_path), fs_ec))
    {
        wxMessageBox(
            wxString::Format("A file already exists:\n%s", file_path),
            "Create rule", wxOK | wxICON_WARNING, this
        );
        return;
    }

    {
        std::ofstream out(file_path,
            std::ios::out | std::ios::binary | std::ios::trunc);
        if (!out)
        {
            wxMessageBox(
                wxString::Format("Failed to create file:\n%s", file_path),
                "Create rule", wxOK | wxICON_ERROR, this
            );
            return;
        }
        // No content: a new rule starts blank; edit and save it in the
        // editor tab (the empty file also never matches any active rules
        // in the Rules-tree check-mark comparison).
    }

    // Re-root the Rules sidebar tree so the new file shows up immediately
    if (m_settings_tree)
        m_settings_tree->SetRootPath(wxString::FromUTF8(settings_dir));

    SetStatusText(wxString::Format("Rule created: %s", wxString::FromUTF8(file_path)));

    if (open_in_editor->GetValue())
        OpenEditorTab(wxString::FromUTF8(file_path));
}

void MainFrame::OnRulesTreeDoubleClicked(wxTreeEvent &event)
{
    // Shared by the Rules and Skills trees (both per-instance bound): pick
    // whichever tree raised the event - item ids are tree-local, so the
    // item must always be resolved against its own tree.
    auto *tree = dynamic_cast<ProjectTreeCtrl *>(event.GetEventObject());
    if (!tree)
        return;

    wxTreeItemId item = event.GetItem();
    if (!item.IsOk())
        return;

    // Only file activations open the editor; double-clicking a folder just
    // toggles its expansion (default tree behavior via event.Skip()).
    if (tree->IsItemDir(item))
    {
        event.Skip();
        return;
    }

    const wxString path = tree->GetItemPath(item);
    if (path.IsEmpty())
        return;

    OpenEditorTab(path);
    event.Skip();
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

    // Spurious event during shutdown: UnInit() destroys the panes and
    // that fires a final page-changed whose handlers would web out into
    // the trees/tabs being destroyed (use-after-free, the crash showed
    // up inside ProjectTreeCtrl::SetMarkedPaths()). No is safe now.
    if (m_shutting_down)
        return;

    // Unmodified editor tabs may have been changed on disk elsewhere (e.g.
    // by the agent's own file tools) - pick the fresh bytes up on switch.
    RefreshEditorTabsFromDisk();

    DialogueTab *tab = GetActiveDialogueTab();
    if (tab && m_tool_bar)
        m_tool_bar->ToggleTool(ID_ToggleReasoning, tab->IsReasoningVisible());

    // Rule files may have changed while an editor tab was in front (saved
    // by this GUI or edited outside): drop the content cache so the Rules
    // mark below re-scans the files instead of trusting stale comparisons.
    m_last_rules_cache.clear();

    // The check marks in the Models / Rules trees follow the active tab as
    // well
    RefreshTreeMarks();
}

} // namespace gui
