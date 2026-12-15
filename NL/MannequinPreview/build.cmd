@echo off
setlocal
pushd "%~dp0"
if defined VSCMD_VER goto ready
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto missing
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%i"
if not defined VSROOT goto missing
call "%VSROOT%\Common7\Tools\VsDevCmd.bat" -arch=x64 -no_logo || exit /b 1
:ready
if not exist build mkdir build
cd build
set "opts=/nologo /std:c++17 /utf-8 /O2 /MT /EHsc /DNOMINMAX /DUNICODE /D_UNICODE /I..\imgui"
cl %opts% /MP /c ..\imgui\imgui.cpp ..\imgui\imgui_draw.cpp ..\imgui\imgui_tables.cpp ..\imgui\imgui_widgets.cpp ..\imgui\imgui_impl_win32.cpp ..\imgui\imgui_impl_dx11.cpp || exit /b 1
lib /nologo /out:ui.lib imgui.obj imgui_draw.obj imgui_tables.obj imgui_widgets.obj imgui_impl_win32.obj imgui_impl_dx11.obj || exit /b 1
if /i "%~1"=="ui" exit /b 0
cl %opts% /W4 ..\Main.cpp ui.lib /Fe:MannequinPreview.exe /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib dwmapi.lib d3d11.lib dxgi.lib d3dcompiler.lib imm32.lib || exit /b 1
if /i "%~1"=="test" (
    start "" /wait MannequinPreview.exe --test
    if errorlevel 1 exit /b 1
) else if /i not "%~1"=="build" (
    start "" MannequinPreview.exe
)
popd
exit /b 0
:missing
echo Install Visual Studio Build Tools with Desktop development with C++ and the Windows SDK.
exit /b 1
