#ifndef GUI_DIALOGUE_TAB_INCLUDED_H
#define GUI_DIALOGUE_TAB_INCLUDED_H

#include "console_writer.h"
#include "ai_client.h"
#include "markdown_renderer.h" // kDialogueFontSizeDelta

#include <wx/panel.h>
#include <wx/string.h>
#include <wx/datetime.h>
#include <wx/timer.h>

#include <atomic>
#include <future>
#include <functional>
#include <memory>
#include <string>
#include <thread>

class wxHtmlWindow;
class wxTextCtrl;
class wxButton;
class wxStaticText;
class wxSplitterWindow;
class wxSplitterEvent;

namespace gui {

    /// One AI dialogue tab: owns an AiClient and acts as its
    /// console::TextReceiver (see console_writer.h), rendering the streamed
    /// conversation as Markdown -> HTML (see markdown_renderer.h) and
    /// providing a multiline input box + Send/Stop buttons to drive it
    /// interactively, similar in spirit to psittacula-tui's App.
    ///
    /// Model selection: the first model connection file found by
    /// WorkingDir::GetModelsList() is loaded eagerly right after the tab is
    /// created (see ConnectDefaultModel() and MainFrame's creation sites),
    /// with the lazy EnsureClient() path kept as a fallback.
    ///
    /// Layout: the tab body is a vertical splitter (see BuildUi()) - the
    /// history view lives in the upper pane, the status line + input row in
    /// the lower one. Dragging the sash resizes the dialogue input box
    /// (double-clicking the sash returns it to the default height); the
    /// chosen height is persisted in the wx config and shared by all
    /// dialogue tabs.
    ///
    /// Threading: AiClient::SendUserMessage() runs blocking network I/O and
    /// streams output by calling into the console:: free functions (and
    /// therefore into this TextReceiver) from a worker thread. Every
    /// TextReceiver method marshals its actual work onto the GUI thread via
    /// wxWindow::CallAfter(), so wx widgets are only ever touched from the
    /// GUI thread; AskConfirm() blocks the calling (worker) thread on a
    /// std::future until the GUI thread shows a non-modal confirmation
    /// panel over the input pane (see BuildConfirmPanel()) and the user
    /// answers with Confirm/Dismiss (or the tab is closed / Stop pressed,
    /// which deny the pending action).
    ///
    /// Caveat: console:: has a single process-wide active receiver
    /// (console::set_up_console()), so only one DialogueTab's AiClient can
    /// be streaming to the console at a time; a global flag enforces this
    /// across all open dialogue tabs (see TrySend()).
    class DialogueTab : public wxPanel, public console::TextReceiver
    {
        public:
            // Default height (px) of the lower splitter pane - the status
            // line plus the dialogue input row (the input itself is a few
            // px shorter). Double-clicking the splitter sash restores it.
            // Raised from the original 96 px: roomier default for the
            // larger dialogue fonts.
            static const int kDefaultInputHeight = 140;
            // Guard against a garbage config storing a uselessly
            // thin/unusable input pane: restored heights below this are
            // replaced by kDefaultInputHeight
            static const int kMinInputHeight = 56;
            // Cap for a restored height: a pane taller than this would
            // starve the history view after e.g. a font/DPI change
            static const int kMaxInputHeight = 520;

            // Streaming render throttle: wxHtmlWindow::SetPage() re-parses
            // the whole accumulated Markdown, so re-rendering on every
            // streamed chunk costs O(chunks x document) time on the GUI
            // thread and visibly freezes the tab during long replies.
            // Coalesces bursts of streamed chunks into one render at most
            // every kStreamRenderIntervalMs, unless the history source has
            // grown by kStreamRenderTextDelta code units since the last
            // render (a large burst paints immediately instead of being
            // capped at ~10 fps).
            static const unsigned kStreamRenderIntervalMs = 100;
            static const size_t kStreamRenderTextDelta = 4096;

            DialogueTab(wxWindow *parent, const wxString &label);

            ~DialogueTab() override;

            DialogueTab(const DialogueTab&) = delete;
            DialogueTab& operator=(const DialogueTab&) = delete;

            /// Explicitly (re)connects this tab to the model described by
            /// the given connection file (one of the *.txt files under the
            /// "Models" sidebar tab), replacing whatever client/model this
            /// tab was using (if any). Used by MainFrame's "Set model"
            /// context menu on the Models tree. Refuses (and shows a
            /// warning) while a query is running in this tab, since that
            /// would tear down the client the worker thread is using.
            void SetModelFile(const wxString &model_file_path);

