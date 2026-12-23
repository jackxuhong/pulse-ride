@echo off
rem Removes Pulse Ride's program, shortcuts and console mode. Profiles, workouts (Data) and routes (Routes) are kept.
setlocal
set "DEST=%~dp0"

tasklist /fi "imagename eq pulseride.exe" | find /i "pulseride.exe" >nul
if errorlevel 1 goto notRunning
echo Pulse Ride is running. Tap Exit in it, then run uninstall again.
pause
exit /b 1
:notRunning

call "%DEST%console-setup.cmd" remove >nul
rmdir /s /q "%APPDATA%\Microsoft\Windows\Start Menu\Programs\PulseRide" 2>nul
del "%USERPROFILE%\Desktop\Pulse Ride.lnk" 2>nul
del "%DEST%pulseride.exe" "%DEST%console-setup.cmd" "%DEST%VERSION" 2>nul
echo Pulse Ride is removed. Your profiles, workouts and routes are still in:
echo   %DEST%
echo Delete that folder to remove them too.
pause
rem Delete this script last; (goto) ends the script first so cmd doesn't look for the next line.
(goto) 2>nul & del "%~f0"
