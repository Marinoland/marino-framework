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
set "DETACH=0"
set "STOP=0"

if /I "%PLATFORM%"=="--help" goto usage
if /I "%PLATFORM%"=="-h" goto usage
if /I "%~3"=="--detach" set "DETACH=1"
if /I "%~3"=="--stop" set "STOP=1"
if not "%~3"=="" if /I not "%~3"=="--detach" if /I not "%~3"=="--stop" goto invalid_usage

if not defined PLATFORM set /p "PLATFORM=Platform (linux/windows/android/web): "

if /I not "%PLATFORM%"=="linux" if /I not "%PLATFORM%"=="windows" if /I not "%PLATFORM%"=="android" if /I not "%PLATFORM%"=="web" goto invalid_platform
if not defined PROJECT_PATH set /p "PROJECT_PATH=Marino Framework project path: "
for %%I in ("%PROJECT_PATH%") do (
    set "PROJECT_DIR=%%~fI"
    set "PROJECT=%%~nxI"
)
call :validate_project
if errorlevel 1 goto invalid_project

pushd "%ROOT_DIR%" || exit /b 1

if "%STOP%"=="1" goto stop_launch

if /I "%PLATFORM%"=="linux" goto run_linux
if /I "%PLATFORM%"=="windows" goto run_windows
if /I "%PLATFORM%"=="android" goto run_android
goto run_web

:run_linux
set "APP=%PROJECT_DIR%\build\linux\%PROJECT%"
if not exist "%APP%" goto missing_linux
if "%DETACH%"=="1" (
    set "AW_WD=%CD%"
    set "AW_EXE=%APP%"
    set "AW_ARG1="
    set "AW_ARG2="
    set "AW_ARG3="
    call :spawn_detached
    if errorlevel 1 goto failed
    goto finished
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
        call :spawn_detached
        if errorlevel 1 goto failed
        goto finished
    )
    "%WIN_BASE%\debug\%PROJECT%.exe"
    goto finished
)
if exist "%WIN_BASE%\release\%PROJECT%.exe" (
    if "%DETACH%"=="1" (
        set "AW_WD=%CD%"
        set "AW_EXE=%WIN_BASE%\release\%PROJECT%.exe"
        set "AW_ARG1="
        set "AW_ARG2="
        set "AW_ARG3="
        call :spawn_detached
        if errorlevel 1 goto failed
        goto finished
    )
    "%WIN_BASE%\release\%PROJECT%.exe"
    goto finished
)
if exist "%WIN_BASE%\debug\%PROJECT%.dll" (
    if "%DETACH%"=="1" (
        set "AW_WD=%CD%"
        set "AW_EXE=dotnet"
        set "AW_ARG1=%WIN_BASE%\debug\%PROJECT%.dll"
        set "AW_ARG2="
        set "AW_ARG3="
        call :spawn_detached
        if errorlevel 1 goto failed
        goto finished
    )
    dotnet "%WIN_BASE%\debug\%PROJECT%.dll"
    goto finished
)
if exist "%WIN_BASE%\release\%PROJECT%.dll" (
    if "%DETACH%"=="1" (
        set "AW_WD=%CD%"
        set "AW_EXE=dotnet"
        set "AW_ARG1=%WIN_BASE%\release\%PROJECT%.dll"
        set "AW_ARG2="
        set "AW_ARG3="
        call :spawn_detached
        if errorlevel 1 goto failed
        goto finished
    )
    dotnet "%WIN_BASE%\release\%PROJECT%.dll"
    goto finished
)
echo No windows build for "%PROJECT%" at %PROJECT_DIR%\build\windows. 1>&2
echo Run bin\marino_build.bat windows "%PROJECT_DIR%" first. 1>&2
goto failed_status

:run_android
set "APK=%PROJECT_DIR%\build\android\app\outputs\apk\debug\%PROJECT%-debug.apk"
if not exist "%APK%" (
    echo No android build for "%PROJECT%" at %APK%. 1>&2
    echo Run bin\marino_build.bat android "%PROJECT_DIR%" first. 1>&2
    goto failed_status
)
call :find_adb
if errorlevel 1 goto failed_status
"%ADB%" devices | findstr /r /c:"	device$" >nul
if errorlevel 1 (
    echo No Android device or emulator is connected. 1>&2
    goto failed_status
)
"%ADB%" install -r "%APK%"
if errorlevel 1 goto failed
for /f "delims=" %%I in ('python tools\make_icon.py --print-application-id --project-dir "%PROJECT_DIR%"') do set "APP_ID=%%I"
if not defined APP_ID goto failed
"%ADB%" shell am force-stop %APP_ID%
"%ADB%" shell am start -n %APP_ID%/org.marino.starter.MainActivity
echo Running %PROJECT% for android.
goto finished

