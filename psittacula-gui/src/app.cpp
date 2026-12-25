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

    // Make sure the workdir layout exists (models / settings / projects / logs),
    // the same singleton / convention used by psittacula-tui.
    WorkingDir &working_dir = WorkingDir::GetInstance();

    // Default the project (sandbox) directory to the folder the GUI was
    // launched from, so the left-hand file hierarchy browses real project
    // files right away, instead of the (normally empty) default sandbox
    // under the user's Documents/Psittacula/projects.
    std::error_code ec;
    std::filesystem::path default_dir = std::filesystem::current_path(ec);
    if (!ec)
        working_dir.SetProjectDir(default_dir.string());

    m_frame = new gui::MainFrame("Psittacula GUI");
    m_frame->Show(true);

    return true;
}
