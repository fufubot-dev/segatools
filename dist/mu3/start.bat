@echo off

pushd %~dp0

if "%SEGATOOLS_CONFIG_PATH%"=="" (
    set "CFG=segatools.ini"
) else (
    set "CFG=%SEGATOOLS_CONFIG_PATH%"
)
set "CFG_EDIT=%CFG%"
for %%I in ("%CFG%") do (
    if exist "%%~dpIsegatools.example.ini" set "CFG_EDIT=%%~dpIsegatools_custom.ini"
)

rem Configuration Guard
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0prepare-config.ps1" -ConfigPath "%CFG%"
if %errorlevel% neq 0 (
    start notepad "%CFG_EDIT%"
    exit /b
)



start /min inject -d -k mu3hook.dll amdaemon.exe -f -c config_common.json config_server.json config_client.json
inject -d -k mu3hook.dll mu3 -screen-fullscreen 0
taskkill /f /im amdaemon.exe > nul 2>&1
