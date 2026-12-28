#include "welcome_tab.h"
#include "markdown_renderer.h"

#include <wx/html/htmlwin.h>
#include <wx/sizer.h>

namespace gui {

namespace {

// The greeting itself: plain Markdown, rendered by the same
// RenderMarkdownToHtml() the dialogue history uses (tables are supported
// by the md4c backend, but a simple list reads better at this width).
// Please keep this text UTF-8; it is only ever rendered, never sent.
const char kWelcomeMarkdown[] =
"## Psittacula GUI\n"
"\n"
"A wxWidgets front-end for the **Psittacula AI agent** (llama.cpp and any "
"OpenAI-compatible server).\n"
"\n"
"### Getting started\n"
"\n"
"1. Create a model connection file: **Model - Create...** (or drop a\n"
"   `*.txt` into `Psittacula/models/`), then open a dialogue tab with\n"
"   **File - New dialogue tab** (Ctrl+T) - the tab will ask you to pick\n"
"   the model and agent rules to use.\n"
"2. Type a message into the input box at the bottom of the tab and send\n"
"   it with **Ctrl+Enter** or the **Send** button.\n"
"\n"
"### The sidebar\n"
"\n"
"- **Project** - the project (sandbox) directory: the only place the\n"
"  agent's file tools may read and write. Right-click a file for a\n"
"  quick *Read* line, or the root to choose another project directory.\n"
"- **Models** - model connection files (`Psittacula/models/*.txt`).\n"
"  Right-click one and choose *Set model* to reconnect the active tab.\n"
"- **Rules** - agent-rules files (system prompts) in\n"
"  `Psittacula/settings/*.txt`. Right-click for *Set rule*; a green\n"
"  check marks the file matching the active tab's current rules.\n"
"- **Skills** - the agent skills library (`Psittacula/skills/`). The\n"
"  model can `load_skill <name>` any skill listed here; double-click\n"
"  opens a manifest in an editor tab.\n"
"\n"
"### Tab types\n"
"\n"
"- **Dialogue tabs** talk to the model. Buttons: **Send / Stop**, plus\n"
"  **Clear** (reset context) and **Compress** (summarize older history\n"
"  to free context space).\n"
"- **Editor tabs** (opened by double-clicking a rule or skill file) edit\n"
"  a file with Ctrl+S to save.\n"
"\n"
"### Saving your work\n"
"\n"
"- **Save dialogue...** writes the full request body (restore it later\n"
"  with **Open dialogue...**).\n"
"- **Export dialogue...** writes the rendered conversation as Markdown\n"
"  for reading/sharing.\n"
"\n"
"Tip: the toolbar *Show reasoning* toggle reveals or hides the model's\n"
"reasoning text in the history view.\n";

} // namespace

WelcomeTab::WelcomeTab(wxWindow *parent)
    : wxPanel(parent, wxID_ANY)
{
    BuildUi();
}

void WelcomeTab::BuildUi()
{
    wxBoxSizer *sizer = new wxBoxSizer(wxVERTICAL);

    // Same widget (and therefore the same stylesheet / look) as the
    // dialogue history view; wxHW_SCROLLBAR_AUTO keeps a consistent
    // scrollbar policy with DialogueTab's history window.
    m_history = new wxHtmlWindow(
        this, wxID_ANY,
        wxDefaultPosition, wxDefaultSize,
        wxHW_SCROLLBAR_AUTO
    );

    // Reasoning spans never occur on this page; pass the same default the
    // dialogue tabs use so the CSS matches their look exactly.
    m_history->SetPage(RenderMarkdownToHtml(wxString::FromUTF8(kWelcomeMarkdown), false));

    sizer->Add(m_history, 1, wxEXPAND | wxALL, 4);
    SetSizer(sizer);
}

} // namespace gui
