@echo off
rem Installs or upgrades Pulse Ride for this Windows user; no admin needed.
rem Profiles, workouts (Data) and GPX routes (Routes) in the install folder are kept on upgrade.
rem install.cmd /update is how the app updates itself: wait for it to quit, no questions, then start the new version.
setlocal
set "SRC=%~dp0"
set "DEST=%LOCALAPPDATA%\Programs\PulseRide"
set "MENU=%APPDATA%\Microsoft\Windows\Start Menu\Programs\PulseRide"
set "DESK=%USERPROFILE%\Desktop"
set "V="
for /f %%v in ('type "%SRC%VERSION"') do set "V=%%v"
set "UPDATE="
if /i "%~1"=="/update" set "UPDATE=1"

set /a TRIES=0
:checkRunning
tasklist /fi "imagename eq pulseride.exe" | find /i "pulseride.exe" >nul
if errorlevel 1 goto notRunning
set /a TRIES+=1
rem ping waits about a second; timeout.exe needs a console that accepts input.
if defined UPDATE if %TRIES% lss 30 (ping -n 2 127.0.0.1 >nul & goto checkRunning)
echo Pulse Ride is running. Tap Exit in it, then run install.cmd again.
goto end
:notRunning

if not exist "%DEST%" mkdir "%DEST%"

rem First install: bring over the profiles, workouts and routes of Echelon Console, the app this one grew out of.
rem Echelon Console and its files stay as they are.
set "COPIED="
set "OLD=%LOCALAPPDATA%\Programs\Echelon Console"
if exist "%DEST%\Data" goto dataReady
if not exist "%OLD%\Data" goto dataReady
tasklist /fi "imagename eq echelon_console.exe" | find /i "echelon_console.exe" >nul
if errorlevel 1 goto copyData
echo Echelon Console is running. Tap Exit in it, then run install.cmd again, so its data can be copied.
goto end
:copyData
rem Copied under another name first, so a copy that stops halfway is never taken for the real data.
if exist "%DEST%\Data.tmp" rmdir /s /q "%DEST%\Data.tmp"
xcopy /e /y /q /i "%OLD%\Data" "%DEST%\Data.tmp" >nul || goto failed
ren "%DEST%\Data.tmp" Data || goto failed
if not exist "%DEST%\Routes" if exist "%OLD%\Routes" xcopy /e /y /q /i "%OLD%\Routes" "%DEST%\Routes" >nul
set "COPIED=1"
:dataReady

if not exist "%DEST%\Routes" mkdir "%DEST%\Routes"
for %%f in (pulseride.exe console-setup.cmd uninstall.cmd VERSION) do (
    copy /y "%SRC%%%f" "%DEST%\" >nul || goto failed
)
if not exist "%MENU%" mkdir "%MENU%"
powershell -NoProfile -Command "$w = New-Object -ComObject WScript.Shell; function L($p, $t) { $s = $w.CreateShortcut($p); $s.TargetPath = $t; $s.WorkingDirectory = $env:DEST; $s.Save() }; $exe = $env:DEST + '\pulseride.exe'; L ($env:MENU + '\Pulse Ride.lnk') $exe; L ($env:DESK + '\Pulse Ride.lnk') $exe; L ($env:MENU + '\Pulse Ride Routes folder.lnk') ($env:DEST + '\Routes'); L ($env:MENU + '\Uninstall Pulse Ride.lnk') ($env:DEST + '\uninstall.cmd')"
if errorlevel 1 goto failed
if defined UPDATE goto started

echo Installed Pulse Ride %V% in:
echo   %DEST%
echo with shortcuts on the desktop and in the Start menu, including "Pulse Ride Routes folder" for GPX files.
echo.
if defined COPIED echo Your profiles, workouts and routes from Echelon Console were copied. Echelon Console still has its own.
echo.
choice /c yn /m "Start Pulse Ride by itself when you sign in (console mode)"
if errorlevel 2 goto end
call "%DEST%\console-setup.cmd"
goto end

:started
echo Updated Pulse Ride to %V%. Starting it...
start "" /d "%DEST%" "%DEST%\pulseride.exe"
exit /b 0

:failed
echo Install failed: couldn't copy files or make shortcuts in %DEST%.
:end
pause
