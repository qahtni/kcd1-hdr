@echo off
setlocal EnableExtensions DisableDelayedExpansion
rem KCD HDR BETA 2 - uninstaller for Windows.
rem Works from the game folder (the installer leaves a copy there as KCDHDR-Uninstall.bat)
rem or from the extracted archive (it then finds the game the same way the installer does; or drag
rem the game folder onto this file).
rem What it does:
rem   1. Deletes Bin\Win64\KCDHDR.asi, KCDHDR.ini, KCDHDR.log and KCDHDR.cmd.
rem   2. Deletes Bin\Win64\version.dll and dinput8.dll if they are the loader this mod installed and
rem      no other .asi plugin is left in Bin\Win64 (another plugin would still need them).
rem   3. Deletes KCDHDR-Uninstall.bat from the game folder.
title KCD HDR - uninstall
set "UAL_SIZE=2435816"
set "SELF=%~dp0"
set "SELF=%SELF:~0,-1%"
set "ARG=%~1"
rem the installed copy: only its own game folder, never another copy of the game
if not defined ARG if /i "%~n0"=="KCDHDR-Uninstall" set "ARG=%SELF%"
echo KCD HDR BETA 2 - uninstall
call :findgame
if not defined GAME goto :nogame
echo Game folder: "%GAME%"
tasklist /fi "imagename eq KingdomCome.exe" 2>nul | find /i "KingdomCome.exe" >nul && goto :running

rem a folder (or a link to one) with such a name is not ours and stays: "del" would empty it
for %%F in (KCDHDR.asi KCDHDR.ini KCDHDR.log KCDHDR.cmd KCDHDR.prev.log KCDHDR_trace.txt KCDHDR_shot_out.raw KCDHDR_shot_scene.raw) do call :gone %%F
if exist "%B%\KCDHDR.asi" if not exist "%B%\KCDHDR.asi\" (set "ERR=Could not delete %BN%\KCDHDR.asi. Try right-click, Run as administrator." & goto :fail)
echo Plugin: %BN%\KCDHDR.asi removed.
set "OTHER="
if exist "%B%\*.asi" set "OTHER=1"
rem the loader also looks in every folder inside these three
for %%D in (scripts plugins update) do dir /s /b /a-d "%B%\%%D\*.asi" >nul 2>nul && set "OTHER=1"
set "CUR2="
if exist "%B%\dinput8.dll" for %%F in ("%B%\dinput8.dll") do set "CUR2=%%~zF"
if "%CUR2%"=="%UAL_SIZE%" if not defined OTHER del /f /q "%B%\dinput8.dll" 2>nul
if defined CUR2 if not exist "%B%\dinput8.dll" echo Loader: %BN%\dinput8.dll removed.
if "%CUR2%"=="%UAL_SIZE%" if not defined OTHER if exist "%B%\dinput8.dll" (set "ERR=Could not delete %BN%\dinput8.dll. Try right-click, Run as administrator." & goto :fail)
if not exist "%B%\version.dll" (echo Loader: no version.dll there.& goto :done)
for %%F in ("%B%\version.dll") do set "CUR=%%~zF"
if not "%CUR%"=="%UAL_SIZE%" (echo Loader: %BN%\version.dll is not the file this mod installs. Left alone.& goto :done)
if defined OTHER (echo Loader: another .asi plugin is still in %BN%. The loader is left in place for it.& goto :done)
del /f /q "%B%\version.dll" 2>nul
call :gone Ultimate-ASI-Loader-LICENSE.txt
if exist "%B%\version.dll" (set "ERR=Could not delete %BN%\version.dll. Try right-click, Run as administrator." & goto :fail)
echo Loader: %BN%\version.dll removed.

:done
echo.
echo Done. The game shows its normal picture again.
echo.
pause
if /i "%SELF%"=="%GAME%" goto :delself
if not exist "%GAME%\KCDHDR-Uninstall.bat\" del /q "%GAME%\KCDHDR-Uninstall.bat" 2>nul
exit /b 0
:delself
(goto) 2>nul & del /q "%~f0"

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
echo.
pause
exit /b 1

rem gone NAME: delete the file NAME next to KingdomCome.exe
:gone
if not exist "%B%\%~1\" del /f /q "%B%\%~1" 2>nul
exit /b 0

rem Game folder search: around this file, the dragged folder, then what Steam, GOG and Epic have written down themselves.
rem Sets GAME and B, the folder in Bin that holds KingdomCome.exe (its name differs: Win64, on Epic Win64MasterMasterEpicPGO).
rem Folders are handed over in T and L, not as arguments: "call" reads its line twice, which breaks names with %% or ^^.
@KCD_FINDGAME@
