// main_frame.cpp -- definitions for HelloApp and MainFrame.
#include "main_frame.hpp"

// Generates main(): it creates a HelloApp, calls OnInit(), then runs the
// event loop until the last top-level window is closed.
wxIMPLEMENT_APP(HelloApp);

bool HelloApp::OnInit()
{
    if (!wxApp::OnInit())          // parses standard command line options
        return false;
    auto* frame = new MainFrame("Hello wxWidgets");
    frame->Show(true);
    return true;
}

MainFrame::MainFrame(const wxString& title)
    : wxFrame(nullptr, wxID_ANY, title, wxDefaultPosition, wxSize(420, 240))
{
    // Child windows are owned by their parent: wxWidgets deletes them when
    // the frame is destroyed, so these raw `new`s do not leak.
    auto* panel  = new wxPanel(this);
    auto* button = new wxButton(panel, wxID_ANY, "Say hello");
    label_ = new wxStaticText(panel, wxID_ANY, "",
                              wxDefaultPosition, wxDefaultSize,
                              wxALIGN_CENTRE_HORIZONTAL | wxST_NO_AUTORESIZE);

    wxFont big = label_->GetFont();
    big.SetPointSize(big.GetPointSize() * 2);
    big.MakeBold();
    label_->SetFont(big);

    // Vertical layout: stretchable space, button, label, stretchable space.
    auto* column = new wxBoxSizer(wxVERTICAL);
    column->AddStretchSpacer(1);
    column->Add(button, 0, wxALIGN_CENTER | wxALL, 10);
    column->Add(label_, 0, wxEXPAND | wxALL, 10);
    column->AddStretchSpacer(1);
    panel->SetSizer(column);

    CreateStatusBar();
    SetStatusText("Press the button");

    button->Bind(wxEVT_BUTTON, &MainFrame::on_hello, this);
}

void MainFrame::on_hello(wxCommandEvent& /*event*/)
{
    ++clicks_;
    label_->SetLabel("Hello, World!");
    SetStatusText(wxString::Format("Clicked %d time%s", clicks_,
                                   clicks_ == 1 ? "" : "s"));
}
