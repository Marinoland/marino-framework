@echo off
setlocal

set "SCRIPT_DIR=%~dp0"
set "ROOT_DIR=%SCRIPT_DIR%.."
for %%I in ("%ROOT_DIR%") do set "ROOT_DIR=%%~fI"
if defined MARINO_FRAMEWORK_HOME set "ROOT_DIR=%MARINO_FRAMEWORK_HOME%"
if not "%ROOT_DIR:~-1%"=="\" set "ROOT_DIR=%ROOT_DIR%\"
set "MARINO_FRAMEWORK_HOME=%ROOT_DIR%"

set "ACTION=%~1"
if not defined ACTION goto usage
if /I "%ACTION%"=="--help" goto usage
if /I "%ACTION%"=="-h" goto usage
shift

if /I "%ACTION%"=="build" goto build_main
if /I "%ACTION%"=="run" goto run_main
if /I "%ACTION%"=="clean" goto clean_main
if /I "%ACTION%"=="preview" goto preview_main

echo Unknown action "%ACTION%". Choose build, run, clean, or preview. 1>&2
goto usage_error

:usage
echo Usage: marino ^<build^|run^|clean^|preview^> [arguments...]
echo.
echo Actions:
echo   build    Build a platform for a project
echo   run      Run an existing platform build
echo   clean    Remove generated build directories
echo   preview  Build and open a disposable preview of one interface
echo.
echo Run "marino.bat build --help", "marino.bat run --help", or "marino.bat clean --help" for details.
exit /b 0

:usage_error
echo Run "marino.bat build --help", "marino.bat run --help", or "marino.bat clean --help" for details. 1>&2
exit /b 2

:build_main
set "PROJECT_PATH=%~1"
set "PLATFORM=%~2"
set "PROJECT="

if /I "%PROJECT_PATH%"=="--help" goto build_usage
if /I "%PROJECT_PATH%"=="-h" goto build_usage
if /I "%PROJECT_PATH%"=="--no-serve" set "PROJECT_PATH=."
if /I "%PROJECT_PATH%"=="linux" set "LEGACY_ORDER=1"
if /I "%PROJECT_PATH%"=="windows" set "LEGACY_ORDER=1"
if /I "%PROJECT_PATH%"=="android" set "LEGACY_ORDER=1"
if /I "%PROJECT_PATH%"=="web" set "LEGACY_ORDER=1"
if defined LEGACY_ORDER (
    set "PLATFORM=%PROJECT_PATH%"
    set "PROJECT_PATH=%~2"
)
if not defined PROJECT_PATH set "PROJECT_PATH=."
if not defined PLATFORM set "PLATFORM=windows"
if not "%~3"=="" if /I not "%~3"=="--no-serve" goto build_invalid_usage
if not "%~2"=="" if /I "%~2"=="--no-serve" set "PLATFORM=windows"

if /I not "%PLATFORM%"=="linux" if /I not "%PLATFORM%"=="windows" if /I not "%PLATFORM%"=="android" if /I not "%PLATFORM%"=="web" goto build_invalid_platform
for %%I in ("%PROJECT_PATH%") do (
    set "PROJECT_DIR=%%~fI"
    set "PROJECT=%%~nxI"
)
call :build_validate_project
if errorlevel 1 goto build_invalid_project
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
if errorlevel 1 goto build_failed
cmake --build "%PROJECT_DIR%\build\linux"
if errorlevel 1 goto build_failed
echo Built %PROJECT_DIR%\build\linux\%PROJECT%
goto build_succeeded

:build_windows
dotnet build platform/windows/Marino.Windows.csproj --artifacts-path "%PROJECT_DIR%\build\windows" /p:EnableWindowsTargeting=true /p:MarinoProject=%PROJECT% "/p:MarinoProjectDir=%PROJECT_DIR%"
if errorlevel 1 goto build_failed
echo Built %PROJECT_DIR%\build\windows
goto build_succeeded

