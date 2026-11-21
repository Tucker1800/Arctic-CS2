@echo off
setlocal
set SRC=%~1
set NAME=%~2
set KIT=C:\Program Files (x86)\Windows Kits\10
set KV=10.0.26100.0
set VC=C:\Program Files\Microsoft Visual Studio\18\Community\VC\Tools\MSVC\14.51.36231
set BIN=%VC%\bin\Hostx64\x64
set OUT=%~dp0..\..\x64\Release
"%BIN%\cl.exe" /nologo /c /O2 /GS- /Gs- /guard:cf /D_AMD64_ /D_KERNEL_MODE /I"%VC%\include" /I"%KIT%\Include\%KV%\km" /I"%KIT%\Include\%KV%\shared" /I"%KIT%\Include\%KV%\ucrt" /Fo"%OUT%\%NAME%.obj" "%~dp0%SRC%" || exit /b 1
"%BIN%\link.exe" /nologo /DRIVER /SUBSYSTEM:NATIVE,10.00 /VERSION:10.0 /MACHINE:X64 /OUT:"%OUT%\%NAME%.sys" /ENTRY:DriverEntry /DYNAMICBASE /NXCOMPAT /GUARD:CF /FILEALIGN:0x1000 /ALIGN:0x1000 /LIBPATH:"%KIT%\Lib\%KV%\km\x64" /LIBPATH:"%VC%\lib\x64" ntoskrnl.lib hal.lib wdm.lib libcntpr.lib "%OUT%\%NAME%.obj" || exit /b 1
echo BUILD OK
