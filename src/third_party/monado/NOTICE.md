# Monado Next prompt painter

`prompts.py` contains the glyph painter and its constants from Monado Next 0.1.7,
`tools/prompt_atlases.py`, licensed GPL-3.0-or-later.
Source: https://github.com/danekon1/monado-next/blob/v0.1.7/tools/prompt_atlases.py

Only the drawing routines are included. No game artwork or atlas data is bundled.
`key_prompts.h` adapts the same keyboard/mouse drawing routines and stroke
lettering to C++ so remapped prompts can render during play without Python.
Local correction: C and G use the intended lower-left curve point instead of
the upstream stroke that crossed diagonally through the letter interior.
The DLL build renders these native vectors at 96 pixels before UI scaling,
avoiding the compression and small cells of the launch-time game atlas.
