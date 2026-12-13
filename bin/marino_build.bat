@echo off
setlocal

set "ROOT_DIR=%~dp0.."
for %%I in ("%ROOT_DIR%") do set "ROOT_DIR=%%~fI"
if defined MARINO_FRAMEWORK_HOME set "ROOT_DIR=%MARINO_FRAMEWORK_HOME%"
if not "%ROOT_DIR:~-1%"=="\" set "ROOT_DIR=%ROOT_DIR%\"
set "MARINO_FRAMEWORK_HOME=%ROOT_DIR%"
set "PLATFORM=%~1"
set "PROJECT=%~2"
set "PROJECT_PATH=%~2"

if /I "%PLATFORM%"=="--help" goto usage
if /I "%PLATFORM%"=="-h" goto usage
if not "%~3"=="" if /I not "%~3"=="--no-serve" goto invalid_usage

if not defined PLATFORM set /p "PLATFORM=Platform (linux/windows/android/web): "
if /I not "%PLATFORM%"=="linux" if /I not "%PLATFORM%"=="windows" if /I not "%PLATFORM%"=="android" if /I not "%PLATFORM%"=="web" goto invalid_platform
if not defined PROJECT_PATH set /p "PROJECT_PATH=Marino Framework project path: "
for %%I in ("%PROJECT_PATH%") do (
    set "PROJECT_DIR=%%~fI"
    set "PROJECT=%%~nxI"
)
call :validate_project
if errorlevel 1 goto invalid_project
python "%ROOT_DIR%tools\check_platform.py" --entry "%PROJECT_DIR%\%PROJECT%.mfproj" --platform "%PLATFORM%"
if errorlevel 1 exit /b 2

pushd "%ROOT_DIR%" || exit /b 1

if /I "%PLATFORM%"=="linux" goto build_linux
if /I "%PLATFORM%"=="windows" goto build_windows
if /I "%PLATFORM%"=="android" goto build_android
goto build_web

:build_linux
set "EXPECTED_CMAKE_DIR=%PROJECT_DIR%\build\linux"
set "EXPECTED_CMAKE_DIR=%EXPECTED_CMAKE_DIR:\=/%"
set "EXPECTED_CMAKE_SOURCE=%ROOT_DIR%platform\linux"
set "EXPECTED_CMAKE_SOURCE=%EXPECTED_CMAKE_SOURCE:\=/%"
if exist "%PROJECT_DIR%\build\linux\CMakeCache.txt" (
    findstr /i /c:"CMAKE_CACHEFILE_DIR:INTERNAL=%EXPECTED_CMAKE_DIR%" "%PROJECT_DIR%\build\linux\CMakeCache.txt" >nul
    if errorlevel 1 rmdir /s /q "%PROJECT_DIR%\build\linux"
)
if exist "%PROJECT_DIR%\build\linux\CMakeCache.txt" (
    findstr /i /c:"CMAKE_HOME_DIRECTORY:INTERNAL=%EXPECTED_CMAKE_SOURCE%" "%PROJECT_DIR%\build\linux\CMakeCache.txt" >nul
    if errorlevel 1 rmdir /s /q "%PROJECT_DIR%\build\linux"
)
cmake -S platform/linux -B "%PROJECT_DIR%\build\linux" -DMARINO_PROJECT=%PROJECT% "-DMARINO_PROJECT_DIR=%PROJECT_DIR%"
if errorlevel 1 goto failed
cmake --build "%PROJECT_DIR%\build\linux"
if errorlevel 1 goto failed
echo Built %PROJECT_DIR%\build\linux\%PROJECT%
goto succeeded

:build_windows
dotnet build platform/windows/Marino.Windows.csproj --artifacts-path "%PROJECT_DIR%\build\windows" /p:EnableWindowsTargeting=true /p:MarinoProject=%PROJECT% "/p:MarinoProjectDir=%PROJECT_DIR%"
if errorlevel 1 goto failed
echo Built %PROJECT_DIR%\build\windows
goto succeeded

:build_android
if not defined ANDROID_HOME if exist "%LOCALAPPDATA%\Android\Sdk\platforms" set "ANDROID_HOME=%LOCALAPPDATA%\Android\Sdk"
if not defined ANDROID_HOME if exist "%USERPROFILE%\Android\Sdk\platforms" set "ANDROID_HOME=%USERPROFILE%\Android\Sdk"
if not defined ANDROID_SDK_ROOT set "ANDROID_SDK_ROOT=%ANDROID_HOME%"
call platform\android\gradlew.bat -p platform\android assembleDebug -PmarinoProject=%PROJECT% "-PmarinoProjectDir=%PROJECT_DIR%"
if errorlevel 1 goto failed
echo Built %PROJECT_DIR%\build\android
goto succeeded

:build_web
set "WEB_DIR=%PROJECT_DIR%\build\web"
if exist "%WEB_DIR%" rmdir /s /q "%WEB_DIR%"
mkdir "%WEB_DIR%" || goto failed
for %%F in ("%ROOT_DIR%platform\web\*") do (
    if /I not "%%~nxF"=="server.js" (
        copy /y "%%F" "%WEB_DIR%\" >nul || goto failed
    )
)
python tools\capabilities.py --project-dir "%PROJECT_DIR%" --web-dir "%WEB_DIR%"
if errorlevel 1 goto failed
python tools\embed_resources.py --platform json --project-dir "%PROJECT_DIR%" --output "%WEB_DIR%\payload.json"
if errorlevel 1 goto failed
python tools\make_icon.py --platform web --project-dir "%PROJECT_DIR%" --output "%WEB_DIR%"
if errorlevel 1 goto failed
echo Built %WEB_DIR%
goto succeeded

:succeeded
popd
exit /b 0

:failed
set "RESULT=%ERRORLEVEL%"
popd
exit /b %RESULT%

:invalid_platform
echo Unknown platform "%PLATFORM%". Choose linux, windows, android, or web. 1>&2
goto invalid_usage

:invalid_project
echo Invalid Marino Framework project path "%PROJECT_PATH%". 1>&2
goto invalid_usage

:invalid_usage
call :show_usage 1>&2
exit /b 2

:usage
call :show_usage
exit /b 0

:show_usage
echo Usage: bin\marino_build.bat [linux^|windows^|android^|web] [project-path] [--no-serve]
echo A project path must contain an entry file named after its directory.
echo If either argument is omitted, the script prompts for it.
echo Each build is written to ^<project-path^>\build\^<platform^>.
echo The web option writes that directory and returns. Run bin\marino_run.bat web to serve it.
echo --no-serve is accepted and does not change the web build.
exit /b 0

:validate_project
if not defined PROJECT_DIR exit /b 1
if not defined PROJECT exit /b 1
for /f "delims=ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._-" %%A in ("%PROJECT%") do exit /b 1
echo.%PROJECT:~0,1%| findstr /r "[A-Za-z0-9]" >nul || exit /b 1
if not exist "%PROJECT_DIR%\%PROJECT%.mfproj" exit /b 1
exit /b 0
