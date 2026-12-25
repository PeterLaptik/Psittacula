#ifndef GUI_APP_INCLUDED_H
#define GUI_APP_INCLUDED_H

#include <wx/app.h>

namespace gui {
    class MainFrame;
}

/// Application entry point (wxWidgets).
/// Creates the working dir (see WorkingDir, shared with psittacula-tui)
/// and shows the main window (gui::MainFrame).
class GuiApp : public wxApp
{
    public:
        virtual bool OnInit() override;

    private:
        gui::MainFrame *m_frame = nullptr;
};

#endif // GUI_APP_INCLUDED_H