            /// Connects this tab to the default (first available) model
            /// connection right away instead of waiting for the first
            /// message (the lazy EnsureClient() path - which stays as the
            /// fallback for tab restores). MainFrame calls this right after
            /// the tab has been added to the notebook, so a brand-new tab
            /// immediately shows the connected model in its caption and
            /// gets both tree check marks (the model connection file in the
            /// Models tab, and the default.txt agent rules the engine
            /// installs for a fresh client in the Rules tab).
            void ConnectDefaultModel();

            /// Loads the given rule file (a *.txt file under the "Rules"
            /// sidebar tab) as this tab's agent rules: its content replaces
            /// the system message in the request body - the same effect as
            /// the TUI's /rules command. Refuses (with a warning) while a
            /// query is running in this tab (it would race the worker
            /// thread mutating the dialogue body), and when no model is
            /// connected yet, since the rules belong to a client's dialogue.
            void SetRuleFile(const wxString &rule_file_path);

            /// Full absolute path of the model connection file currently in
            /// use by this tab, or empty if none has been connected yet.
            const wxString& GetModelFilePath() const { return m_model_file_path; }

            /// Caption shown for this tab in the MainFrame's dialogue
            /// notebook: the tab's base label ("Dialogue N") plus, once a
            /// model is connected, the model's own name (e.g.
            /// "Dialogue 2 - my-model"), so each tab always shows which
            /// LLM it is currently talking to.
            wxString GetTabTitle() const;

            /// True while a query (model reply / compression) is running in
            /// this tab; MainFrame uses it to avoid touching the client's
            /// dialogue state from the outside mid-query.
            bool IsQueryRunning() const { return m_query_running.load(); }

            /// Text of the system message currently loaded in this tab's
            /// client (the agent "rules"), or empty if no client/model has
            /// been connected yet. Used by MainFrame to badge the rule file
            /// matching the active tab in the Rules sidebar tree.
            std::string GetAgentRules() const;

            /// Loads a previously saved dialogue (see SaveDialogueFile()) -
            /// a full JSON request body, as produced by AiClient::GetDialogueBody() -
            /// from the given file, replacing this tab's whole conversation
            /// state (same effect as psittacula-tui's "restore" command).
            /// Connects a model first (EnsureClient()) if this tab has none
            /// yet. Refuses while a query is running in this tab.
            void OpenDialogueFile(const wxString &file_path);

            /// Saves this tab's full dialogue state (JSON request body) to
            /// the given file, so it can later be restored via
            /// OpenDialogueFile() (same effect as psittacula-tui's "dump"
            /// command). Does nothing (shows a warning) if no client/model
            /// is connected yet.
            void SaveDialogueFile(const wxString &file_path);

            /// Exports the currently rendered conversation (the same
            /// Markdown source backing the history view) to the given file,
            /// for human reading/sharing - this is a one-way export, not
            /// meant to be re-opened via OpenDialogueFile().
            void ExportDialogueFile(const wxString &file_path);

            /// Shows/hides "reasoning"-origin text in the history view
            /// without discarding it: see RenderMarkdownToHtml()'s
            /// show_reasoning parameter. Toggled by MainFrame's toolbar.
            void SetReasoningVisible(bool visible);

            bool IsReasoningVisible() const { return m_show_reasoning; }

            /// Larger than the system default: history text and the input
            /// box use the same size (system font + the persisted
            /// kDialogueFontSizeDelta; see ApplyZoom() and
            /// markdown_renderer.h). Called after BuildUi() computes it.
            void UpdateTextSizes();

            // Uniform, non-destructive re-apply of the current effective
            // font size (GetDialogueFontSizeDelta()): history re-render +
            // input/confirm-caption font refresh. Idempotent, safe any
            // time after BuildUi(); used at construction and by
            // MainFrame's toolbar zoom buttons (which push the new size
            // into every open dialogue tab).
            void ApplyZoom();

            // Friendly description of the current (clamped) effective
            // size for status-bar feedback, e.g. "14 pt" or
            // "16 pt (delta 4, max)"
            static wxString DescribeZoom();

            /// Called (by MainFrame) whenever this tab's state that the
            /// frame derives decorations from may have changed: a model is
            /// connected (explicitly via SetModelFile(), or lazily on first
            /// send), a rules file is applied (SetRuleFile()), a dialogue is
            /// restored (OpenDialogueFile()) or a running query finishes -
            /// the Models tree badges the active connection file and the
            /// Rules tree the matching rule file with a check mark. The
            /// callback is cleared in the destructor.
            void SetModelChangedCallback(const std::function<void()> &callback);

            /// Appends the given line to this tab's message input (on its
            /// own line when the input already has content) and focuses the
            /// input. Used by e.g. the Project tree's right-click "Read"
            /// action, which drops a "Read <path>" line for the user to
            /// review and send.
            void AppendInputLine(const wxString &line);

            /// Clears this tab's conversation context (the dialogue body
            /// keeps only its system message, like psittacula-tui's "/clear"),
            /// resetting the history view and status line. Refuses while a
            /// query is running in this tab.
            void ClearContext();

