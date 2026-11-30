@echo off
REM Registers both architectures. Must run elevated: the TIP identity lives in HKLM.
REM 64-bit regsvr32 writes the 64-bit view, the SysWOW64 one writes Wow6432Node,
REM so 32-bit applications get their own copy of the text service.

setlocal
set HERE=%~dp0

"%SystemRoot%\System32\regsvr32.exe" /s "%HERE%build\tip_x64.dll"
if errorlevel 1 (
    echo tip_x64.dll registration failed
    exit /b 1
)

"%SystemRoot%\SysWOW64\regsvr32.exe" /s "%HERE%build\tip_x86.dll"
if errorlevel 1 (
    echo tip_x86.dll registration failed
    exit /b 1
)

echo LiyanaSekara registered: 64-bit and 32-bit text services.
endlocal
exit /b 0
