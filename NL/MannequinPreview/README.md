# Mannequin preview

A standalone C++17 Windows demo with Dear ImGui and Direct3D 11. It draws an original articulated mannequin with three editable product annotations. Everything runs locally. It does not read a game, load a DLL supplied by the user, or depend on any extracted assets.

![Screenshot of the test render](preview.png)

## Run

Double-click `build.cmd` to compile and open the demo. This needs Visual Studio or Build Tools with **Desktop development with C++** and the Windows SDK. The script finds MSVC with vswhere. The ImGui sources and their MIT licence are included under `imgui`.

- `build.cmd build` compiles without opening a window.
- `build.cmd test` renders offscreen with Windows' software Direct3D driver (WARP). See `build/test.txt` and the three BMP frames in that directory.
- After a successful build, open `build/MannequinPreview.exe` directly.

## Controls

| Action | Result |
| --- | --- |
| Drag the scene | Turn or tilt the mannequin |
| Scroll over the scene | Zoom |
| Drag a label | Reposition its caption |
| Scroll over a label | Change that label's text size |
| Right-click a label | Edit its caption, size or accent |
| Select a row on the right | Edit the same label in the panel |
| Click a checkbox | Show or hide a label |

The front view button resets the camera. Reset all also resets annotations and motion. Settings last for this session. The stride is a looping in-place pose study. Callouts are diagram annotations, so they remain visible when their anchors turn away.

## Source map

- **PreviewPanel.h** handles the ImGui viewport, hit-testing, inspector and popup. The drag target is chosen at mouse-down, so crossing another label does not switch targets. Annotations use normalised canvas positions to survive a resize.
- **Mannequin.h** builds a mesh from elliptical sections. Its three anchor points move with the head, torso and knee. The camera uses orthographic projection.
- **StudioTexture.h** draws the mesh into a dedicated colour target with a depth buffer. It resolves the result to a shader resource view before ImGui reads the texture. The projected anchors use the same camera as the mesh.
- **Main.cpp** owns the Win32 window, device, frame loop and offscreen tests. This example owns the full rendering context. Its 3D pass sets graphics state and unbinds the render target. The window pass binds its own target afterwards.

The full demo uses `PreviewPanel::draw`. The smaller `PreviewPanel::viewport` method draws only the scene and labels at the current ImGui cursor. Keep each panel alive between frames. Reusing one instance for multiple simultaneous views would overwrite the same texture before ImGui draws it.

## Evidence from the supplied file

The localised help text in `observations/en.json` confirms moving items with the left mouse button, editing with the right button and resizing with the wheel. The Chinese title means “Real-time ESP Preview”. The Russian and English names describe an interactive preview. The three unmodified sets of preview strings are for reference only.

All 63 readable player-model paths were adjacent to inventory metadata. None established that the menu loads a 3D character. No readable preview help described a camera, orbit control or animation. The rendering approach, mannequin, motions and camera controls in this demo are original design choices. No rendering source code was recovered from the DLL.
