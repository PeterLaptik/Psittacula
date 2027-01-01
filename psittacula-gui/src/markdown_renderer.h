#ifndef GUI_MARKDOWN_RENDERER_INCLUDED_H
#define GUI_MARKDOWN_RENDERER_INCLUDED_H

#include <wx/string.h>

namespace gui {

    /// Extra point size added to the system default GUI font, shared by
    /// the two text surfaces of a dialogue tab: the input box (see
    /// DialogueTab::BuildUi()) and the rendered history text (the
    /// stylesheet body size in this module). One knob keeps both the
    /// same size. This constant is the DEFAULT delta (also the reset
    /// target of the zoom buttons); the effective delta is the persisted
    /// value below.
    constexpr int kDefaultDialogueFontSizeDelta = 2;

    /// Zoom bounds for kDialogueFontSizeDelta: 0 keeps the plain system
    /// font size, the upper bound keeps the text readable.
    constexpr int kMinDialogueFontSizeDelta = 0;
    constexpr int kMaxDialogueFontSizeDelta = 12;

    /// The persisted (wxConfig) font-size delta, clamped to
    /// [kMinDialogueFontSizeDelta, kMaxDialogueFontSizeDelta]; a missing
    /// or garbage stored value yields kDefaultDialogueFontSizeDelta.
    int GetDialogueFontSizeDelta();

    /// Clamps and persists the font-size delta (GUI thread only). Callers
    /// re-apply the zoom to their windows afterwards (see
    /// DialogueTab::ApplyZoom()).
    void SetDialogueFontSizeDelta(int delta);

    /// Base point size for dialogue text: system default GUI font size
    /// plus the effective delta. Used for the rendered history text and
    /// for the (equally sized) input box font.
    int DialogueFontSizePt();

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
