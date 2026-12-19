@echo off
rem Puts SuperSWOS (the OpenSWOS version) in a folder of its own and makes a desktop shortcut.
rem It does not touch OpenSWOS, SWOS United or the SuperSWOS built on SWOS United.
setlocal
title Install SuperSWOS Open
set "NEW=%~dp0SuperSWOS files"
set "DST=%LocalAppData%\Programs\SuperSWOS Open"

echo.
echo  SuperSWOS, by Stu Magoo Games - the version built on OpenSWOS
echo  --------------------------------------------------------------
echo  It goes in a folder of its own:
echo  "%DST%"
echo.
echo  OpenSWOS, SWOS United and your other SuperSWOS will not be changed.
echo.
if not exist "%NEW%\SWOS.exe" goto notunzipped
echo  Press any key to install, or close this window to stop.
pause >nul

echo.
echo  Copying...
robocopy "%NEW%" "%DST%" /E /IS /IT /R:2 /W:2 /NFL /NDL /NJH /NJS /NP >nul
if errorlevel 8 goto failed
powershell -NoProfile -Command "$d=[Environment]::GetFolderPath('Desktop'); $s=(New-Object -ComObject WScript.Shell).CreateShortcut((Join-Path $d 'SuperSWOS Open.lnk')); $s.TargetPath=(Join-Path $env:DST 'SWOS.exe'); $s.WorkingDirectory=$env:DST; $s.Save()" >nul 2>&1
if exist "%SystemRoot%\System32\ie4uinit.exe" "%SystemRoot%\System32\ie4uinit.exe" -show >nul 2>&1
echo.
echo  Done. Start it from the new "SuperSWOS Open" shortcut on your desktop.
echo  If there is no shortcut, open this folder and start SWOS.exe:
echo  "%DST%"
goto end

:notunzipped
echo  The SuperSWOS files are not beside this installer.
echo  Right-click the zip, choose Extract All, then run the installer from the new folder.
goto end
:failed
echo.
echo  Some files could not be copied. Close SuperSWOS if it is running, check there is
echo  free disk space, then run this again.
:end
echo.
echo  Press any key to close.
pause >nul
