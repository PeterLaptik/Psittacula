#include "markdown_renderer.h"

#include <md4c-html.h>

#include <wx/settings.h> // wxSystemSettings: default GUI font
#include <wx/font.h>     // wxFont::GetPointSize
#include <wx/config.h>   // wxConfigBase: persisted zoom

#include <cctype>
#include <string>

namespace gui {

int GetDialogueFontSizeDelta()
{
    wxConfigBase *config = wxConfigBase::Get(false);
    if (!config)
        return kDefaultDialogueFontSizeDelta;

    const long stored = config->ReadLong(
        "Dialogue_FontSizeDelta", kDefaultDialogueFontSizeDelta);
    if (stored < kMinDialogueFontSizeDelta || stored > kMaxDialogueFontSizeDelta)
        return kDefaultDialogueFontSizeDelta;

    return static_cast<int>(stored);
}

void SetDialogueFontSizeDelta(int delta)
{
    if (delta < kMinDialogueFontSizeDelta)
        delta = kMinDialogueFontSizeDelta;
    if (delta > kMaxDialogueFontSizeDelta)
        delta = kMaxDialogueFontSizeDelta;

    wxConfigBase *config = wxConfigBase::Get();
    if (config)
    {
        config->Write("Dialogue_FontSizeDelta", static_cast<long>(delta));
        config->Flush();
    }
}

int DialogueFontSizePt()
{
    // The dialogue input box inherits exactly this system font by
    // default, so input and history text stay the same size by
    // construction (see kDefaultDialogueFontSizeDelta).
    return wxSystemSettings::GetFont(wxSYS_DEFAULT_GUI_FONT).GetPointSize()
        + GetDialogueFontSizeDelta();
}

namespace {

    void AppendHtmlChunk(const MD_CHAR *data, MD_SIZE size, void *userdata)
    {
        std::string *out = static_cast<std::string *>(userdata);
        out->append(data, size);
    }

    // DialogueTab::AppendOrigin() emits well-formed, non-nested
    // <span class="origin-reasoning">...</span> runs into the Markdown
    // source; md4c (inline raw HTML is allowed - see parser_flags below)
    // passes <span> tags through to the HTML output unchanged. When
    // reasoning display is toggled off, strip those runs entirely here
    // rather than at the Markdown-source level, so the accumulated buffer
    // itself is never mutated (toggling back on needs no re-render work
    // beyond calling this function again with show_reasoning = true).
    void StripReasoningSpans(std::string &html)
    {
        static const std::string kOpenTag = "<span class=\"origin-reasoning\">";
        static const std::string kCloseTag = "</span>";

        std::size_t pos = 0;
        for (;;)
        {
            std::size_t open_pos = html.find(kOpenTag, pos);
            if (open_pos == std::string::npos)
                break;

            std::size_t close_pos = html.find(kCloseTag, open_pos + kOpenTag.size());
            if (close_pos == std::string::npos)
                break;

            html.erase(open_pos, (close_pos + kCloseTag.size()) - open_pos);
            pos = open_pos;
        }

        // A reasoning run that filled an entire paragraph leaves an empty
        // <p>...</p> (possibly with only whitespace/newlines inside)
        // behind; collapse those too so hidden reasoning does not leave
        // visible blank paragraphs in the history view.
        pos = 0;
        for (;;)
        {
            std::size_t open_pos = html.find("<p>", pos);
            if (open_pos == std::string::npos)
                break;

            std::size_t close_pos = html.find("</p>", open_pos + 3);
            if (close_pos == std::string::npos)
                break;

            std::size_t inner_begin = open_pos + 3;
            std::size_t inner_end = close_pos;
            bool only_whitespace = true;
            for (std::size_t i = inner_begin; i < inner_end; ++i)
            {
                if (!std::isspace(static_cast<unsigned char>(html[i])))
                {
                    only_whitespace = false;
                    break;
                }
            }

            if (only_whitespace)
                html.erase(open_pos, (close_pos + 4) - open_pos);

            pos = only_whitespace ? open_pos : close_pos + 4;
        }
    }

    // Base point size of the rendered dialogue text: the body font of the
    // HTML stylesheet below (headings, code blocks and the origin spans
    // scale off it or inherit it directly). Kept equal to the input-box
    // font size (see DialogueFontSizePt() in markdown_renderer.h).
    // A Format template: the single %d is the size computed at render
    // time.
    const char *const kHtmlStyleTemplate =
        "<style>"
        "body{font-family:'Segoe UI',Arial,sans-serif;font-size:%dpt;margin:4px;}"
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
        "span.origin-reasoning{color:#808080;font-style:italic;}"
        "span.origin-tools{color:#008b8b;}"
        "span.origin-system{color:#8b008b;}"
        "span.origin-error{color:#c00000;font-weight:bold;}"
        "</style>";

} // namespace

wxString RenderMarkdownToHtml(const wxString &markdown_text, bool show_reasoning)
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

    if (!show_reasoning)
        StripReasoningSpans(html_body);

    wxString html;
    const wxString style = wxString::Format(kHtmlStyleTemplate, DialogueFontSizePt());
    html << "<html><head>" << style << "</head><body>"
         << wxString::FromUTF8(html_body.c_str(), html_body.size())
         << "</body></html>";

    return html;
}

} // namespace gui