            /// Compresses this tab's context: an LLM summarization request
            /// replaces the older history with a compact summary (like
            /// psittacula-tui's "/compress"; see AiClient::CompressContext()).
            /// Refuses while a query is running in this tab.
            void CompressContext();

            // console::TextReceiver
            void WriteLine(const std::string &message, console::TextOrigin origin = console::TextOrigin::normal) override;
            void Write(const std::string &message, console::TextOrigin origin = console::TextOrigin::normal) override;
            void RefreshStatus(const std::string &message) override;
            void Clear() override;
            void Flush() override;
            void MoveSpinner() override;
            bool AskConfirm(const std::string &message) override;

        private:
            void BuildUi(const wxString &label);

            void OnSendClicked(wxCommandEvent &event);
            void OnStopClicked(wxCommandEvent &event);
            void OnClearClicked(wxCommandEvent &event);
            void OnCompressClicked(wxCommandEvent &event);
            void OnInputKeyDown(wxKeyEvent &event);

            // Non-modal confirmation panel (AskConfirm): builds/shows the
            // panel over the input pane, resolves the pending confirm and
            // hides the panel, resizes the panel with its host pane
            void BuildConfirmPanel();
            void ShowConfirmPanel(const wxString &message, std::shared_ptr<std::promise<bool>> promise);
            void FinishConfirm(bool confirmed);
            void OnConfirmPanelResize(wxSizeEvent &event);

            // Sash released / dragged (live update on): persist the chosen
            // lower-pane (input box) height for all dialogue tabs
            void OnSplitterSashChanged(wxSplitterEvent &event);
            // Sash double-clicked: restore the default input height
            void OnSplitterDoubleClick(wxSplitterEvent &event);

            // Persists the current lower-pane height in the wx config
            // (shared by all dialogue tabs)
            void SaveSplitPosition() const;
            // The persisted lower-pane height, or kDefaultInputHeight when
            // nothing (sane) is stored
            static int LoadSplitPosition();

            // Picks up the first available model connection on first use
            void EnsureClient();

            // Shared by EnsureClient() and SetModelFile(): loads the model
            // connection file and (re)creates m_client, reporting the
            // outcome as a system/error message in the history.
            void ConnectModel(const wxString &model_file_path);

            void SendCurrentInput();
            void TrySend(const std::string &message);
            // Starts 'action' on a worker thread, if no query is already
            // running (in this tab, or - due to the single console::
            // receiver - in any other dialogue tab)
            bool TryStartQuery(const std::function<void()> &action);
            // Runs on the worker thread; 'action' is an AiClient call such
            // as SendUserMessage(), ClearContext() or CompressContext()
            void QueryWorker(const std::function<void()> &action);
            // Runs on the GUI thread (via CallAfter), once the worker is done
            void OnQueryFinished(const wxString &error_message);

            // Releases the "a query is running" state: resets the console::
            // receiver (if it is still this tab) and the global query lock.
            // Idempotent: safe to call from both OnQueryFinished() and the
            // destructor (early tab close while a query is in flight).
            void ReleaseQueryLock();

            // Appends text to the accumulated Markdown source, wrapping runs
            // of non-plain origins (reasoning/tools/system/error) in a
            // <span> with a dedicated CSS class (see markdown_renderer's
            // stylesheet additions). Streamed text arrives in many small
            // chunks sharing the same origin (e.g. one reasoning token at a
            // time) - the <span> is only opened/closed when the origin
            // actually changes, so consecutive same-origin chunks are
            // concatenated into one continuous run instead of each chunk
            // becoming its own Markdown block (which rendered as a new
            // line per chunk).
            void AppendOrigin(const std::string &text, console::TextOrigin origin);

            // Closes the currently open <span> (if any) opened by
            // AppendOrigin(); safe to call when nothing is open.
            void CloseOpenSpan();

            // Re-renders the whole history view from the accumulated
            // Markdown source and scrolls to the bottom
            /// RAII guard, defined in dialogue_tab.cpp: while alive,
            /// suppresses intermediate history re-renders and triggers one
            /// re-render on destruction (see SuspendHistoryRender()).
            struct ScopedHistoryRenderSuspension;

            /// While suppressed, RenderHistory() does nothing;
            /// ResumeHistoryRender() decrements the suppression depth and
            /// re-renders the history once it reaches zero. Use the RAII
            /// ScopedHistoryRenderSuspension (dialogue_tab.cpp) to keep the
            /// pair exception-safe.
            void SuspendHistoryRender();
            void ResumeHistoryRender();

