#include "app.h"

#include <wx/init.h>

#ifdef _WIN32
#include <windows.h>
#endif

// Psittacula GUI - entry point.
// Thin wxWidgets bootstrap: all actual work happens in GuiApp::OnInit()
// and gui::MainFrame (see app.h / main_frame.h).
//
// wxIMPLEMENT_APP_NO_MAIN(GuiApp) (see app.cpp) does not provide a main()/WinMain(),
// so we provide our own here.
#ifdef _WIN32
int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow)
{
    return wxEntry(hInstance, hPrevInstance, lpCmdLine, nCmdShow);
}
#else
int main(int argc, char **argv)
{
    return wxEntry(argc, argv);
}
#endif
