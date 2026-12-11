// main_frame.hpp -- the application object and its main window.
//
// wxWidgets in 30 seconds:
//   * wxApp      one per program. OnInit() is our "main": create the window,
//                show it, return true. wxIMPLEMENT_APP() writes the real main().
//   * wxFrame    a top-level window (title bar, borders).
//   * wxPanel    the background inside the frame; it gives the native look
//                and keyboard navigation (Tab) to the controls on it.
//   * wxSizer    a layout manager: controls are added to sizers instead of
//                being placed at fixed pixel positions, so the window can be
//                resized and fonts can change size.
//   * events     Bind(wxEVT_BUTTON, &Class::Handler, this) connects a click
//                to a member function. wxWidgets calls it from its event loop.
#pragma once

#include <wx/wx.h>

// The application: wxWidgets creates one instance and calls OnInit().
class HelloApp : public wxApp {
public:
    // creates and shows the main window; returning false would quit at once
    bool OnInit() override;
};

// The main window: a button and a text label under it.
class MainFrame : public wxFrame {
public:
    // (const wxString& title)
    // builds the window, its controls and the layout, and binds the events
    explicit MainFrame(const wxString& title);

    // how many times the button was pressed
    int clicks() const { return clicks_; }

private:
    // (wxCommandEvent& event)
    // runs when the button is clicked: shows "Hello, World!" in the window
    void on_hello(wxCommandEvent& event);

    // the label where the greeting appears (owned by its parent panel)
    wxStaticText* label_ = nullptr;

    // number of clicks, shown in the status bar
    int clicks_ = 0;
};
