@echo off
setlocal

pushd %~dp0

rem *******Configuration Guard**************
rem Add REM in front of the line below to disable the Configuration Guard (prepare-config.ps1).
set "ENABLE_CONFIG_GUARD=1"
if defined ENABLE_CONFIG_GUARD (
    if defined SEGATOOLS_CONFIG_PATH (
        powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0prepare-config.ps1" -ConfigPath "%SEGATOOLS_CONFIG_PATH%"
    ) else (
        powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0prepare-config.ps1"
    )
    if errorlevel 1 (
        exit /b %errorlevel%
    )
)

if defined SEGATOOLS_CONFIG_PATH (
    for %%I in ("%SEGATOOLS_CONFIG_PATH%") do set "SEGATOOLS_CONFIG_PATH=%%~fI"
) else (
    set "SEGATOOLS_CONFIG_PATH=%~dp0segatools.ini"
)
rem *******End Configuration Guard**************

rem fix openssl issue
set OPENSSL_ia32cap=:~0x20000000


taskkill /f /im amdaemon.exe > nul 2>&1

set AM_CONFIGS=
if exist "config_common.json" set AM_CONFIGS=%AM_CONFIGS% config_common.json
if exist "config_server.json" set AM_CONFIGS=%AM_CONFIGS% config_server.json
if exist "config_client.json" set AM_CONFIGS=%AM_CONFIGS% config_client.json
if exist "config_cvt.json" set AM_CONFIGS=%AM_CONFIGS% config_cvt.json
if exist "config_sp.json" set AM_CONFIGS=%AM_CONFIGS% config_sp.json
if exist "config_hook.json" set AM_CONFIGS=%AM_CONFIGS% config_hook.json

start /min inject_x64.exe -d -k chusanamhook.dll amdaemon.exe -f -c%AM_CONFIGS%

set APP_HOOKS=-k chusanhook.dll
inject_x86.exe -d %APP_HOOKS% chusanApp.exe

taskkill /f /im amdaemon.exe > nul 2>&1

echo.
echo Game processes have terminated
pause

endlocal
