@echo off
setlocal EnableExtensions DisableDelayedExpansion
pushd "%~dp0.." || exit /b 1
set "UE=C:\Program Files\Epic Games\UE_5.7\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
set "WORK=%CD%\Saved\FireEffects"
if not exist "%WORK%" mkdir "%WORK%"
if not exist "%UE%" goto fail
if not exist "%WORK%" goto fail
call :run create
if errorlevel 1 goto fail
call :run verify
if errorlevel 1 goto fail
type "%WORK%\verify.ok"
echo.
echo Six Niagara systems saved and reloaded.
popd
exit /b 0

:run
set "BJ_FIRE_MODE=%~1"
if exist "%WORK%\%~1.ok" del /q "%WORK%\%~1.ok"
if exist "%WORK%\%~1.ok" exit /b 1
"%UE%" "%CD%\FPS_BoranagaJin.uproject" -EnablePlugins=PythonScriptPlugin,EditorScriptingUtilities -ExecutePythonScript="%CD%\Tools\Python\create_fire_effects.py" -unattended -nop4 -nosplash -nosound -NoLiveCoding -abslog="%WORK%\%~1.log"
if errorlevel 1 exit /b 1
if not exist "%WORK%\%~1.ok" exit /b 1
exit /b 0

:fail
echo Fire asset generation failed. Check the Editor build and logs in "%WORK%".
popd
exit /b 1
