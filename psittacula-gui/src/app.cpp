#include "app.h"
#include "main_frame.h"
#include "working_dir.h"

#include <filesystem>
#include <system_error>

wxIMPLEMENT_APP_NO_MAIN(GuiApp);

bool GuiApp::OnInit()
{
    if (!wxApp::OnInit())
        return false;

    m_frame = new gui::MainFrame("Psittacula GUI");
    m_frame->Show(true);

    return true;
}
