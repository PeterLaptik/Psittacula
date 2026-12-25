#include "markdown_renderer.h"

#include <md4c-html.h>

#include <string>

namespace gui {

namespace {

    void AppendHtmlChunk(const MD_CHAR *data, MD_SIZE size, void *userdata)
    {
        std::string *out = static_cast<std::string *>(userdata);
        out->append(data, size);
    }

    // Small, self-contained stylesheet so rendered dialogue text stays
    // readable without pulling in any external CSS/resources.
    const char *const kHtmlStyle =
        "<style>"
        "body{font-family:'Segoe UI',Arial,sans-serif;font-size:10pt;margin:4px;}"
        "h1,h2,h3,h4{margin:6px 0 4px 0;}"
        "p{margin:4px 0;}"
        "code{background:#f0f0f0;padding:1px 4px;border-radius:3px;"
        "font-family:Consolas,'Courier New',monospace;}"
        "pre{background:#f0f0f0;padding:6px;border-radius:4px;}"
        "pre code{background:none;padding:0;}"
        "blockquote{border-left:3px solid #cccccc;margin:4px 0;padding-left:8px;color:#555555;}"
        "table{border-collapse:collapse;margin:4px 0;}"
        "td,th{border:1px solid #cccccc;padding:3px 6px;}"
        "hr{border:none;border-top:1px solid #cccccc;}"
        // console::TextOrigin colour mapping, applied by gui::DialogueTab
        // to runs of non-"normal"/"machine" text (reasoning, tool output,
        // system notices, errors) - mirrors the TUI's console colours.
        "span.origin-reasoning{color:#808080;}"
        "span.origin-tools{color:#008b8b;}"
        "span.origin-system{color:#8b008b;}"
        "span.origin-error{color:#c00000;font-weight:bold;}"
        "</style>";

} // namespace

wxString RenderMarkdownToHtml(const wxString &markdown_text)
{
    const wxScopedCharBuffer utf8_input = markdown_text.ToUTF8();
    std::string html_body;

    // GitHub-flavoured dialect (tables, strikethrough, task lists,
    // permissive autolinks) plus underline support.
    const unsigned parser_flags = MD_DIALECT_GITHUB | MD_FLAG_UNDERLINE;
    const unsigned renderer_flags = 0;

    md_html(
        utf8_input.data(), static_cast<MD_SIZE>(utf8_input.length()),
        &AppendHtmlChunk, &html_body,
        parser_flags, renderer_flags
    );

    wxString html;
    html << "<html><head>" << kHtmlStyle << "</head><body>"
         << wxString::FromUTF8(html_body.c_str(), html_body.size())
         << "</body></html>";

    return html;
}

} // namespace gui
