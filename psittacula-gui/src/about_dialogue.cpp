#include "about_dialogue.h"

#ifndef PSITTACULA_APP_VERSION
#define PSITTACULA_APP_VERSION "unknown"
#endif

AboutDialogue::AboutDialogue(wxWindow *parent, wxWindowID id, const wxString &title, const wxPoint &pos, const wxSize &size, long style) : wxDialog(parent, id, title, pos, size, style)
{
	this->SetSizeHints(wxDefaultSize, wxDefaultSize);

	wxBoxSizer *bSizer1;
	bSizer1 = new wxBoxSizer(wxVERTICAL);

	wxString name = wxT("Psittacula-");
	name += PSITTACULA_APP_VERSION;

	m_static_txt_1 = new wxStaticText(this, wxID_ANY, name, wxDefaultPosition, wxDefaultSize, 0);
	m_static_txt_1->Wrap(-1);
	m_static_txt_1->SetFont(wxFont(wxNORMAL_FONT->GetPointSize(), wxFONTFAMILY_DEFAULT, wxFONTSTYLE_ITALIC, wxFONTWEIGHT_NORMAL, false, wxEmptyString));

	bSizer1->Add(m_static_txt_1, 0, wxALL, 5);

	m_static_txt_2 = new wxStaticText(this, wxID_ANY, wxT("A wxWidgets front-end for the Psittacula AI agent."), wxDefaultPosition, wxDefaultSize, 0);
	m_static_txt_2->Wrap(-1);
	bSizer1->Add(m_static_txt_2, 0, wxALL, 5);

	m_static_txt_3 = new wxStaticText(this, wxID_ANY, wxT("Written by Peter Laptik (c) 2027"), wxDefaultPosition, wxDefaultSize, 0);
	m_static_txt_3->Wrap(-1);
	bSizer1->Add(m_static_txt_3, 0, wxALL, 5);

	// A real hyperlink: a click opens the URL in the default browser;
	// right-click offers "Copy URL" (wxHL_CONTEXTMENU, part of
	// wxHL_DEFAULT_STYLE)
	m_static_txt_4 = new wxHyperlinkCtrl(this, wxID_ANY,
		wxT("https://github.com/PeterLaptik/Psittacula"),
		wxT("https://github.com/PeterLaptik/Psittacula"),
		wxDefaultPosition, wxDefaultSize, wxHL_DEFAULT_STYLE
	);
	m_static_txt_4->SetToolTip(wxT("Open the project page in the browser"));
	bSizer1->Add(m_static_txt_4, 0, wxALL, 5);


	bSizer1->Add(0, 0, 1, wxEXPAND, 5);

	// wxID_CANCEL: a standard dialog id - the button closes the (modal)
	// dialogue on click and Esc works as its keyboard shortcut
	m_button_close = new wxButton(this, wxID_CANCEL, wxT("Close"), wxDefaultPosition, wxDefaultSize, 0);
	m_button_close->SetDefault();

	m_button_close->SetBitmapPosition(wxRIGHT);
	bSizer1->Add(m_button_close, 0, wxALL | wxALIGN_RIGHT, 5);


	this->SetSizer(bSizer1);
	this->Layout();

	this->Centre(wxBOTH);
}
