#ifndef GUI_MARKDOWN_RENDERER_INCLUDED_H
#define GUI_MARKDOWN_RENDERER_INCLUDED_H

#include <wx/string.h>

namespace gui {

    /// Renders the given Markdown text (GitHub-flavoured subset: tables,
    /// strikethrough, task lists, autolinks - via the md4c library) into a
    /// small standalone HTML document, ready to be fed into
    /// wxHtmlWindow::SetPage().
    ///
    /// show_reasoning: when false, an extra CSS rule hides any
    /// "origin-reasoning" <span> (see gui::DialogueTab::AppendOrigin())
    /// without touching the underlying Markdown source, so toggling it back
    /// on later does not require re-streaming/re-building the buffer.
    wxString RenderMarkdownToHtml(const wxString &markdown_text, bool show_reasoning = true);

} // namespace gui

#endif // GUI_MARKDOWN_RENDERER_INCLUDED_H
