@echo off
REM Removes both architectures. Run elevated, then sign out or restart ctfmon
REM before the keyboard list refreshes.

setlocal
set HERE=%~dp0

"%SystemRoot%\System32\regsvr32.exe" /s /u "%HERE%build\tip_x64.dll"
"%SystemRoot%\SysWOW64\regsvr32.exe" /s /u "%HERE%build\tip_x86.dll"

echo LiyanaSekara unregistered.
endlocal
exit /b 0
