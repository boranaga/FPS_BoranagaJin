@echo off
setlocal EnableExtensions DisableDelayedExpansion
pushd "%~dp0.." || exit /b 1
set "UE=C:\Program Files\Epic Games\UE_5.7\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
set "PROJECT=%CD%\FPS_BoranagaJin.uproject"
set "SCRIPT=%CD%\Tools\Python\create_boranaga_3deck.py"
set "WORK=%CD%\Saved\Boranaga3Deck"
set "DEST=Content\LevelS\Boranaga\LV_Boranaga_5_3Deck.umap"
if not exist "%WORK%" mkdir "%WORK%"
if not exist "%WORK%" goto fail
for %%F in ("%UE%" "%PROJECT%" "%SCRIPT%" "Content\LevelS\Boranaga\LV_Boranaga_5.umap") do (
    if not exist "%%~F" (
        echo Missing file: "%%~F"
        goto fail
    )
)
if exist "%DEST%" (
    echo Existing map will not be overwritten.
    if not exist "%WORK%\manifest.json" goto fail
    goto verify
)
echo [1/2] Creating upper and lower decks. Keep the project closed until this finishes.
call :editor create
if errorlevel 1 goto fail
if not exist "%DEST%" goto fail
:verify
echo [2/2] Reopening the map in a fresh editor for verification...
call :editor verify
if errorlevel 1 goto fail
type "%WORK%\verify.ok"
echo.
echo SUCCESS - %DEST%
popd
pause
exit /b 0

:editor
set "BORANAGA_DECK_MODE=%~1"
if exist "%WORK%\%~1.ok" del "%WORK%\%~1.ok"
if exist "%WORK%\%~1.ok" exit /b 1
if exist "%WORK%\error.txt" del "%WORK%\error.txt"
"%UE%" "%PROJECT%" -EnablePlugins=PythonScriptPlugin,EditorScriptingUtilities -ExecutePythonScript="%SCRIPT%" -unattended -nop4 -nosplash -nosound -NoLiveCoding -abslog="%WORK%\%~1.log"
if not "%ERRORLEVEL%"=="0" exit /b 1
if not exist "%WORK%\%~1.ok" exit /b 1
exit /b 0

:fail
echo FAILED - see "%WORK%" for logs.
if exist "%WORK%\error.txt" type "%WORK%\error.txt"
popd
pause
exit /b 1
