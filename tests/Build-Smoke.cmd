@echo off
setlocal
cd /d "%~dp0.."
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "ARCTIC_VS=%%i"
if not defined ARCTIC_VS exit /b 1
call "%ARCTIC_VS%\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64
if errorlevel 1 exit /b 1
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /Zi tests\Internal_Dx11_Host.cpp /Fo:tests\bin\host.obj /Fe:tests\bin\cs2.exe /link /DEBUG
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /Zi tests\Crash_Debugger.cpp /Fo:tests\bin\debugger.obj /Fe:tests\bin\crash_debugger.exe /link /DEBUG
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /Zi tests\Local_Memory_Test.cpp /Fo:tests\bin\memory.obj /Fe:tests\bin\local_memory_test.exe /link /DEBUG
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /MD /Itests\win32_mocks /I. /Ithird_party\imgui tests\Esp_Mock_Test.cpp /Fo:tests\bin\esp.obj /Fe:tests\bin\esp_mock_test.exe Arctic-C.AABDBA90\x64\Release\imgui.obj Arctic-C.AABDBA90\x64\Release\imgui_draw.obj Arctic-C.AABDBA90\x64\Release\imgui_widgets.obj Arctic-C.AABDBA90\x64\Release\imgui_tables.obj Arctic-C.AABDBA90\x64\Release\Particles.obj Arctic-C.AABDBA90\x64\Release\ParticleChams.obj /link user32.lib imm32.lib
if errorlevel 1 exit /b 1
if not exist tests\input-bin mkdir tests\input-bin
cl /nologo /EHsc /std:c++17 /MD /Od /LD tests\Sdl3_Fixture.cpp /Fo:tests\input-bin\fixture.obj /Fe:tests\input-bin\SDL3.dll
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /MD /I. tests\Sdl_Input_Test.cpp SdlMenuInput.cpp /Fo:tests\input-bin\ /Fe:tests\input-bin\sdl_input_test.exe Arctic-C.AABDBA90\x64\Release\buffer.obj Arctic-C.AABDBA90\x64\Release\hook.obj Arctic-C.AABDBA90\x64\Release\trampoline.obj Arctic-C.AABDBA90\x64\Release\hde64.obj /link user32.lib
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /MD /DNOMINMAX tests\Chams_Primitives_Test.cpp /Fo:tests\bin\chams.obj /Fe:tests\bin\chams_primitives_test.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /MD /DNOMINMAX tests\Chams_Ordering_Test.cpp /Fo:tests\bin\ordering.obj /Fe:tests\bin\chams_ordering_test.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /MD /I. /Ithird_party\imgui tests\Weapon_Icons_Test.cpp /Fo:tests\bin\icons.obj /Fe:tests\bin\weapon_icons_test.exe Arctic-C.AABDBA90\x64\Release\imgui.obj Arctic-C.AABDBA90\x64\Release\imgui_draw.obj Arctic-C.AABDBA90\x64\Release\imgui_widgets.obj Arctic-C.AABDBA90\x64\Release\imgui_tables.obj Arctic-C.AABDBA90\x64\Release\Particles.obj Arctic-C.AABDBA90\x64\Release\ParticleChams.obj /link user32.lib imm32.lib
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /MD /DNOMINMAX /I. /Ithird_party\imgui tests\Skin_Runtime_Test.cpp /Fo:tests\bin\inventory.obj /Fe:tests\bin\skin_runtime_test.exe Arctic-C.AABDBA90\x64\Release\game_inventory.obj Arctic-C.AABDBA90\x64\Release\buffer.obj Arctic-C.AABDBA90\x64\Release\hook.obj Arctic-C.AABDBA90\x64\Release\trampoline.obj Arctic-C.AABDBA90\x64\Release\hde64.obj /link user32.lib
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /MD /DNOMINMAX /I. /Ithird_party\imgui tests\Skin_Selection_Sync_Test.cpp /Fo:tests\bin\skin_sync.obj /Fe:tests\bin\skin_selection_sync_test.exe Arctic-C.AABDBA90\x64\Release\imgui.obj Arctic-C.AABDBA90\x64\Release\imgui_draw.obj Arctic-C.AABDBA90\x64\Release\imgui_widgets.obj Arctic-C.AABDBA90\x64\Release\imgui_tables.obj Arctic-C.AABDBA90\x64\Release\Particles.obj Arctic-C.AABDBA90\x64\Release\ParticleChams.obj /link user32.lib imm32.lib
exit /b %errorlevel%