:run_web
set "WEB_DIR=%PROJECT_DIR%\build\web"
if not exist "%WEB_DIR%\payload.json" (
    echo No web build for "%PROJECT%" at %WEB_DIR%. 1>&2
    echo Run bin\marino_build.bat web "%PROJECT_DIR%" first. 1>&2
    goto failed_status
)
if defined PORT (set "WEB_PORT=%PORT%") else set "WEB_PORT=8080"
echo Serving http://127.0.0.1:%WEB_PORT%/
if "%DETACH%"=="1" (
    set "AW_WD=%CD%"
    set "AW_EXE=node"
    set "AW_ARG1=%ROOT_DIR%platform\web\server.js"
    set "AW_ARG2=%WEB_DIR%"
    set "AW_ARG3="
    call :spawn_detached
    if errorlevel 1 goto failed
    call :open_browser
    goto finished
)
call :open_browser_later
node platform\web\server.js "%WEB_DIR%"
goto finished

:stop_launch
if /I "%PLATFORM%"=="android" goto stop_android
set "AW_PROJECT=%PROJECT%"
set "AW_PLATFORM=%PLATFORM%"
set "AW_PIDFILE=%PROJECT_DIR%\build\%PLATFORM%\run.pid"
call :query_stop
if "%AW_STOPPED%"=="STOPPED" (
    echo Stopped %PROJECT% for %PLATFORM%.
) else (
    echo Nothing is running for %PROJECT% on %PLATFORM%.
)
goto finished

:stop_android
call :find_adb
if errorlevel 1 goto failed_status
"%ADB%" devices | findstr /r /c:"	device$" >nul
if errorlevel 1 (
    echo No Android device or emulator is connected. 1>&2
    goto failed_status
)
for /f "delims=" %%I in ('python tools\make_icon.py --print-application-id --project-dir "%PROJECT_DIR%"') do set "APP_ID=%%I"
if not defined APP_ID goto failed
"%ADB%" shell am force-stop %APP_ID%
if errorlevel 1 goto failed
echo Stopped %PROJECT% for android.
goto finished

:open_browser
powershell -NoProfile -WindowStyle Hidden -Command "try { $port = %WEB_PORT%; $url = 'http://127.0.0.1:' + $port + '/'; for ($i = 0; $i -lt 30; $i++) { try { $client = New-Object System.Net.Sockets.TcpClient; $client.Connect('127.0.0.1', [int]$port); $client.Close(); break } catch { Start-Sleep -Milliseconds 100 } }; Start-Process $url; Write-Output ('Opened ' + $url) } catch { [Console]::Error.WriteLine('Could not open a browser for http://127.0.0.1:%WEB_PORT%/.') }"
exit /b 0

:open_browser_later
start "" /b powershell -NoProfile -WindowStyle Hidden -Command "try { $port = %WEB_PORT%; $url = 'http://127.0.0.1:' + $port + '/'; for ($i = 0; $i -lt 30; $i++) { try { $client = New-Object System.Net.Sockets.TcpClient; $client.Connect('127.0.0.1', [int]$port); $client.Close(); break } catch { Start-Sleep -Milliseconds 100 } }; Start-Process $url; Write-Output ('Opened ' + $url) } catch { [Console]::Error.WriteLine('Could not open a browser for http://127.0.0.1:%WEB_PORT%/.') }"
exit /b 0

