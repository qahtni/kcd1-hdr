# Third-party software

## Dear ImGui

- Project: https://github.com/ocornut/imgui
- Copyright (c) 2014-2026 Omar Cornut
- Version: 1.93.1 (commit 1ddd7ee13d12cf2663ca175141e38398fab39711)
- License: MIT ([third_party/imgui/LICENSE.txt](third_party/imgui/LICENSE.txt), in the release archive `install/Dear-ImGui-LICENSE.txt`)

Draws the settings window. The files in `third_party/imgui/` are unchanged; the demo and the optional extras are left out.

## Ultimate ASI Loader

- Project: https://github.com/ThirteenAG/Ultimate-ASI-Loader
- Author: ThirteenAG
- Version: 10.0.2, x64 (`dinput8.dll` from `Ultimate-ASI-Loader-NoPDB_x64.zip`, sha256 `57ec56390c92a18b82f58855e63c93985e254d1e29d5f75cbc28dc08f96c8a12`)
- License: MIT

It is not stored in this repository. The release archive ships it as `install/version.dll` (the Windows installer also copies it as `dinput8.dll`), together with its license as `install/Ultimate-ASI-Loader-LICENSE.txt`.

## RenoDX

- Project: https://github.com/clshortfuse/renodx

The way the colour of bright parts is kept follows an idea from RenoDX (squeeze the colour into the range of the game's colour chart, look it up, undo the squeeze). The code here is written from scratch, nothing was copied.

## Lilium's HDR analysis (idea only)

- Project: https://github.com/EndlesslyFlowering/ReShade_HDR_shaders
- Author: Lilium (EndlesslyFlowering)
- License of that project: GPL-3.0

The analysis view of this mod shows the same kind of readings as Lilium's ReShade shader, which Steam's Game Mode also offers as "Analysis": brightest, average and darkest spot, colour ranges, a colour diagram and a brightness graph. The idea and the choice of readings are Lilium's. No code or data was taken from that project; the shader and the panel here were written for this mod.
