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


.\inject.exe -k .\idzhook.dll .\InitialD0_DX11_Nu.exe
.\inject.exe -d -k .\idzhook.dll .\amdaemon.exe -c configDHCP_Final_Common.json configDHCP_Final_JP.json configDHCP_Final_JP_ST1.json configDHCP_Final_JP_ST2.json configDHCP_Final_EX.json configDHCP_Final_EX_ST1.json configDHCP_Final_EX_ST2.json

echo.
echo Game processes have terminated
pause
