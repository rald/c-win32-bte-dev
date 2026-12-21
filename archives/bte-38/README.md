# BTE Text Editor

A Win32 API RichEdit text editor written in C (`-std=gnu99 -Os -s`) targeting classic MinGW32 (GCC 6.3.0), structured with lightweight C OOP (vtables/structs) and MVC architecture.

## Build (Classic MinGW32)

```bat
mingw32-make
```

## Features

- **File**: New, Open, Save, Save As, Exit
- **Edit**: Undo/Redo, Copy, Cut, Paste, Select All, Find, Replace, Go To Line:Column, Find/Find Next/Find Prev, Replace/Replace All, Indent/Unindent Selected Text
- **Settings**:
  - Status Bar (CheckBox, default checked)
  - Word Wrap (CheckBox, default checked)
  - Auto-Indent (CheckBox, default checked)
  - Insert Tabs as Spaces (CheckBox, default unchecked)
  - Tab Size (default 4)
