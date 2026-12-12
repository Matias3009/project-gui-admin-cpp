# Theme sheets

project-gui themes are small INI files. Pick one in **View > Theme**; the
built-in `dark` (default), `light` and `classic` need no file.

Sheets are read from this directory (installed to
`$(PREFIX)/share/project-gui/themes`) and from `~/.config/project-gui/themes`
(yours: a sheet there with the same name wins). **View > Edit theme...**
changes the current theme live and saves it there as a new sheet;
**View > Edit the theme sheet** opens the file in your editor and
**View > Reload the theme** applies your edits.

```ini
[theme]
# the built-in theme the sheet starts from: dark, light or classic
base = dark

[style]
# any of: Alpha DisabledAlpha WindowRounding WindowBorderSize ChildRounding
# ChildBorderSize PopupRounding PopupBorderSize FrameRounding FrameBorderSize
# IndentSpacing ScrollbarSize ScrollbarRounding GrabMinSize GrabRounding
# TabRounding TabBorderSize SeparatorTextBorderSize (numbers) and
# WindowPadding FramePadding ItemSpacing ItemInnerSpacing CellPadding ("x y")
FrameRounding = 4
ItemSpacing = 8 5

[colors]
# Dear ImGui colour names (ImGuiCol_ without the prefix): #RRGGBB or #RRGGBBAA
WindowBg = #2E3440
Text = #ECEFF4
```

Keys that are left out keep the base theme's value. Whether the theme counts
as dark (for the output colours and the function graph) follows `WindowBg`.
