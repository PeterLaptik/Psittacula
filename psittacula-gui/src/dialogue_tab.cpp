#include "dialogue_tab.h"
#include "markdown_renderer.h"

#include "working_dir.h"
#include "model.h"

#include <wx/html/htmlwin.h>
#include <wx/textctrl.h>
#include <wx/font.h>
#include <wx/button.h>
#include <wx/panel.h>
#include <wx/splitter.h>
#include <wx/config.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/msgdlg.h>
#include <wx/thread.h>
#include <wx/datetime.h>
#include <wx/timer.h>
#include <wx/aui/auibook.h>

#include <fstream>
#include <future>
#include <mutex>

namespace gui {

namespace {

    // Only one AiClient can stream to the process-wide console:: receiver
    // at a time (see console_writer.h / set_up_console()); this guards
    // that across every open DialogueTab.
    std::atomic<bool> g_any_query_running{false};

    // Escapes Markdown-significant text coming from the agent/tools so it
    // renders as plain text rather than being (mis)interpreted as Markdown
    // syntax. Code fences/backticks already used by the model's own
    // Markdown are left as-is: this is only applied to origins that are
    // not meant to carry Markdown (status/system lines), kept intentionally
    // minimal - most agent output is itself well-formed Markdown.
    wxString EscapeForMarkdown(const wxString &text)
    {
        wxString out = text;
        out.Replace("&", "&amp;");
        out.Replace("<", "&lt;");
        out.Replace(">", "&gt;");
        return out;
    }

    // UTF-8 bytes of an em dash, joining the base tab label and the connected
    // model's name in the tab caption ("Dialogue 2 - my-model"). Built via a
    // FromUTF8 escape (see GetTabTitle()) rather than a literal non-ASCII
    // character, so the caption does not depend on the source file's or the
    // compiler's runtime encoding.
    const char kEmDashUtf8[] = "\xE2\x80\x94";

} // namespace

void DialogueTab::UpdateTextSizes()
{
    // History: the base font of the wxHTML renderer. The stylesheet's
    // body{font-size:...} rule is only a best-effort hint (wxHTML's CSS
    // support is minimal and not guaranteed); SetStandardFonts() is the
    // renderer's own, reliable knob for the same value, so both paths
    // agree on the size. Has to be (re)applied before the re-render.
    // (Also works while render suppression is active - the guard inside
    // RenderHistory() re-delivers the new size with the next render.)
    m_history->SetStandardFonts(DialogueFontSizePt());
    RenderHistory();

    // Input box: rebuild its font with the new effective size
    wxFont input_font = m_input->GetFont();
    input_font.SetPointSize(DialogueFontSizePt());
    m_input->SetFont(input_font);

    // The confirm overlay's caption follows along (a child wxStaticText
    // of the panel; the panel itself is created lazily and may be absent)
    if (m_confirm_panel)
    {
        for (wxWindow *child : m_confirm_panel->GetChildren())
        {
            if (auto *caption = dynamic_cast<wxStaticText *>(child))
            {
                wxFont caption_font = caption->GetFont();
                caption_font.SetPointSize(DialogueFontSizePt());
                caption->SetFont(caption_font);
                caption->Refresh();
            }
        }
    }
}

void DialogueTab::ApplyZoom()
{
    // MainFrame's zoom handlers push the persisted size into every open
    // tab (this method), so no fan-out callback is needed here.
    UpdateTextSizes();
}

wxString DialogueTab::DescribeZoom()
{
    const int delta = GetDialogueFontSizeDelta();
    if (delta == kDefaultDialogueFontSizeDelta)
        return wxString::Format("%d pt", DialogueFontSizePt());

    return wxString::Format(
        "%d pt (delta %d%s)",
        DialogueFontSizePt(), delta,
        delta == kMinDialogueFontSizeDelta ? ", min" :
        delta == kMaxDialogueFontSizeDelta ? ", max" : ""
    );
}

DialogueTab::DialogueTab(wxWindow *parent, const wxString &label)
    : wxPanel(parent, wxID_ANY), m_base_label(label)
{
    BuildUi(label);
    UpdateTextSizes();
}

// RAII guard for bulk history updates (dialogue restore, compression,
// etc.): suppresses the per-write wxHtmlWindow re-render performed by
// WriteLine()/Write() and triggers a single re-render in its destructor.
// Nesting-safe: suppression is a depth counter, the render fires once the
// outermost guard dies.
struct DialogueTab::ScopedHistoryRenderSuspension
{
    explicit ScopedHistoryRenderSuspension(DialogueTab *tab)
        : m_tab(tab)
    {
        m_tab->SuspendHistoryRender();
    }

    ~ScopedHistoryRenderSuspension()
    {
        m_tab->ResumeHistoryRender();
    }

    ScopedHistoryRenderSuspension(const ScopedHistoryRenderSuspension &) = delete;
    ScopedHistoryRenderSuspension &operator=(const ScopedHistoryRenderSuspension &) = delete;