            /// Streaming throttle for WriteLine()/Write()/RefreshStatus():
            /// forces a history render at most once per
            /// kStreamRenderIntervalMs, unless new streamed text since the
            /// last render already exceeds kStreamRenderTextDeltaBytes (a
            /// large burst paints immediately instead of being capped at
            /// ~10 fps). Called after AppendOrigin() appends streamed text;
            /// a full render always follows the turn (OnQueryFinished()).
            void ScheduleStreamedRender();

            /// Immediate render with a fresh throttle stamp (coverage
            /// window/size for ScheduleStreamedRender()); stops the
            /// pending deferred-render timer.
            void RenderThrottled();

            /// Deferred render delivered by m_throttle_timer for a burst
            /// that arrived inside the coalescing window.
            void OnThrottleTimer(wxTimerEvent &event);

            void RenderHistory();

            void SetInputEnabled(bool enabled);

            void NotifyModelChanged();

            // Pushes GetTabTitle() into the owning dialogue notebook
            // (wxAuiNotebook::SetPageText()); silently skipped if this tab
            // cannot find its notebook (defensive).
            void UpdateNotebookPageTitle();

            wxHtmlWindow *m_history = nullptr;
            wxSplitterWindow *m_splitter = nullptr;
            wxTextCtrl *m_input = nullptr;
            wxButton *m_send_button = nullptr;
            wxButton *m_stop_button = nullptr;
            wxButton *m_clear_button = nullptr;
            wxButton *m_compress_button = nullptr;
            wxStaticText *m_status_label = nullptr;

            // Non-modal AskConfirm() panel (see BuildConfirmPanel()):
            // overlays the lower (input) splitter pane, so the choice is
            // made in place instead of a modal wxMessageBox. Pointer is
            // null until the first AskConfirm() builds it (lazily).
            wxPanel *m_confirm_panel = nullptr;
            wxTextCtrl *m_confirm_text = nullptr;
            wxButton *m_confirm_yes_button = nullptr;
            wxButton *m_confirm_no_button = nullptr;

            std::unique_ptr<AiClient> m_client;
            wxString m_model_file_path;

            // Tab caption parts: the label the tab was created with
            // ("Dialogue N") and the connected model's display name (empty
            // until a connection succeeds) - see GetTabTitle().
            wxString m_base_label;
            wxString m_model_display_name;

            wxString m_markdown_source;
            console::TextOrigin m_current_origin = console::TextOrigin::normal;
            // True while a <span class="origin-..."> opened by AppendOrigin()
            // is still unclosed (i.e. the next chunk may still belong to the
            // same streamed run); see AppendOrigin()/CloseOpenSpan().
            bool m_span_open = false;

            // Whether "reasoning"-origin text is currently shown in the
            // history view; see SetReasoningVisible()/RenderHistory().
            bool m_show_reasoning = false;

            // Rendering suppression depth for bulk updates: while greater
            // than zero, RenderHistory() is a no-op. Restoring a dialogue
            // replays every restored message (plus one splitter line per
            // message) through console output; rendering that would mean a
            // full wxHtmlWindow::SetPage() per line and freeze the GUI on
            // large dialogues. ResumeHistoryRender() re-renders once the
            // depth reaches zero.
            int m_suppressed_history_renders = 0;

            // Streaming render throttle state (see ScheduleStreamedRender()
            // and RenderHistory()): the time of the last history render
            // and the history source length it covered; m_last_render_valid
            // marks "not rendered yet"; m_throttle_timer delivers the one
            // deferred render inside the coalescing window.
            wxDateTime m_last_history_render;
            bool m_last_render_valid = false;
            size_t m_source_len_at_last_render = 0;
            wxTimer m_throttle_timer;

            // Pending AskConfirm() state (both touched on the GUI thread
            // only: the promise is parked on the CallAfter() hop in
            // AskConfirm() and resolved by FinishConfirm()); the flag
            // doubles as "the confirmation panel is shown". Denial paths:
            // the Dismiss button, Stop while waiting (finishes the query)
            // and the destructor's deny-if-pending before Join()-ing the
            // worker thread.
            std::shared_ptr<std::promise<bool>> m_pending_confirm_promise;

            // True from ShowConfirmPanel() (panel visible, waiting for the
            // user's choice) until FinishConfirm() hides it again; guards
            // FinishConfirm() against stale CallAfter()-queued requests.
            bool m_confirm_visible = false;

            std::thread m_query_thread;
            std::atomic<bool> m_query_running{false};

            // Invoked whenever tab state MainFrame derives from changes
            // (model connect/switch, rules applied, dialogue restored,
            // query finished - see NotifyModelChanged()); owned by
            // MainFrame, cleared in the destructor, guarded by
            // m_callback_destroying.
            std::function<void()> m_model_changed_callback;
            bool m_callback_destroying = false;
    };

} // namespace gui

#endif // GUI_DIALOGUE_TAB_INCLUDED_H
