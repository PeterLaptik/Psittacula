#ifndef GUI_MARKDOWN_RENDERER_INCLUDED_H
#define GUI_MARKDOWN_RENDERER_INCLUDED_H

#include <wx/string.h>

namespace gui {

    /// Renders the given Markdown text (GitHub-flavoured subset: tables,
    /// strikethrough, task lists, autolinks - via the md4c library) into a
    /// small standalone HTML document, ready to be fed into
    /// wxHtmlWindow::SetPage().
    wxString RenderMarkdownToHtml(const wxString &markdown_text);

} // namespace gui

#endif // GUI_MARKDOWN_RENDERER_INCLUDED_H