    DialogueTab *m_tab;
};

DialogueTab::~DialogueTab()
{
    // Tell MainFrame first, while 'this' is still fully alive: it drops its
    // model-changed callback so nothing journeys back into this tab
    // afterwards.
    m_callback_destroying = true;
    if (m_model_changed_callback)
        m_model_changed_callback();

    if (m_client)
        m_client->CancelRequest();

    if (m_query_thread.joinable())
    {
        if (m_client)
            m_client->CancelRequest();
        m_query_thread.join();
    }

    // Stop the deferred-render timer before the window dies; a timer
    // event after destruction would touch freed members.
    m_throttle_timer.Stop();

    // Deny a pending AskConfirm() before joining the worker thread:
    // QueryWorker()'s join would otherwise wait on a worker parked in the
    // confirm future. (Also takes the confirmation panel, a child window,
    // down with the tab.)
    if (m_confirm_visible)
        FinishConfirm(false);

    ReleaseQueryLock();
}

void DialogueTab::BuildUi(const wxString &label)
{
    // Root layout: one vertical splitter - the history view in the upper
    // pane, the status line + input row in the lower one. Dragging the
    // sash resizes the input box; the sash gravity keeps the input height
    // steady while the tab itself is resized (the extra/lost space goes to
    // the history view).
    m_splitter = new wxSplitterWindow(
        this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
        wxSP_LIVE_UPDATE | wxSP_3DSASH
    );
    m_splitter->SetMinimumPaneSize(kMinInputHeight); // keeps the input pane usable
    // Sash gravity 1.0: when the tab itself is resized, the whole size
    // delta goes to the first (history) pane - the sash keeps its distance
    // from the bottom edge, so the input box keeps its height.
    m_splitter->SetSashGravity(1.0);

    // History view: renders the accumulated dialogue as Markdown -> HTML
    // (see markdown_renderer.h)
    m_history = new wxHtmlWindow(
        m_splitter, wxID_ANY,
        wxDefaultPosition, wxDefaultSize,
        wxHW_SCROLLBAR_AUTO
    );

    m_markdown_source = wxString::Format(
        "_[%s] New dialogue. Type a message below and press Enter or Send._\n", label
    );
    RenderHistory();

    // Lower pane: status line above the input row
    wxPanel *input_pane = new wxPanel(m_splitter, wxID_ANY);

    // Status line: context usage / token stats (RefreshStatus), shown
    // above the input box
    m_status_label = new wxStaticText(input_pane, wxID_ANY, wxEmptyString);

    // The default (-1) height is replaced by the splitter below: the input
    // box grows/shrinks with the sash, and its saved size is restored here
    m_input = new wxTextCtrl(
        input_pane, wxID_ANY, wxEmptyString,
        wxDefaultPosition, wxDefaultSize,
        wxTE_MULTILINE | wxTE_PROCESS_ENTER | wxTE_PROCESS_TAB
    );
    m_input->SetHint("Type a message... (Ctrl+Enter to send)");

    // Dialogue text size: the same point size the history view renders
    // with (system default GUI font + the persisted zoom delta; see
    // DialogueFontSizePt() in markdown_renderer.h and ApplyZoom()).
    wxFont input_font = m_input->GetFont();
    input_font.SetPointSize(DialogueFontSizePt());
    m_input->SetFont(input_font);

    m_send_button = new wxButton(input_pane, wxID_ANY, "Send");
    m_stop_button = new wxButton(input_pane, wxID_ANY, "Stop");
    m_stop_button->Enable(false);
    m_clear_button = new wxButton(input_pane, wxID_ANY, "Clear");
    m_compress_button = new wxButton(input_pane, wxID_ANY, "Compress");

    wxBoxSizer *buttons_sizer = new wxBoxSizer(wxVERTICAL);
    buttons_sizer->Add(m_send_button, 0, wxEXPAND | wxBOTTOM, 4);
    buttons_sizer->Add(m_stop_button, 0, wxEXPAND | wxBOTTOM, 10);
    buttons_sizer->Add(m_clear_button, 0, wxEXPAND | wxBOTTOM, 4);
    buttons_sizer->Add(m_compress_button, 0, wxEXPAND);

    wxBoxSizer *input_sizer = new wxBoxSizer(wxHORIZONTAL);
    input_sizer->Add(m_input, 1, wxEXPAND | wxRIGHT, 4);
    input_sizer->Add(buttons_sizer, 0, wxEXPAND);

    wxBoxSizer *pane_sizer = new wxBoxSizer(wxVERTICAL);
    pane_sizer->Add(m_status_label, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 4);
    pane_sizer->Add(input_sizer, 1, wxEXPAND | wxALL, 4);
    input_pane->SetSizer(pane_sizer);

    // Split and size the input pane: a *negative* sash position passed to
    // SplitHorizontally() means "height of the lower pane" - so the input
    // pane gets exactly the persisted (clamped) or default height, with no
    // manual sash math needed.
    m_splitter->SplitHorizontally(m_history, input_pane, -LoadSplitPosition());

    wxBoxSizer *sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(m_splitter, 1, wxEXPAND | wxALL, 4);
    SetSizer(sizer);

    m_send_button->Bind(wxEVT_BUTTON, &DialogueTab::OnSendClicked, this);
    m_stop_button->Bind(wxEVT_BUTTON, &DialogueTab::OnStopClicked, this);
    m_clear_button->Bind(wxEVT_BUTTON, &DialogueTab::OnClearClicked, this);
    m_compress_button->Bind(wxEVT_BUTTON, &DialogueTab::OnCompressClicked, this);
    m_input->Bind(wxEVT_KEY_DOWN, &DialogueTab::OnInputKeyDown, this);

    // While an AskConfirm() panel is shown over the input pane, Stop
    // denies the pending action (and stops the query) instead of leaving
    // the worker thread parked forever on the confirm's future.
    m_stop_button->Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent &event) {
        event.Enable(m_query_running.load());
    });

    // One-shot deferred render for the streamed-text coalescing window
    // (see ScheduleStreamedRender()); before the initial RenderHistory()
    // so any state reset there is delivered with the timer owned.
    m_throttle_timer.SetOwner(this);
    m_throttle_timer.Bind(wxEVT_TIMER, &DialogueTab::OnThrottleTimer, this);

    m_splitter->Bind(wxEVT_SPLITTER_SASH_POS_CHANGED, &DialogueTab::OnSplitterSashChanged, this);
    m_splitter->Bind(wxEVT_SPLITTER_DOUBLECLICKED, &DialogueTab::OnSplitterDoubleClick, this);
}

