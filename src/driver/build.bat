$bat = @'
@echo off
setlocal
set SRC=%~1
if "%SRC%"=="" set SRC=ArcticMapper.c
set NAME=%~2
if "%NAME%"=="" set NAME=ArcticMapper
set KIT=C:\Program Files (x86)\Windows Kits\10
set KV=10.0.26100.0
set VC=C:\Program Files\Microsoft Visual Studio\18\Community\VC\Tools\MSVC\14.51.36231
set BIN=%VC%\bin\Hostx64\x64
set OUT=%~dp0..\..\x64\Release

"%BIN%\cl.exe" /nologo /c /O2 /GS- /Gs- /Oi /Gy /D_AMD64_ /D_KERNEL_MODE /DBG=0 /guard:cf ^
 /I"%VC%\include" /I"%KIT%\Include\%KV%\km" /I"%KIT%\Include\%KV%\shared" /I"%KIT%\Include\%KV%\ucrt" ^
 /Fo"%OUT%\%NAME%.obj" "%~dp0%SRC%" || exit /b 1

"%BIN%\link.exe" /nologo /DRIVER /SUBSYSTEM:NATIVE,10.00 /MACHINE:X64 ^
 /OUT:"%OUT%\%NAME%.sys" /ENTRY:DriverEntry /DYNAMICBASE /NXCOMPAT /GUARD:CF ^
 /DEBUG /INCREMENTAL:NO /FILEALIGN:0x1000 /ALIGN:0x1000 ^
 /SECTION:.text,ERP /SECTION:.rdata,RP /SECTION:.data,RWP /SECTION:.pdata,RP ^
 /LIBPATH:"%KIT%\Lib\%KV%\km\x64" /LIBPATH:"%VC%\lib\x64" ^
 ntoskrnl.lib hal.lib wdm.lib libcntpr.lib "%OUT%\%NAME%.obj" || exit /b 1

echo BUILD OK
'@
Set-Content -Path C:\Users\Owner\Documents\Cheating\Arctic-CS2\src\driver\build.bat -Value $bat -Encoding ASCII