:build_android
if not defined ANDROID_HOME if exist "%LOCALAPPDATA%\Android\Sdk\platforms" set "ANDROID_HOME=%LOCALAPPDATA%\Android\Sdk"
if not defined ANDROID_HOME if exist "%USERPROFILE%\Android\Sdk\platforms" set "ANDROID_HOME=%USERPROFILE%\Android\Sdk"
if not defined ANDROID_SDK_ROOT set "ANDROID_SDK_ROOT=%ANDROID_HOME%"
call platform\android\gradlew.bat -p platform\android assembleDebug -PmarinoProject=%PROJECT% "-PmarinoProjectDir=%PROJECT_DIR%"
if errorlevel 1 goto build_failed
echo Built %PROJECT_DIR%\build\android
goto build_succeeded

:build_web
set "WEB_DIR=%PROJECT_DIR%\build\web"
if exist "%WEB_DIR%" rmdir /s /q "%WEB_DIR%"
mkdir "%WEB_DIR%" || goto build_failed
for %%F in ("%ROOT_DIR%platform\web\*") do (
    if /I not "%%~nxF"=="server.js" (
        copy /y "%%F" "%WEB_DIR%\" >nul || goto build_failed
    )
)
python tools\capabilities.py --project-dir "%PROJECT_DIR%" --web-dir "%WEB_DIR%"
if errorlevel 1 goto build_failed
python tools\embed_resources.py --platform json --project-dir "%PROJECT_DIR%" --output "%WEB_DIR%\payload.json"
if errorlevel 1 goto build_failed
python tools\make_icon.py --platform web --project-dir "%PROJECT_DIR%" --output "%WEB_DIR%"
if errorlevel 1 goto build_failed
echo Built %WEB_DIR%
goto build_succeeded

:build_succeeded
popd
exit /b 0

:build_failed
set "RESULT=%ERRORLEVEL%"
popd
exit /b %RESULT%

:build_invalid_platform
echo Unknown platform "%PLATFORM%". Choose linux, windows, android, or web. 1>&2
goto build_invalid_usage

:build_invalid_project
echo Invalid Marino Framework project path "%PROJECT_PATH%". 1>&2
goto build_invalid_usage

:build_invalid_usage
call :build_show_usage 1>&2
exit /b 2

:build_usage
call :build_show_usage
exit /b 0

:build_show_usage
echo Usage: marino.bat build [project-path] [linux^|windows^|android^|web] [--no-serve]
echo A project path must contain an entry file named after its directory.
echo If either argument is omitted, the script prompts for it.
echo Each build is written to ^<project-path^>\build\^<platform^>.
echo The web option writes that directory and returns. Run marino.bat run project-path web to serve it.
echo --no-serve is accepted and does not change the web build.
exit /b 0

:build_validate_project
if not defined PROJECT_DIR exit /b 1
if not defined PROJECT exit /b 1
for /f "delims=ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._-" %%A in ("%PROJECT%") do exit /b 1
echo.%PROJECT:~0,1%| findstr /r "[A-Za-z0-9]" >nul || exit /b 1
if not exist "%PROJECT_DIR%\%PROJECT%.mfproj" exit /b 1
exit /b 0

:run_main
set "PROJECT_PATH=%~1"
set "PLATFORM=%~2"
set "PROJECT="
set "DETACH=0"
set "STOP=0"