void DialogueTab::OnSplitterSashChanged(wxSplitterEvent &event)
{
    event.Skip();

    if (!m_splitter)
        return;

    SaveSplitPosition();
}

void DialogueTab::OnSplitterDoubleClick(wxSplitterEvent &event)
{
    // Double-clicking the sash restores the default input-box height
    // (instead of wx's default collapse/open behavior, which would leave
    // this tab without a usable input).
    event.Skip();

    if (!m_splitter)
        return;

    // Negative SetSashPosition... not an option; the position counts from
    // the top, so: pos = total - sash size - desired lower-pane height
    m_splitter->SetSashPosition(
        m_splitter->GetClientSize().GetHeight() - m_splitter->GetSashSize() - kDefaultInputHeight);
    SaveSplitPosition();
}

void DialogueTab::SaveSplitPosition() const
{
    if (!m_splitter)
        return;

    const int input_height =
        m_splitter->GetClientSize().GetHeight() - m_splitter->GetSashSize() - m_splitter->GetSashPosition();
    if (input_height < 0)
        return; // transient geometry during construction/teardown

    wxConfigBase *config = wxConfigBase::Get();
    if (!config)
        return;

    config->Write("DialogueTab_InputHeight", input_height);
    config->Flush();
}

int DialogueTab::LoadSplitPosition()
{
    wxConfigBase *config = wxConfigBase::Get(false);
    if (!config)
        return kDefaultInputHeight;

    const int stored = config->ReadLong("DialogueTab_InputHeight", kDefaultInputHeight);
    if (stored < kMinInputHeight || stored > kMaxInputHeight)
        return kDefaultInputHeight;

    return stored;
}

void DialogueTab::EnsureClient()
{
    if (m_client)
        return;

    WorkingDir &working_dir = WorkingDir::GetInstance();
    working_dir.UpdateModels();
    const std::vector<std::string> &models = working_dir.GetModelsList();

    if (models.empty())
    {
        AppendOrigin(
            "No model connections found. Use the \"Models\" sidebar tab / "
            "create a *.txt connection file in the models directory, "
            "then open a new dialogue tab.\n",
            console::TextOrigin::error
        );
        CloseOpenSpan();
        RenderHistory();
        return;
    }

    ConnectModel(wxString::FromUTF8(models.front()));
}

void DialogueTab::ConnectModel(const wxString &model_file_path)
{
    try
    {
        Model model = Model::FromFile(model_file_path.ToStdString());
        std::unique_ptr<AiClient> client = model.GetClient();
        client->SetLog(true);

        // Only commit once everything above succeeded without throwing
        m_client = std::move(client);
        m_model_file_path = model_file_path;

        // Tab caption ("Dialogue N - <model>"): only set on success, so a
        // failed re-connect keeps the previous model's name in the title
        // (the previously connected client/model remain active in that case).
        m_model_display_name = wxString::FromUTF8(model.GetName());
        NotifyModelChanged(); // MainFrame re-badges the Models tree
        UpdateNotebookPageTitle(); // new caption into the dialogue notebook

        AppendOrigin(
            wxString::Format("Connected model: **%s** (`%s`)\n", model.GetName(), model.GetHost()).ToStdString(wxConvUTF8),
            console::TextOrigin::system
        );
    }
    catch (const std::exception &e)
    {
        AppendOrigin(
            wxString::Format("Failed to load model connection '%s': %s\n", model_file_path, e.what()).ToStdString(wxConvUTF8),
            console::TextOrigin::error
        );
    }
    catch (...)
    {
        AppendOrigin(
            wxString::Format("Failed to load model connection '%s': unknown error\n", model_file_path).ToStdString(wxConvUTF8),
            console::TextOrigin::error
        );
    }

    CloseOpenSpan();
    RenderHistory();
}

wxString DialogueTab::GetTabTitle() const
{
    if (m_model_display_name.IsEmpty())
        return m_base_label;

    // "Dialogue N - my-model" (em dash, UTF-8-decoded; see kEmDashUtf8)
    return m_base_label + wxString::FromUTF8(kEmDashUtf8) + m_model_display_name;
}

std::string DialogueTab::GetAgentRules() const
{
    return m_client ? m_client->GetAgentRules() : std::string();
}

