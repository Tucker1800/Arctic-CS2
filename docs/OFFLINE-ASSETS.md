# Embedded offline assets

Windows builds now embed Ubuntu Regular/Bold, catalogue TSV data, all 2,168
catalogue thumbnails, the ESP scene/mask, courtyard and menu header in the DLL.
No Fonts, assets or catalogue directory is required at runtime. The existing
Runtime-Offsets.json and licence notices are still deployed beside the DLL.

The build generates thumbnails capped at 128 pixels, preserving transparency.
The original artwork is unchanged. The thumbnail payload falls from 70,475,893
bytes to approximately 20,809,764 bytes before resource headers. Small images
whose original compressed representation is smaller retain that representation.
This trades some gallery sharpness for a smaller DLL and smaller GPU textures.
Textures are decoded/uploaded when requested, not all at startup.

Both Visual Studio and CMake run tools/Build-EmbeddedAssets.ps1 automatically.
It uses Windows PowerShell and System.Drawing; no Python, package installation,
Steam image service, internet access, runtime extraction or download cache is
required. Missing thumbnails stay blank; no HTTP request is queued. Catalogue
updates require a rebuild. Other platforms retain their file-based preview path.

The catalogue parser also strips CRLF line endings before hashing image URLs.
This keeps Windows checkouts consistent with the existing thumbnail cache keys.

Run tests/Build-Embedded-Assets-Test.cmd to load the catalogue, check font
resources, decode/upload every unique thumbnail, check all previews and recover
the texture loader from a directory without any asset folders. The existing
tests/Internal_Dx11_Host.cpp checks rendering, resize, renderer-state restoration
and unload in an isolated host. These checks do not verify skin application in
CS2. Skin runtime behavior is unchanged by this asset packaging update.

To use the release, stop/unload the previous DLL first, then use the newly built
ArcticCS2Internal.dll with Runtime-Offsets.json and the shipped licence notices.