if /I "%PROJECT_PATH%"=="--help" goto run_usage
if /I "%PROJECT_PATH%"=="-h" goto run_usage
if /I "%PROJECT_PATH%"=="--detach" set "PROJECT_PATH=."
if /I "%PROJECT_PATH%"=="--stop" set "PROJECT_PATH=."
if /I "%PROJECT_PATH%"=="linux" set "RUN_LEGACY_ORDER=1"
if /I "%PROJECT_PATH%"=="windows" set "RUN_LEGACY_ORDER=1"
if /I "%PROJECT_PATH%"=="android" set "RUN_LEGACY_ORDER=1"
if /I "%PROJECT_PATH%"=="web" set "RUN_LEGACY_ORDER=1"
if defined RUN_LEGACY_ORDER (
    set "PLATFORM=%PROJECT_PATH%"
    set "PROJECT_PATH=%~2"
)
if not defined PROJECT_PATH set "PROJECT_PATH=."
if not defined PLATFORM set "PLATFORM=windows"
if /I "%~3"=="--detach" set "DETACH=1"
if /I "%~3"=="--stop" set "STOP=1"
if /I "%~2"=="--detach" set "DETACH=1"
if /I "%~2"=="--stop" set "STOP=1"
if /I "%~2"=="--detach" set "PLATFORM=windows"
if /I "%~2"=="--stop" set "PLATFORM=windows"

if /I not "%PLATFORM%"=="linux" if /I not "%PLATFORM%"=="windows" if /I not "%PLATFORM%"=="android" if /I not "%PLATFORM%"=="web" goto run_invalid_platform
if not defined PROJECT_PATH set /p "PROJECT_PATH=Marino Framework project path: "
for %%I in ("%PROJECT_PATH%") do (
    set "PROJECT_DIR=%%~fI"
    set "PROJECT=%%~nxI"
)
call :run_validate_project
if errorlevel 1 goto run_invalid_project

pushd "%ROOT_DIR%" || exit /b 1

if "%STOP%"=="1" goto run_stop_launch

if /I "%PLATFORM%"=="linux" goto run_linux
if /I "%PLATFORM%"=="windows" goto run_windows
if /I "%PLATFORM%"=="android" goto run_android
goto run_web

:run_linux
set "APP=%PROJECT_DIR%\build\linux\%PROJECT%"
if not exist "%APP%" goto run_missing_linux
if "%DETACH%"=="1" (
    set "AW_WD=%CD%"
    set "AW_EXE=%APP%"
    set "AW_ARG1="
    set "AW_ARG2="
    set "AW_ARG3="
    call :run_spawn_detached
    if errorlevel 1 goto run_failed
    goto run_finished
)
"%APP%"
set "RESULT=%ERRORLEVEL%"
popd
exit /b %RESULT%

:run_windows
set "WIN_BASE=%PROJECT_DIR%\build\windows\bin\Marino.Windows"
if exist "%WIN_BASE%\debug\%PROJECT%.exe" (
    if "%DETACH%"=="1" (
        set "AW_WD=%CD%"
        set "AW_EXE=%WIN_BASE%\debug\%PROJECT%.exe"
        set "AW_ARG1="
        set "AW_ARG2="
        set "AW_ARG3="
        call :run_spawn_detached
        if errorlevel 1 goto run_failed
        goto run_finished
    )
    "%WIN_BASE%\debug\%PROJECT%.exe"
    goto run_finished
)
if exist "%WIN_BASE%\release\%PROJECT%.exe" (
    if "%DETACH%"=="1" (
        set "AW_WD=%CD%"
        set "AW_EXE=%WIN_BASE%\release\%PROJECT%.exe"
        set "AW_ARG1="
        set "AW_ARG2="
        set "AW_ARG3="
        call :run_spawn_detached
        if errorlevel 1 goto run_failed
        goto run_finished
    )
    "%WIN_BASE%\release\%PROJECT%.exe"
    goto run_finished
)
if exist "%WIN_BASE%\debug\%PROJECT%.dll" (
    if "%DETACH%"=="1" (
        set "AW_WD=%CD%"
        set "AW_EXE=dotnet"
        set "AW_ARG1=%WIN_BASE%\debug\%PROJECT%.dll"
        set "AW_ARG2="
        set "AW_ARG3="
        call :run_spawn_detached
        if errorlevel 1 goto run_failed
        goto run_finished
    )
    dotnet "%WIN_BASE%\debug\%PROJECT%.dll"
    goto run_finished
)
if exist "%WIN_BASE%\release\%PROJECT%.dll" (
    if "%DETACH%"=="1" (
        set "AW_WD=%CD%"
        set "AW_EXE=dotnet"
        set "AW_ARG1=%WIN_BASE%\release\%PROJECT%.dll"
        set "AW_ARG2="
        set "AW_ARG3="
        call :run_spawn_detached
        if errorlevel 1 goto run_failed
        goto run_finished
    )
    dotnet "%WIN_BASE%\release\%PROJECT%.dll"
    goto run_finished
)
echo No windows build for "%PROJECT%" at %PROJECT_DIR%\build\windows. 1>&2
echo Run marino.bat build "%PROJECT_DIR%" windows first. 1>&2
goto run_failed_status