void DialogueTab::UpdateNotebookPageTitle()
{
    // A DialogueTab is created directly on the notebook it lives in, so the
    // owning wxAuiNotebook is somewhere along the parent chain (wxAUI may
    // insert intermediate host windows); find it dynamically and push the
    // caption into the matching page. Cleared out silently if there is no
    // such notebook (defensive: the tab is usable without a notebook too).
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

void DialogueTab::SetModelFile(const wxString &model_file_path)
{
    if (m_query_running.load())
    {
        wxMessageBox(
            "A query is currently running in this tab; stop it before switching models.",
            "Psittacula", wxOK | wxICON_WARNING, this
        );
        return;
    }

    ConnectModel(model_file_path);
}

void DialogueTab::ConnectDefaultModel()
{
    // Only meaningful while the tab is still disconnected: a later "Set
    // model" switch must not be undone by this call, and a running query
    // means the tab owns a client already.
    if (m_client || m_query_running.load())
        return;

    // No model connections yet: stay silent (the lazy send-time path keeps
    // its explanatory message) instead of pre-populating a brand-new tab
    // with the "No model connections found" error banner.
    WorkingDir &working_dir = WorkingDir::GetInstance();
    working_dir.UpdateModels();
    if (working_dir.GetModelsList().empty())
        return;

    EnsureClient();
}

void DialogueTab::SetRuleFile(const wxString &rule_file_path)
{
    if (m_query_running.load())
    {
        wxMessageBox(
            "A query is currently running in this tab; stop it before changing rules.",
            "Psittacula", wxOK | wxICON_WARNING, this
        );
        return;
    }

    if (!m_client)
    {
        wxMessageBox(
            "No active model connection in this tab yet; connect a model first "
            "(send a message or use the Models tab's \"Set model\").",
            "Psittacula", wxOK | wxICON_WARNING, this
        );
        return;
    }

    std::ifstream in(rule_file_path.ToStdString(), std::ios::in | std::ios::binary);
    if (!in)
    {
        wxMessageBox(
            wxString::Format("Failed to open rule file for reading:\n%s", rule_file_path),
            "Psittacula", wxOK | wxICON_ERROR, this
        );
        return;
    }

    std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();

    // The same engine path as the TUI's /rules command: the file's bytes
    // replace the system message in the request body (DefaultRuleProvider
    // feeds a fresh client the very same kind of opaque bytes, so no
    // conversion happens here either). Not autosaved (matching the TUI:
    // AiClient::SetAgentRules() does not trigger the dialogue log write) -
    // the change rides along with the next turn's autosave.
    console::set_up_console(this);
    m_client->SetAgentRules(content);
    if (console::get_current_receiver() == this)
        console::set_up_console(nullptr);

    NotifyModelChanged(); // MainFrame re-badges the Rules tree

    AppendOrigin(
        wxString::Format("Agent rules loaded: %s\n", rule_file_path).ToStdString(wxConvUTF8),
        console::TextOrigin::system
    );
    CloseOpenSpan();
    RenderHistory();
}

void DialogueTab::OpenDialogueFile(const wxString &file_path)
{
    if (m_query_running.load())
    {
        wxMessageBox(
            "A query is currently running in this tab; stop it before opening a dialogue.",
            "Psittacula", wxOK | wxICON_WARNING, this
        );
        return;
    }

    EnsureClient();
    if (!m_client)
        return;

    std::ifstream in(file_path.ToStdString(), std::ios::in | std::ios::binary);
    if (!in)
    {
        wxMessageBox(
            wxString::Format("Failed to open file for reading:\n%s", file_path),
            "Psittacula", wxOK | wxICON_ERROR, this
        );
        return;
    }

    std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();

    // Mirrors psittacula-tui's "restore" command: reset the view/log
    // position, then let AiClient re-parse the JSON body. Console output
    // produced while parsing (one line per restored message, plus any
    // parse errors) arrives through WriteLine()/Write() as usual.
    Clear();
    {
        // Suppress per-line history re-rendering: restoring replays every
        // message (plus a splitter line per message) through WriteLine()
        // inline on this GUI thread; without suppression each one runs a
        // full wxHtmlWindow::SetPage() and the window is frozen for the
        // entire load on large dialogues. One render at the end instead.
        ScopedHistoryRenderSuspension no_render(this);
        console::set_up_console(this);
        m_client->RestoreDialogueFrom(content);
        if (console::get_current_receiver() == this)
            console::set_up_console(nullptr);
    }

    // The restored dialogue carries its own system message: the rule file
    // matching the new agent rules (possibly none) has to be re-derived
    NotifyModelChanged();

    AppendOrigin(
        wxString::Format("Dialogue restored from: %s\n", file_path).ToStdString(wxConvUTF8),
        console::TextOrigin::system
    );
    CloseOpenSpan();
    RenderHistory();
}

void DialogueTab::SaveDialogueFile(const wxString &file_path)
{
    if (!m_client)
    {
        wxMessageBox(
            "No active model connection in this tab yet; send a message first.",
            "Psittacula", wxOK | wxICON_WARNING, this
        );
        return;
    }

    std::string body = m_client->GetDialogueBody();

    std::ofstream out(file_path.ToStdString(), std::ios::out | std::ios::trunc | std::ios::binary);
    if (!out)
    {
        wxMessageBox(
            wxString::Format("Failed to open file for writing:\n%s", file_path),
            "Psittacula", wxOK | wxICON_ERROR, this
        );
        return;
    }

    out << body;
    out.close();

    AppendOrigin(
        wxString::Format("Dialogue saved to: %s\n", file_path).ToStdString(wxConvUTF8),
        console::TextOrigin::system
    );
    CloseOpenSpan();
    RenderHistory();
}

void DialogueTab::ExportDialogueFile(const wxString &file_path)
{
    std::ofstream out(file_path.ToStdString(), std::ios::out | std::ios::trunc | std::ios::binary);
    if (!out)
    {
        wxMessageBox(
            wxString::Format("Failed to open file for writing:\n%s", file_path),
            "Psittacula", wxOK | wxICON_ERROR, this
        );
        return;
    }

    out << m_markdown_source.ToUTF8();
    out.close();

    AppendOrigin(
        wxString::Format("Dialogue exported to: %s\n", file_path).ToStdString(wxConvUTF8),
        console::TextOrigin::system
    );
    CloseOpenSpan();
    RenderHistory();
}

void DialogueTab::SetModelChangedCallback(const std::function<void()> &callback)
{
    m_model_changed_callback = callback;
}

void DialogueTab::NotifyModelChanged()
{
    if (!m_callback_destroying && m_model_changed_callback)
        m_model_changed_callback();
}

void DialogueTab::SetReasoningVisible(bool visible)
{
    if (m_show_reasoning == visible)
        return;

    m_show_reasoning = visible;
    RenderHistory();
}

void DialogueTab::ClearContext()
{
    if (m_query_running.load() || g_any_query_running.load())
    {
        wxMessageBox(
            "A query is running; stop it before clearing the context.",
            "Psittacula", wxOK | wxICON_WARNING, this
        );
        return;
    }

    if (!m_client)
    {
        wxMessageBox(
            "No active model connection in this tab yet; nothing to clear.",
            "Psittacula", wxOK | wxICON_WARNING, this
        );
        return;
    }

    if (wxMessageBox(
            "Clear this dialogue's context? The conversation history view will be reset.",
            "Clear context", wxYES_NO | wxICON_QUESTION, this
        ) != wxYES)
    {
        return;
    }

    try
    {
        console::set_up_console(this); // ClearContext() calls console::clear()
        m_client->ClearContext();

        m_markdown_source = "_[Context cleared]_\n";
        m_span_open = false;
        m_current_origin = console::TextOrigin::normal;
        m_status_label->SetLabel(wxEmptyString);

        AppendOrigin("Context cleared.\n", console::TextOrigin::system);
        CloseOpenSpan();
        RenderHistory();
    }
    catch (const std::exception &e)
    {
        wxMessageBox(
            wxString::Format("Failed to clear context: %s", e.what()),
            "Psittacula", wxOK | wxICON_ERROR, this
        );
    }
}

void DialogueTab::CompressContext()
{
    if (m_query_running.load() || g_any_query_running.load())
    {
        wxMessageBox(
            "A query is running; stop it before compressing the context.",
            "Psittacula", wxOK | wxICON_WARNING, this
        );
        return;
    }

    if (!m_client)
    {
        wxMessageBox(
            "No active model connection in this tab yet; send a message first.",
            "Psittacula", wxOK | wxICON_WARNING, this
        );
        return;
    }

    if (wxMessageBox(
            "Compress this dialogue's context?\n\n"
            "Older history is summarized by the model into a compact summary "
            "(keeping the last messages in full). This sends a request to the "
            "model and may take a while - do not interrupt it.",
            "Compress context", wxYES_NO | wxICON_QUESTION, this
        ) != wxYES)
    {
        return;
    }

    if (!TryStartQuery([this]() {
        m_client->CompressContext();
    }))
    {
        return;
    }

    // Visual separation from the previous exchange; CompressContext()'s own
    // streaming output ("Compressing context..." / "Interrupted..."/"Error:")
    // arrives through this TextReceiver on the worker thread. Appending the
    // separator here - after the worker thread is already running - still
    // keeps it ahead of the streamed text in the rendered view: the worker's
    // console output is marshaled back via CallAfter(), which only executes
    // after the current (GUI-thread) event handler has returned.
    m_markdown_source << "\n\n---\n";
}

void DialogueTab::AppendInputLine(const wxString &line)
{
    if (line.IsEmpty())
        return;

    wxString current = m_input->GetValue();
    if (!current.IsEmpty() && !current.EndsWith("\n"))
        current << "\n";

    current << line;
    m_input->SetValue(current);

    // Put the caret at the end so the user can keep typing right away
    m_input->SetInsertionPointEnd();
    m_input->SetFocus();
}

void DialogueTab::OnSendClicked(wxCommandEvent &)
{
    SendCurrentInput();
}

void DialogueTab::OnStopClicked(wxCommandEvent &)
{
    // A query parked in AskConfirm() only unblocks when its promise is
    // resolved: deny the pending action first, so CancelRequest() (which
    // interrupts the network/LLM part of the turn) is not left racing a
    // worker thread that is still waiting inside the confirm future.
    if (m_confirm_visible)
        FinishConfirm(false);

    if (m_client)
        m_client->CancelRequest();
}

void DialogueTab::OnClearClicked(wxCommandEvent &)
{
    ClearContext();
}

void DialogueTab::OnCompressClicked(wxCommandEvent &)
{
    CompressContext();
}

void DialogueTab::OnInputKeyDown(wxKeyEvent &event)
{
    if (event.GetKeyCode() == WXK_RETURN && event.GetModifiers() == wxMOD_CONTROL)
        SendCurrentInput();
    else
        event.Skip();
}

void DialogueTab::SendCurrentInput()
{
    wxString text = m_input->GetValue();
    text.Trim(true);
    text.Trim(false);
    if (text.IsEmpty())
        return;

    if (m_query_running.load() || g_any_query_running.load())
    {
        wxMessageBox(
            "A query is already running (in this tab or another dialogue tab). "
            "Press Stop or wait for it to finish before sending a new message.",
            "Psittacula", wxOK | wxICON_WARNING, this
        );
        return;
    }

    EnsureClient();
    if (!m_client)
        return;

    // The engine (AiClient -> DialogueBody/utf8::Sanitize/JSON/HTTP) and this
    // class's own display path (AppendOrigin -> FromUTF8) both expect UTF-8
    // bytes. Plain ToStdString() converts with the current locale encoding
    // (wxConvLibc: the ANSI code page, e.g. CP1251 on a Russian Windows),
    // which mangles any non-ASCII message the user typed - so every
    // conversion carrying message/system text must explicitly use UTF-8
    // (file *paths* below keep plain ToStdString(), since the C++ runtime's
    // narrow file APIs expect exactly that encoding on Windows).
    m_markdown_source << "\n\n---\n";
    AppendOrigin(EscapeForMarkdown(text).ToStdString(wxConvUTF8), console::TextOrigin::normal);
    CloseOpenSpan();
    // Visual separation so the user's message stands out from the
    // model's reply that follows
    m_markdown_source << "\n\n---\n";
    RenderHistory();

    m_input->Clear();

    TrySend(text.ToStdString(wxConvUTF8));
}

void DialogueTab::TrySend(const std::string &message)
{
    TryStartQuery([this, message]() {
        m_client->SendUserMessage(message);
    });
}

/// Starts 'action' on a worker thread, if no query is already running
/// (in this tab, or - due to the single console:: receiver - in any other
/// dialogue tab). Returns false without side effects otherwise.
bool DialogueTab::TryStartQuery(const std::function<void()> &action)
{
    if (m_query_running.load() || g_any_query_running.load())
    {
        wxMessageBox(
            "A query is already running (in this tab or another dialogue tab). "
            "Press Stop or wait for it to finish first.",
            "Psittacula", wxOK | wxICON_WARNING, this
        );
        return false;
    }

    g_any_query_running.store(true);
    m_query_running.store(true);

    console::set_up_console(this);
    SetInputEnabled(false);

    m_query_thread = std::thread(&DialogueTab::QueryWorker, this, action);
    return true;
}

void DialogueTab::QueryWorker(const std::function<void()> &action)
{
    wxString error_message;
    try
    {
        action();
    }
    catch (const std::exception &e)
    {
        error_message = wxString::Format("Error: %s", e.what());
    }
    catch (...)
    {
        error_message = "Error: unknown failure";
    }

    CallAfter(&DialogueTab::OnQueryFinished, error_message);
}

void DialogueTab::OnQueryFinished(const wxString &error_message)
{
    if (m_query_thread.joinable())
        m_query_thread.join();

    if (!error_message.IsEmpty())
        AppendOrigin(error_message.ToStdString(), console::TextOrigin::error);

    // End of turn: close any dangling <span> left open by the last
    // streamed chunk (e.g. a query cancelled mid-reasoning) so the
    // Markdown source stays well-formed for the next turn.
    CloseOpenSpan();
    m_markdown_source << "\n";
    RenderHistory();

    // Drop any pending throttled render and the coverage stamp: the
    // render above is the current truth, and the *next* turn's first
    // streamed chunk must paint immediately rather than being assumed
    // covered by a stamp that outlived its own turn.
    m_throttle_timer.Stop();
    m_last_render_valid = false;

    ReleaseQueryLock();

    // Decorations that skipped mid-query refreshes (the Rules-tree check
    // mark) catch up now that the client's dialogue state is quiescent
    NotifyModelChanged();

    SetInputEnabled(true);
    m_input->SetFocus();
}

void DialogueTab::ReleaseQueryLock()
{
    if (!m_query_running.exchange(false))
        return;

    g_any_query_running.store(false);

    // Only clear the global receiver if it is still us: another tab may
    // have already taken over (should not normally happen since only one
    // query can run at a time, but this keeps it defensive)
    if (console::get_current_receiver() == this)
        console::set_up_console(nullptr);
}

void DialogueTab::SetInputEnabled(bool enabled)
{
    m_send_button->Enable(enabled);
    m_stop_button->Enable(!enabled);
    m_input->Enable(enabled);
}

// ---------------------------------------------------------------------
// console::TextReceiver
// ---------------------------------------------------------------------

void DialogueTab::WriteLine(const std::string &message, console::TextOrigin origin)
{
    // Most callers are the worker thread (AiClient::SendUserMessage()'s
    // streaming loop), which must marshal onto the GUI thread via
    // CallAfter(); but OpenDialogueFile() calls into RestoreDialogueFrom()
    // (and therefore into this TextReceiver) directly from the GUI thread,
    // where CallAfter()-deferring would reorder it after the caller's own
    // immediately-following AppendOrigin()/RenderHistory() calls. Run
    // inline when already on the GUI thread, defer otherwise.
    auto action = [this, message, origin]() {
        AppendOrigin(message + "\n", origin);
        // WriteLine() is always a complete, discrete line (unlike Write(),
        // which streams many small same-origin chunks that should stay
        // concatenated) - close its <span> right away so it never merges
        // with an unrelated chunk that happens to share the same origin.
        CloseOpenSpan();
        // Throttled: a full SetPage() per streamed line would freeze the
        // UI (see ScheduleStreamedRender()); one render coalesces the
        // burst, OnQueryFinished() re-renders after the turn regardless.
        if (origin != console::TextOrigin::reasoning && !m_show_reasoning)
            ScheduleStreamedRender();
    };

    if (wxThread::IsMain())
        action();
    else
        CallAfter(action);
}

void DialogueTab::Write(const std::string &message, console::TextOrigin origin)
{
    auto action = [this, message, origin]() {
        AppendOrigin(message, origin);
        // Throttled exactly like WriteLine(): streamed chunks arrive one
        // at a time via CallAfter(), a per-chunk full re-render of the
        // growing Markdown history stalls the whole interface.
        if(origin != console::TextOrigin::reasoning && !m_show_reasoning)
            ScheduleStreamedRender();
    };

    if (wxThread::IsMain())
        action();
    else
        CallAfter(action);
}

void DialogueTab::RefreshStatus(const std::string &message)
{
    auto action = [this, message]() {
        m_status_label->SetLabel(wxString::FromUTF8(message));
    };

    if (wxThread::IsMain())
        action();
    else
        CallAfter(action);
}

void DialogueTab::Clear()
{
    auto action = [this]() {
        m_markdown_source.Clear();
        m_span_open = false;
        m_current_origin = console::TextOrigin::normal;
        RenderHistory();
    };

    if (wxThread::IsMain())
        action();
    else
        CallAfter(action);
}

void DialogueTab::Flush()
{
    // Nothing to do: wxHtmlWindow::SetPage() is already a full (re)render.
}

void DialogueTab::MoveSpinner()
{
    // No spinner widget in the GUI (unlike the TUI); the "Stop" button /
    // status line take over that role. Nothing to do.
}

bool DialogueTab::AskConfirm(const std::string &message)
{
    // Called from the worker thread (AiClientImpl -> tool execution).
    // Rather than a modal wxMessageBox, a non-modal confirmation panel is
    // shown over the input pane (in-place choice, see BuildConfirmPanel());
    // the worker thread still blocks on a future until the user answers,
    // so no engine-side changes are needed.
    auto promise = std::make_shared<std::promise<bool>>();
    std::future<bool> future = promise->get_future();

    wxString wx_message = wxString::FromUTF8(message);

    CallAfter([this, wx_message, promise]() {
        // A still-queued hop arriving after the wait was already denied
        // (Stop / tab close): deny immediately instead of resurrecting a
        // panel for an action the user has already cancelled.
        if (m_confirm_visible || !m_query_running.load())
        {
            promise->set_value(false);
            return;
        }

        if (!m_confirm_panel)
            BuildConfirmPanel();

        ShowConfirmPanel(wx_message, promise);
    });

    return future.get();
}

void DialogueTab::BuildConfirmPanel()
{
    // Overlay lives on the splitter's lower pane (covers the status line +
    // input row while visible). Built lazily at the first AskConfirm() (by
    // which time BuildUi() has run). Sized manually - not in the pane's
    // sizer - so showing/hiding never reflows the pane; pane resizes keep
    // it stretched via OnConfirmPanelResize().
    wxWindow *host = m_status_label->GetParent();

    m_confirm_panel = new wxPanel(host, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxRAISED_BORDER);

    // Bold caption so the request stands out from the streamed history
    wxStaticText *caption = new wxStaticText(m_confirm_panel, wxID_ANY, "Confirm the action?");
    wxFont caption_font = caption->GetFont();
    caption_font.SetWeight(wxFONTWEIGHT_BOLD);
    caption->SetFont(caption_font);

    // Readonly: the action text comes from the tool (run_command's shell
    // command, web_fetch's method/URL); it is editable nowhere.
    m_confirm_text = new wxTextCtrl(
        m_confirm_panel, wxID_ANY, wxEmptyString,
        wxDefaultPosition, wxDefaultSize,
        wxTE_MULTILINE | wxTE_READONLY
    );

    // wxBU_EXACTFIT: shrink the buttons to just fit their label (standard
    // height, no extra themed padding around it)
    m_confirm_yes_button = new wxButton(m_confirm_panel, wxID_ANY, "Confirm", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    m_confirm_no_button = new wxButton(m_confirm_panel, wxID_ANY, "Dismiss", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);

    // One compact bottom row: the bold prompt on the left, the shrunken
    // action buttons on the right - the height freed this way goes to the
    // text box (which is the only expanding element of the overlay).
    wxBoxSizer *bottom_sizer = new wxBoxSizer(wxHORIZONTAL);
    bottom_sizer->Add(caption, 1, wxALIGN_CENTER_VERTICAL);
    bottom_sizer->Add(m_confirm_no_button, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
    bottom_sizer->Add(m_confirm_yes_button, 0, wxALIGN_CENTER_VERTICAL);

    wxBoxSizer *sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(m_confirm_text, 1, wxEXPAND | wxALL, 4);
    sizer->Add(bottom_sizer, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);
    m_confirm_panel->SetSizer(sizer);

    // Shortcuts: Ctrl+Enter confirms, Esc denies
    m_confirm_yes_button->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { FinishConfirm(true); });
    m_confirm_no_button->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { FinishConfirm(false); });
    m_confirm_text->Bind(wxEVT_KEY_DOWN, [this](wxKeyEvent &event) {
        if (event.GetKeyCode() == WXK_RETURN && event.GetModifiers() == wxMOD_CONTROL)
            FinishConfirm(true);
        else if (event.GetKeyCode() == WXK_ESCAPE)
            FinishConfirm(false);
        else
            event.Skip();
    });

    host->Bind(wxEVT_SIZE, &DialogueTab::OnConfirmPanelResize, this);
}

void DialogueTab::ShowConfirmPanel(const wxString &message, std::shared_ptr<std::promise<bool>> promise)
{
    // The panel covers everything, including the status line - park the
    // live stats in the title bar until the choice is made
    SetLabel(GetTabTitle() + " - Confirm!");

    m_confirm_text->SetValue(message);
    m_confirm_text->SetInsertionPoint(0);

    m_pending_confirm_promise = promise;
    m_confirm_visible = true;

    m_confirm_panel->SetSize(wxRect(wxPoint(0, 0), m_status_label->GetParent()->GetClientSize()));
    m_confirm_panel->Show();
    m_confirm_panel->Raise();
    m_confirm_yes_button->SetFocus();
}

void DialogueTab::FinishConfirm(bool confirmed)
{
    // Stale CallAfter()-queued AskConfirm() requests are rejected on
    // arrival, but double-guard anyway: at most one resolution per shown
    // panel.
    if (!m_confirm_visible)
        return;

    m_confirm_visible = false;
    m_confirm_panel->Hide();
    SetLabel(GetTabTitle());

    m_pending_confirm_promise->set_value(confirmed);
    m_pending_confirm_promise.reset();

    if (!m_query_running.load())
    {
        m_input->SetFocus();
    }
}

void DialogueTab::OnConfirmPanelResize(wxSizeEvent &event)
{
    // Keep the overlay stretched to the whole (input) pane - the panel is
    // managed by manual geometry, not the host's sizer.
    event.Skip();

    if (m_confirm_panel && m_confirm_panel->IsShown())
        m_confirm_panel->SetSize(wxRect(wxPoint(0, 0), event.GetSize()));
}

void DialogueTab::AppendOrigin(const std::string &text, console::TextOrigin origin)
{
    if (text.empty())
        return;

    wxString wx_text = wxString::FromUTF8(text.c_str(), text.size());

    // console::write_splitter() sends a long "-----" line. Plain-text
    // consoles just print it, but in the Markdown source a dash run glued
    // to the line above turns that line into a setext H2 heading (huge
    // font) - DialogueBody::FromJsonString() writes messages and splitters
    // back-to-back exactly like that when restoring a dialogue. Emit a
    // standalone thematic break (blank lines around it) instead: it
    // renders as a horizontal rule and can never become a heading.
    if (origin == console::TextOrigin::splitter)
    {
        CloseOpenSpan();
        m_markdown_source << "\n\n---\n\n";
        m_current_origin = origin;
        return;
    }

    // Non-"normal"/"machine" origins (reasoning, tools, system, error) are
    // wrapped in a <span> with a dedicated CSS class so they are visually
    // distinct from the main dialogue text; see markdown_renderer's style.
    const char *css_class = nullptr;
    switch (origin)
    {
        case console::TextOrigin::reasoning: css_class = "origin-reasoning"; break;
        case console::TextOrigin::tools:     css_class = "origin-tools"; break;
        case console::TextOrigin::error:     css_class = "origin-error"; break;
        case console::TextOrigin::system:    css_class = "origin-system"; break;
        default: break;
    }

    // Streamed text (reasoning/machine content) arrives as many small
    // chunks sharing the same origin. Only close a previously open <span>
    // when the origin actually changes, so consecutive same-origin chunks
    // are concatenated into one continuous run - each chunk becoming its
    // own Markdown block (and therefore its own line) is exactly the bug
    // being fixed here.
    if (origin != m_current_origin)
        CloseOpenSpan();

    if (css_class)
    {
        if (!m_span_open)
        {
            m_markdown_source << "\n<span class=\"" << css_class << "\">";
            m_span_open = true;
        }
        m_markdown_source << EscapeForMarkdown(wx_text);
    }
    else
    {
        CloseOpenSpan();
        m_markdown_source << wx_text;
    }

    m_current_origin = origin;
}

void DialogueTab::CloseOpenSpan()
{
    if (!m_span_open)
        return;

    m_markdown_source << "</span>\n";
    m_span_open = false;
}

void DialogueTab::SuspendHistoryRender()
{
    ++m_suppressed_history_renders;
}

void DialogueTab::ResumeHistoryRender()
{
    if (m_suppressed_history_renders > 0)
        --m_suppressed_history_renders;
    if (m_suppressed_history_renders == 0)
        RenderHistory();
}

void DialogueTab::ScheduleStreamedRender()
{
    // Bulk-update mode: RenderHistory() is suppressed and the RAII guard
    // re-renders once at the end - do not fight it with timer renders.
    if (m_suppressed_history_renders > 0)
        return;

    if (m_last_render_valid)
    {
        const size_t source_len = m_markdown_source.length();
        const size_t grown = source_len > m_source_len_at_last_render ?
            source_len - m_source_len_at_last_render : 0;
        const bool inside_window =
            wxDateTime::Now() - m_last_history_render <
            wxTimeSpan::Milliseconds(static_cast<long>(kStreamRenderIntervalMs));

        // Inside the coalescing window (and the burst is not huge):
        // schedule one deferred render, no matter how many further chunks
        // arrive in between - they are all covered by it.
        if (inside_window && grown < kStreamRenderTextDelta)
        {
            if (!m_throttle_timer.IsRunning())
                m_throttle_timer.StartOnce(kStreamRenderIntervalMs);
            return;
        }
    }

    // Window elapsed (or first streamed text of the turn, or a huge
    // burst): render right away and stamp the coverage.
    RenderThrottled();
}

void DialogueTab::RenderThrottled()
{
    m_throttle_timer.Stop();
    m_last_history_render = wxDateTime::Now();
    m_last_render_valid = true;
    m_source_len_at_last_render = m_markdown_source.length();
    RenderHistory();
}

void DialogueTab::OnThrottleTimer(wxTimerEvent &event)
{
    event.Skip();

    // The deferred render of a burst that started inside the window.
    // (Suppressed mode: the bulk guard re-renders instead.)
    if (m_suppressed_history_renders > 0)
        return;

    RenderThrottled();
}

void DialogueTab::RenderHistory()
{
    // Bulk updates suppress intermediate renders; the RAII guard performs
    // the single re-render when it is destroyed (see OpenDialogueFile()).
    if (m_suppressed_history_renders > 0)
        return;

    m_history->SetPage(RenderMarkdownToHtml(m_markdown_source, m_show_reasoning));

    // Scroll to the bottom so newly streamed text stays visible
    int x = 0;
    int y = 0;
    m_history->GetVirtualSize(&x, &y);
    m_history->Scroll(0, y);
}

} // namespace gui
