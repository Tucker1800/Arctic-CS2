@echo off
setlocal
cd /d "%~dp0"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (
 echo Install Visual Studio 2022 Desktop development with C++ and the Windows SDK.
 exit /b 1
)
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "ARCTIC_VS=%%i"
if not defined ARCTIC_VS exit /b 1
call "%ARCTIC_VS%\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64
if errorlevel 1 exit /b 1
msbuild Arctic-CS2-External.sln /m /t:Rebuild /p:Configuration=Release /p:Platform=x64
exit /b %errorlevel%