:run_android
set "APK=%PROJECT_DIR%\build\android\app\outputs\apk\debug\%PROJECT%-debug.apk"
if not exist "%APK%" (
    echo No android build for "%PROJECT%" at %APK%. 1>&2
    echo Run marino.bat build "%PROJECT_DIR%" android first. 1>&2
    goto run_failed_status
)
call :run_find_adb
if errorlevel 1 goto run_failed_status
"%ADB%" devices | findstr /r /c:"	device$" >nul
if errorlevel 1 (
    echo No Android device or emulator is connected. 1>&2
    goto run_failed_status
)
"%ADB%" install -r "%APK%"
if errorlevel 1 goto run_failed
for /f "delims=" %%I in ('python tools\make_icon.py --print-application-id --project-dir "%PROJECT_DIR%"') do set "APP_ID=%%I"
if not defined APP_ID goto run_failed
"%ADB%" shell am force-stop %APP_ID%
"%ADB%" shell am start -n %APP_ID%/org.marino.starter.MainActivity
echo Running %PROJECT% for android.
goto run_finished

:run_web
set "WEB_DIR=%PROJECT_DIR%\build\web"
if not exist "%WEB_DIR%\payload.json" (
    echo No web build for "%PROJECT%" at %WEB_DIR%. 1>&2
    echo Run marino.bat build "%PROJECT_DIR%" web first. 1>&2
    goto run_failed_status
)
if defined PORT (set "WEB_PORT=%PORT%") else set "WEB_PORT=8080"
echo Serving http://127.0.0.1:%WEB_PORT%/
if "%DETACH%"=="1" (
    set "AW_WD=%CD%"
    set "AW_EXE=node"
    set "AW_ARG1=%ROOT_DIR%platform\web\server.js"
    set "AW_ARG2=%WEB_DIR%"
    set "AW_ARG3="
    call :run_spawn_detached
    if errorlevel 1 goto run_failed
    call :run_open_browser
    goto run_finished
)
call :run_open_browser_later
node platform\web\server.js "%WEB_DIR%"
goto run_finished

:run_stop_launch
if /I "%PLATFORM%"=="android" goto run_stop_android
set "AW_PROJECT=%PROJECT%"
set "AW_PLATFORM=%PLATFORM%"
set "AW_PIDFILE=%PROJECT_DIR%\build\%PLATFORM%\run.pid"
call :run_query_stop
if "%AW_STOPPED%"=="STOPPED" (
    echo Stopped %PROJECT% for %PLATFORM%.
) else (
    echo Nothing is running for %PROJECT% on %PLATFORM%.
)
goto run_finished

:run_stop_android
call :run_find_adb
if errorlevel 1 goto run_failed_status
"%ADB%" devices | findstr /r /c:"	device$" >nul
if errorlevel 1 (
    echo No Android device or emulator is connected. 1>&2
    goto run_failed_status
)
for /f "delims=" %%I in ('python tools\make_icon.py --print-application-id --project-dir "%PROJECT_DIR%"') do set "APP_ID=%%I"
if not defined APP_ID goto run_failed
"%ADB%" shell am force-stop %APP_ID%
if errorlevel 1 goto run_failed
echo Stopped %PROJECT% for android.
goto run_finished

