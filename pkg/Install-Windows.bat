@echo off
setlocal EnableExtensions DisableDelayedExpansion
rem KCD HDR BETA 1 - installer for Windows.
rem Double-click it in the extracted archive, wherever that is (for example Downloads).
rem It finds the game itself: in every Steam library, else in the GOG Galaxy and Epic default
rem folders. To pick a folder yourself, drag the game folder onto this file.
rem What it does (nothing else):
rem   1. Checks the game is closed.
rem   2. Copies install\KCDHDR.asi (the mod), install\KCDHDR.ini (its settings, kept if you
rem      already have one) and install\version.dll (Ultimate ASI Loader) to Bin\Win64, next to
rem      KingdomCome.exe. The loader goes in twice, as version.dll and as dinput8.dll (reason below).
rem      A different version.dll or dinput8.dll that is already there is left alone.
rem   3. Copies the uninstaller to the game folder as KCDHDR-Uninstall.bat.
rem No game file is changed. Windows needs no launch option: it loads version.dll from the game
rem folder by itself. Files are recognised by their exact size in bytes.
title KCD HDR - install
set "ASI_SIZE=@ASI_SIZE@"
set "UAL_SIZE=2435816"
set "SELF=%~dp0"
set "SELF=%SELF:~0,-1%"
set "ARG=%~1"
echo KCD HDR BETA 1 - install
call :findgame
if not defined GAME goto :nogame
echo Game folder: "%GAME%"
tasklist /fi "imagename eq KingdomCome.exe" 2>nul | find /i "KingdomCome.exe" >nul && goto :running
if not exist "%SELF%\install\KCDHDR.asi" (set "ERR=install\KCDHDR.asi is missing from the extracted folder." & goto :fail)
if not exist "%SELF%\install\KCDHDR.ini" (set "ERR=install\KCDHDR.ini is missing from the extracted folder." & goto :fail)
if not exist "%SELF%\install\version.dll" (set "ERR=install\version.dll is missing from the extracted folder." & goto :fail)
for %%F in ("%SELF%\install\KCDHDR.asi") do set "SZ=%%~zF"
if not "%SZ%"=="%ASI_SIZE%" (set "ERR=install\KCDHDR.asi is damaged. Download the mod again." & goto :fail)
for %%F in ("%SELF%\install\version.dll") do set "SZ=%%~zF"
if not "%SZ%"=="%UAL_SIZE%" (set "ERR=install\version.dll is damaged. Download the mod again." & goto :fail)

rem Delete before each copy: a file that is a link into another folder must not change that folder
del /f /q "%B%\KCDHDR.asi" 2>nul
copy /y /b "%SELF%\install\KCDHDR.asi" "%B%\KCDHDR.asi" >nul || goto :copyfail
del /q "%B%\KCDHDR.log" 2>nul
echo Plugin: %BN%\KCDHDR.asi copied.
if exist "%B%\KCDHDR.ini" (echo Settings: %BN%\KCDHDR.ini is already there. Kept.& goto :loader)
del /f /q "%B%\KCDHDR.ini" 2>nul
copy /y "%SELF%\install\KCDHDR.ini" "%B%\KCDHDR.ini" >nul || goto :copyfail
echo Settings: %BN%\KCDHDR.ini copied.
:loader
rem The loader goes in twice: on some PCs another program loads the Windows version.dll first and ours is skipped
rem (no KCDHDR.log, no error). The game also asks for dinput8.dll by name, so the same file under that name is the fallback.
set "CUR2="
if exist "%B%\dinput8.dll" for %%F in ("%B%\dinput8.dll") do set "CUR2=%%~zF"
if defined CUR2 if not "%CUR2%"=="%UAL_SIZE%" (echo Loader: %BN%\dinput8.dll is already there and is a different file. Left alone.& goto :loader1)
del /f /q "%B%\dinput8.dll" 2>nul
copy /y /b "%SELF%\install\version.dll" "%B%\dinput8.dll" >nul || goto :copyfail
echo Loader: %BN%\dinput8.dll copied, a second copy of the loader.
:loader1
set "CUR="
if exist "%B%\version.dll" for %%F in ("%B%\version.dll") do set "CUR=%%~zF"
if defined CUR if not "%CUR%"=="%UAL_SIZE%" goto :foreign
del /f /q "%B%\version.dll" 2>nul
copy /y /b "%SELF%\install\version.dll" "%B%\version.dll" >nul || goto :copyfail
del /f /q "%B%\Ultimate-ASI-Loader-LICENSE.txt" 2>nul
copy /y "%SELF%\install\Ultimate-ASI-Loader-LICENSE.txt" "%B%\Ultimate-ASI-Loader-LICENSE.txt" >nul 2>nul
echo Loader: %BN%\version.dll copied (Ultimate ASI Loader).
goto :uninstaller
:foreign
echo Loader: %BN%\version.dll is already there and is a different file. Left alone.
echo         If it is an ASI loader, the mod loads through it. Check %BN%\KCDHDR.log after a start.

:uninstaller
del /f /q "%GAME%\KCDHDR-Uninstall.bat" 2>nul
copy /y "%SELF%\Uninstall-Windows.bat" "%GAME%\KCDHDR-Uninstall.bat" >nul && echo Uninstaller copied to the game folder: KCDHDR-Uninstall.bat
if exist "%B%\KCDDLSS.asi" (pushd "%B%" & (findstr /m /c:"KCDDLSS_OwnsSwapChain" KCDDLSS.asi >nul 2>nul || type KCDDLSS.asi 2>nul | findstr /m /c:"KCDDLSS_OwnsSwapChain" >nul 2>nul || echo NOTE: the DLSS mod in %BN% is older than 1.2.0. KCD HDR stays off next to it: update the DLSS mod to 1.2.0 or newer.) & popd)
echo.
echo Done. No launch options are needed on Windows. Start the game.
echo Settings in the game: F10, or both controller sticks pressed. HDR has to be on in Windows; the mod can switch it on there.
echo.
pause
exit /b 0

:copyfail
set "ERR=Could not copy into %BN% (no permission?). Try right-click, Run as administrator."
goto :fail
:nogame
set "ERR=Kingdom Come: Deliverance not found. Drag the game folder (the one with Bin, Data and Engine) onto this file."
goto :fail
:running
set "ERR=The game is running. Close it first."
:fail
echo.
setlocal EnableDelayedExpansion
echo ERROR: !ERR!
endlocal
echo Nothing more was changed.
echo.
pause
exit /b 1

rem Game folder search: around this file, the dragged folder, then what Steam, GOG and Epic have written down themselves.
rem Sets GAME and B, the folder in Bin that holds KingdomCome.exe (its name differs: Win64, on Epic Win64MasterMasterEpicPGO).
rem Folders are handed over in T and L, not as arguments: "call" reads its line twice, which breaks names with %% or ^^.
@KCD_FINDGAME@