:spawn_detached
set "AW_PROJECT=%PROJECT%"
set "AW_PLATFORM=%PLATFORM%"
set "AW_PIDFILE=%PROJECT_DIR%\build\%PLATFORM%\run.pid"
if not exist "%PROJECT_DIR%\build\%PLATFORM%" mkdir "%PROJECT_DIR%\build\%PLATFORM%"
call :stop_previous
powershell -NoProfile -ExecutionPolicy Bypass -Command "$ErrorActionPreference='Stop'; $list = New-Object System.Collections.Generic.List[string]; foreach ($name in @('AW_ARG1','AW_ARG2','AW_ARG3')) { $value = [Environment]::GetEnvironmentVariable($name); if ($value) { [void]$list.Add($value) } }; $start = @{ FilePath = $env:AW_EXE; WorkingDirectory = $env:AW_WD; PassThru = $true }; if ($list.Count -gt 0) { $start.ArgumentList = $list.ToArray() }; $p = Start-Process @start; Set-Content -LiteralPath $env:AW_PIDFILE -Value $p.Id; Start-Sleep -Milliseconds 400; if ($p.HasExited) { exit 1 }"
if errorlevel 1 (
    echo The application exited immediately. 1>&2
    exit /b 1
)
exit /b 0

:stop_previous
call :query_stop
exit /b 0

:query_stop
set "AW_STOPPED=IDLE"
if not exist "%AW_PIDFILE%" exit /b 0
set "AW_STOPMARK=%TEMP%\aw-stop-%RANDOM%.txt"
del "%AW_STOPMARK%" 2>nul
powershell -NoProfile -ExecutionPolicy Bypass -Command "try { $raw = Get-Content -LiteralPath $env:AW_PIDFILE -Raw; Remove-Item -LiteralPath $env:AW_PIDFILE -Force -ErrorAction SilentlyContinue; $mark = $env:AW_STOPMARK; $old = ([string]$raw).Trim(); if ($old -match '^\d+$') { $proc = Get-CimInstance Win32_Process -Filter ('ProcessId=' + $old) -ErrorAction SilentlyContinue; if ($proc) { $needle = $env:PROJECT_DIR + '\build\' + $env:AW_PLATFORM; $cmd = [string]$proc.CommandLine; if ($cmd -like ('*' + $needle + '*')) { Stop-Process -Id ([int]$old) -Force -ErrorAction SilentlyContinue; Set-Content -LiteralPath $mark -Value 'STOPPED' -NoNewline; exit 0 } } } ; Set-Content -LiteralPath $mark -Value 'IDLE' -NoNewline } catch { Set-Content -LiteralPath $env:AW_STOPMARK -Value 'IDLE' -NoNewline }"
if exist "%AW_STOPMARK%" set /p AW_STOPPED=<"%AW_STOPMARK%"
if exist "%AW_STOPMARK%" del "%AW_STOPMARK%"
exit /b 0

:finished
set "RESULT=%ERRORLEVEL%"
popd
exit /b %RESULT%

:failed
set "RESULT=%ERRORLEVEL%"
popd
exit /b %RESULT%

:failed_status
popd
exit /b 1

:missing_linux
echo No linux build for "%PROJECT%" at %PROJECT_DIR%\build\linux\%PROJECT%. 1>&2
echo Run bin\marino_build.bat linux "%PROJECT_DIR%" first. 1>&2
goto failed_status

:find_adb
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

:invalid_platform
echo Unknown platform "%PLATFORM%". Choose linux, windows, android, or web. 1>&2
goto invalid_usage

:invalid_project
echo Invalid Marino Framework project path "%PROJECT_PATH%." 1>&2
goto invalid_usage

:invalid_usage
call :show_usage 1>&2
exit /b 2

:usage
call :show_usage
exit /b 0

:show_usage
echo Usage: bin\marino_run.bat [linux^|windows^|android^|web] [project-path] [--detach^|--stop]
echo A project path must contain an entry file named after its directory.
echo If either argument is omitted, the script prompts for it.
echo The script launches the existing build in ^<project-path^>\build\^<platform^>.
echo Run bin\marino_build.bat first if that build does not exist.
echo The web option serves that directory at http://127.0.0.1:8080/ and tries to
echo open it in a browser. Set PORT to use another port.
echo --detach starts the application and returns. The next detach for the same
echo project and platform stops the previous one.
echo --stop ends that detached launch and returns. It does not need a build.
echo Web stops the server. Android force-stops the installed app. If nothing
echo from that launch is running, the script says so and returns.
echo The android option installs the debug APK and starts it.
exit /b 0

:validate_project
if not defined PROJECT_DIR exit /b 1
if not defined PROJECT exit /b 1
for /f "delims=ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._-" %%A in ("%PROJECT%") do exit /b 1
echo.%PROJECT:~0,1%| findstr /r "[A-Za-z0-9]" >nul || exit /b 1
if not exist "%PROJECT_DIR%\%PROJECT%.mfproj" exit /b 1
exit /b 0