:run_open_browser
powershell -NoProfile -WindowStyle Hidden -Command "try { $port = %WEB_PORT%; $url = 'http://127.0.0.1:' + $port + '/'; for ($i = 0; $i -lt 30; $i++) { try { $client = New-Object System.Net.Sockets.TcpClient; $client.Connect('127.0.0.1', [int]$port); $client.Close(); break } catch { Start-Sleep -Milliseconds 100 } }; Start-Process $url; Write-Output ('Opened ' + $url) } catch { [Console]::Error.WriteLine('Could not open a browser for http://127.0.0.1:%WEB_PORT%/.') }"
exit /b 0

:run_open_browser_later
start "" /b powershell -NoProfile -WindowStyle Hidden -Command "try { $port = %WEB_PORT%; $url = 'http://127.0.0.1:' + $port + '/'; for ($i = 0; $i -lt 30; $i++) { try { $client = New-Object System.Net.Sockets.TcpClient; $client.Connect('127.0.0.1', [int]$port); $client.Close(); break } catch { Start-Sleep -Milliseconds 100 } }; Start-Process $url; Write-Output ('Opened ' + $url) } catch { [Console]::Error.WriteLine('Could not open a browser for http://127.0.0.1:%WEB_PORT%/.') }"
exit /b 0

:run_spawn_detached
set "AW_PROJECT=%PROJECT%"
set "AW_PLATFORM=%PLATFORM%"
set "AW_PIDFILE=%PROJECT_DIR%\build\%PLATFORM%\run.pid"
if not exist "%PROJECT_DIR%\build\%PLATFORM%" mkdir "%PROJECT_DIR%\build\%PLATFORM%"
call :run_stop_previous
powershell -NoProfile -ExecutionPolicy Bypass -Command "$ErrorActionPreference='Stop'; $list = New-Object System.Collections.Generic.List[string]; foreach ($name in @('AW_ARG1','AW_ARG2','AW_ARG3')) { $value = [Environment]::GetEnvironmentVariable($name); if ($value) { [void]$list.Add($value) } }; $start = @{ FilePath = $env:AW_EXE; WorkingDirectory = $env:AW_WD; PassThru = $true }; if ($list.Count -gt 0) { $start.ArgumentList = $list.ToArray() }; $p = Start-Process @start; Set-Content -LiteralPath $env:AW_PIDFILE -Value $p.Id; Start-Sleep -Milliseconds 400; if ($p.HasExited) { exit 1 }"
if errorlevel 1 (
    echo The application exited immediately. 1>&2
    exit /b 1
)
exit /b 0

:run_stop_previous
call :run_query_stop
exit /b 0

:run_query_stop
set "AW_STOPPED=IDLE"
if not exist "%AW_PIDFILE%" exit /b 0
set "AW_STOPMARK=%TEMP%\aw-stop-%RANDOM%.txt"
del "%AW_STOPMARK%" 2>nul
powershell -NoProfile -ExecutionPolicy Bypass -Command "try { $raw = Get-Content -LiteralPath $env:AW_PIDFILE -Raw; Remove-Item -LiteralPath $env:AW_PIDFILE -Force -ErrorAction SilentlyContinue; $mark = $env:AW_STOPMARK; $old = ([string]$raw).Trim(); if ($old -match '^\d+$') { $proc = Get-CimInstance Win32_Process -Filter ('ProcessId=' + $old) -ErrorAction SilentlyContinue; if ($proc) { $needle = $env:PROJECT_DIR + '\build\' + $env:AW_PLATFORM; $cmd = [string]$proc.CommandLine; if ($cmd -like ('*' + $needle + '*')) { Stop-Process -Id ([int]$old) -Force -ErrorAction SilentlyContinue; Set-Content -LiteralPath $mark -Value 'STOPPED' -NoNewline; exit 0 } } } ; Set-Content -LiteralPath $mark -Value 'IDLE' -NoNewline } catch { Set-Content -LiteralPath $env:AW_STOPMARK -Value 'IDLE' -NoNewline }"
if exist "%AW_STOPMARK%" set /p AW_STOPPED=<"%AW_STOPMARK%"
if exist "%AW_STOPMARK%" del "%AW_STOPMARK%"
exit /b 0

