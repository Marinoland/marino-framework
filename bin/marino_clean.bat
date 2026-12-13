@echo off
setlocal

set "ROOT_DIR=%~dp0.."
for %%I in ("%ROOT_DIR%") do set "ROOT_DIR=%%~fI"
if defined MARINO_FRAMEWORK_HOME set "ROOT_DIR=%MARINO_FRAMEWORK_HOME%"
if not "%ROOT_DIR:~-1%"=="\" set "ROOT_DIR=%ROOT_DIR%\"
if not exist "%ROOT_DIR%bin\marino_clean.bat" (
    echo Set MARINO_FRAMEWORK_HOME to the Marino Framework directory. 1>&2
    exit /b 2
)
if not defined MARINO_APPS set "MARINO_APPS=%USERPROFILE%\code\marino_apps"

if exist "%ROOT_DIR%build" (
    rmdir /s /q "%ROOT_DIR%build"
    if errorlevel 1 exit /b 1
)
for /d %%D in ("%MARINO_APPS%\*") do (
    if exist "%%D\build" (
        rmdir /s /q "%%D\build"
        if errorlevel 1 exit /b 1
    )
)
if exist "%ROOT_DIR%platform\linux\build" (
    rmdir /s /q "%ROOT_DIR%platform\linux\build"
    if errorlevel 1 exit /b 1
)
if exist "%ROOT_DIR%platform\windows\bin" (
    rmdir /s /q "%ROOT_DIR%platform\windows\bin"
    if errorlevel 1 exit /b 1
)
if exist "%ROOT_DIR%platform\windows\obj" (
    rmdir /s /q "%ROOT_DIR%platform\windows\obj"
    if errorlevel 1 exit /b 1
)
if exist "%ROOT_DIR%platform\android\build" (
    rmdir /s /q "%ROOT_DIR%platform\android\build"
    if errorlevel 1 exit /b 1
)
if exist "%ROOT_DIR%platform\android\app\build" (
    rmdir /s /q "%ROOT_DIR%platform\android\app\build"
    if errorlevel 1 exit /b 1
)

echo Build outputs removed.
