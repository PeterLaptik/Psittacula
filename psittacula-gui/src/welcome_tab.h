#ifndef GUI_WELCOME_TAB_INCLUDED_H
#define GUI_WELCOME_TAB_INCLUDED_H

#include <wx/panel.h>
#include <wx/string.h>

class wxHtmlWindow;

namespace gui {

    /// The startup "Welcome" tab: a read-only helper page (no client, never
    /// participates in queries) explaining how to use the app - the same
    /// Markdown -> HTML rendering the dialogue tabs use for their history.
    ///
    /// It lives in the dialogue notebook like any other tab, but MainFrame
    /// treats it specially:
    ///  - it is never counted/activated as a "dialogue" (GetActiveDialogueTab()
    ///    dynamic_casts, so it is simply not found - setup actions warn as
    ///    usual that no dialogue tab is active, while the Welcome tab itself
    ///    stays in front);
    ///  - its "Create dialogue" button is bound by MainFrame (per instance)
    ///    so the creation flow - including the mandatory model/rules setup -
    ///    stays in the frame, exactly like the File menu / toolbar entry.
    ///
    /// The tab is closable like any other; the fixed first tab simply means
    /// the user always starts on instructions, never on an empty dialogue.
    class WelcomeTab : public wxPanel
    {
        public:
            WelcomeTab(wxWindow *parent);

            ~WelcomeTab() override = default;

            WelcomeTab(const WelcomeTab&) = delete;
            WelcomeTab& operator=(const WelcomeTab&) = delete;

            /// Caption for this tab in the notebook.
            wxString GetTabTitle() const { return "Welcome"; }

        private:
            void BuildUi();

            wxHtmlWindow *m_history = nullptr;
    };

} // namespace gui

#endif // GUI_WELCOME_TAB_INCLUDED_H