:run_finished
set "RESULT=%ERRORLEVEL%"
popd
exit /b %RESULT%

:run_failed
set "RESULT=%ERRORLEVEL%"
popd
exit /b %RESULT%

:run_failed_status
popd
exit /b 1

:run_missing_linux
echo No linux build for "%PROJECT%" at %PROJECT_DIR%\build\linux\%PROJECT%. 1>&2
echo Run marino.bat build "%PROJECT_DIR%" linux first. 1>&2
goto run_failed_status

:run_find_adb
set "ADB="
for /f "delims=" %%A in ('where adb 2^>nul') do (
    if not defined ADB set "ADB=%%A"
)
if defined ADB exit /b 0
if defined ANDROID_HOME if exist "%ANDROID_HOME%\platform-tools\adb.exe" (
    set "ADB=%ANDROID_HOME%\platform-tools\adb.exe"
    exit /b 0
)
if defined ANDROID_SDK_ROOT if exist "%ANDROID_SDK_ROOT%\platform-tools\adb.exe" (
    set "ADB=%ANDROID_SDK_ROOT%\platform-tools\adb.exe"
    exit /b 0
)
if exist "%LOCALAPPDATA%\Android\Sdk\platform-tools\adb.exe" (
    set "ADB=%LOCALAPPDATA%\Android\Sdk\platform-tools\adb.exe"
    exit /b 0
)
echo adb was not found. Install Android platform-tools or set ANDROID_HOME. 1>&2
exit /b 1

:run_invalid_platform
echo Unknown platform "%PLATFORM%". Choose linux, windows, android, or web. 1>&2
goto run_invalid_usage

:run_invalid_project
echo Invalid Marino Framework project path "%PROJECT_PATH%." 1>&2
goto run_invalid_usage

:run_invalid_usage
call :run_show_usage 1>&2
exit /b 2

:run_usage
call :run_show_usage
exit /b 0

:run_show_usage
echo Usage: marino.bat run [project-path] [linux^|windows^|android^|web] [--detach^|--stop]
echo A project path must contain an entry file named after its directory.
echo If either argument is omitted, the script prompts for it.
echo The script launches the existing build in ^<project-path^>\build\^<platform^>.
echo Run marino.bat build first if that build does not exist.
echo The web option serves that directory at http://127.0.0.1:8080/ and tries to
echo open it in a browser. Set PORT to use another port.
echo --detach starts the application and returns. The next detach for the same
echo project and platform stops the previous one.
echo --stop ends that detached launch and returns. It does not need a build.
echo Web stops the server. Android force-stops the installed app. If nothing
echo from that launch is running, the script says so and returns.
echo The android option installs the debug APK and starts it.
exit /b 0

:run_validate_project
if not defined PROJECT_DIR exit /b 1
if not defined PROJECT exit /b 1
for /f "delims=ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._-" %%A in ("%PROJECT%") do exit /b 1
echo.%PROJECT:~0,1%| findstr /r "[A-Za-z0-9]" >nul || exit /b 1
if not exist "%PROJECT_DIR%\%PROJECT%.mfproj" exit /b 1
exit /b 0

:clean_main
if /I "%~1"=="--help" goto clean_usage
if /I "%~1"=="-h" goto clean_usage
if not "%~1"=="" goto clean_invalid_usage

if not exist "%ROOT_DIR%bin\marino.bat" (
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
exit /b 0

:clean_usage
echo Usage: marino.bat clean
echo Remove generated build directories from the framework and Marino apps.
exit /b 0

:clean_invalid_usage
echo Usage: marino.bat clean 1>&2
exit /b 2

:preview_main
python "%ROOT_DIR%tools\preview_app.py" --platform "%~1" --project "%~2" --ui "%~3"
exit /b %ERRORLEVEL%
