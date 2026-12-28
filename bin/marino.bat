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
set "PROJECT_PATH="
set "PLATFORM="
set "PROJECT="
set "RELEASE=0"

:build_parse_args
if "%~1"=="" goto build_parse_done
if /I "%~1"=="--help" goto build_usage
if /I "%~1"=="-h" goto build_usage
if /I "%~1"=="--no-serve" shift & goto build_parse_args
if /I "%~1"=="--release" set "RELEASE=1" & shift & goto build_parse_args
if /I "%~1"=="linux" goto build_take_platform
if /I "%~1"=="windows" goto build_take_platform
if /I "%~1"=="android" goto build_take_platform
if /I "%~1"=="web" goto build_take_platform
if "%~1:~0,1%"=="-" goto build_invalid_usage
if defined PROJECT_PATH goto build_invalid_usage
set "PROJECT_PATH=%~1"
shift
goto build_parse_args

:build_take_platform
if defined PLATFORM goto build_invalid_usage
set "PLATFORM=%~1"
shift
goto build_parse_args

:build_parse_done
if not defined PROJECT_PATH set "PROJECT_PATH=."
if not defined PLATFORM set "PLATFORM=windows"

if /I not "%PLATFORM%"=="linux" if /I not "%PLATFORM%"=="windows" if /I not "%PLATFORM%"=="android" if /I not "%PLATFORM%"=="web" goto build_invalid_platform
for %%I in ("%PROJECT_PATH%") do (
    set "PROJECT_DIR=%%~fI"
    set "PROJECT=%%~nxI"
)
call :build_validate_project
if errorlevel 1 goto build_invalid_project
python "%ROOT_DIR%tools\check_platform.py" --entry "%PROJECT_DIR%\%PROJECT%.mfproj" --platform "%PLATFORM%"
if errorlevel 1 exit /b 2
python "%ROOT_DIR%tools\cook_assets.py" --project-dir "%PROJECT_DIR%"
if errorlevel 1 exit /b 1

pushd "%ROOT_DIR%" || exit /b 1

if /I "%PLATFORM%"=="linux" goto build_linux
if /I "%PLATFORM%"=="windows" goto build_windows
if /I "%PLATFORM%"=="android" goto build_android
goto build_web

:build_linux
set "LINUX_DIR=%PROJECT_DIR%\build\linux"
set "CMAKE_BUILD_TYPE_ARG="
if "%RELEASE%"=="1" set "LINUX_DIR=%PROJECT_DIR%\build\linux-release"
if "%RELEASE%"=="1" set "CMAKE_BUILD_TYPE_ARG=-DCMAKE_BUILD_TYPE=Release"
set "EXPECTED_CMAKE_DIR=%LINUX_DIR%"
set "EXPECTED_CMAKE_DIR=%EXPECTED_CMAKE_DIR:\=/%"
set "EXPECTED_CMAKE_SOURCE=%ROOT_DIR%platform\linux"
set "EXPECTED_CMAKE_SOURCE=%EXPECTED_CMAKE_SOURCE:\=/%"
if exist "%LINUX_DIR%\CMakeCache.txt" (
    findstr /i /c:"CMAKE_CACHEFILE_DIR:INTERNAL=%EXPECTED_CMAKE_DIR%" "%LINUX_DIR%\CMakeCache.txt" >nul
    if errorlevel 1 rmdir /s /q "%LINUX_DIR%"
)
if exist "%LINUX_DIR%\CMakeCache.txt" (
    findstr /i /c:"CMAKE_HOME_DIRECTORY:INTERNAL=%EXPECTED_CMAKE_SOURCE%" "%LINUX_DIR%\CMakeCache.txt" >nul
    if errorlevel 1 rmdir /s /q "%LINUX_DIR%"
)
cmake -S platform/linux -B "%LINUX_DIR%" -DMARINO_PROJECT=%PROJECT% "-DMARINO_PROJECT_DIR=%PROJECT_DIR%" %CMAKE_BUILD_TYPE_ARG%
if errorlevel 1 goto build_failed
cmake --build "%LINUX_DIR%"
if errorlevel 1 goto build_failed
echo Built %LINUX_DIR%\%PROJECT%
goto build_succeeded

:build_windows
set "WINDOWS_CONFIGURATION=Debug"
if "%RELEASE%"=="1" set "WINDOWS_CONFIGURATION=Release"
dotnet build platform/windows/Marino.Windows.csproj --artifacts-path "%PROJECT_DIR%\build\windows" -c %WINDOWS_CONFIGURATION% /p:EnableWindowsTargeting=true /p:MarinoProject=%PROJECT% "/p:MarinoProjectDir=%PROJECT_DIR%"
if errorlevel 1 goto build_failed
if "%RELEASE%"=="1" (
    echo Built %PROJECT_DIR%\build\windows\bin\Marino.Windows\release
) else (
    echo Built %PROJECT_DIR%\build\windows
)
goto build_succeeded

:build_android
if not defined ANDROID_HOME if exist "%LOCALAPPDATA%\Android\Sdk\platforms" set "ANDROID_HOME=%LOCALAPPDATA%\Android\Sdk"
if not defined ANDROID_HOME if exist "%USERPROFILE%\Android\Sdk\platforms" set "ANDROID_HOME=%USERPROFILE%\Android\Sdk"
if not defined ANDROID_SDK_ROOT set "ANDROID_SDK_ROOT=%ANDROID_HOME%"
if "%RELEASE%"=="1" goto build_android_release
call platform\android\gradlew.bat -p platform\android assembleDebug -PmarinoProject=%PROJECT% "-PmarinoProjectDir=%PROJECT_DIR%"
if errorlevel 1 goto build_failed
echo Built %PROJECT_DIR%\build\android
goto build_succeeded

:build_android_release
call :load_android_signing_file
call :android_signing_ready
if errorlevel 1 goto build_failed
call platform\android\gradlew.bat -p platform\android assembleRelease bundleRelease -PmarinoProject=%PROJECT% "-PmarinoProjectDir=%PROJECT_DIR%"
if errorlevel 1 goto build_failed
if exist "%PROJECT_DIR%\build\android\app\outputs\apk\release\*.apk" (
    for %%F in ("%PROJECT_DIR%\build\android\app\outputs\apk\release\*.apk") do echo Built %%~fF
)
if exist "%PROJECT_DIR%\build\android\app\outputs\bundle\release\*.aab" (
    for %%F in ("%PROJECT_DIR%\build\android\app\outputs\bundle\release\*.aab") do echo Built %%~fF
)
if "%SIGNING_READY%"=="0" echo Android release artifacts are unsigned. Add android-signing.properties or set MARINO_ANDROID_KEYSTORE, MARINO_ANDROID_KEYSTORE_PASSWORD, MARINO_ANDROID_KEY_ALIAS, and MARINO_ANDROID_KEY_PASSWORD.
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
copy /y "%ROOT_DIR%graphics-components.json" "%WEB_DIR%\graphics-components.json" >nul || goto build_failed
python -c "import pathlib,sys; p=pathlib.Path(sys.argv[1]); p.write_text(p.read_text(encoding='utf-8').replace('../../graphics-components.json', './graphics-components.json'), encoding='utf-8')" "%WEB_DIR%\world-model.js"
if errorlevel 1 goto build_failed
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
echo Usage: marino.bat build [project-path] [linux^|windows^|android^|web] [--release] [--no-serve]
echo A project path must contain an entry file named after its directory.
echo If either argument is omitted, the script prompts for it.
echo Each build is written to ^<project-path^>\build\^<platform^>.
echo The web option writes that directory and returns. Run marino.bat run project-path web to serve it.
echo --release selects the release configuration. The default build is a debug build.
echo Linux release writes ^<project-path^>\build\linux-release.
echo Windows release writes ^<project-path^>\build\windows\bin\Marino.Windows\release.
echo Android release writes the release APK and app bundle under ^<project-path^>\build\android.
echo Android signing is read from ^<project-path^>\android-signing.properties
echo (storeFile, storePassword, keyAlias, and keyPassword). The same values can be
echo set with MARINO_ANDROID_KEYSTORE, MARINO_ANDROID_KEYSTORE_PASSWORD,
echo MARINO_ANDROID_KEY_ALIAS, and MARINO_ANDROID_KEY_PASSWORD. When neither is
echo set, the artifacts are unsigned. The signed app bundle is the Play upload.
echo Web release writes the same directory as the default web build.
echo --no-serve is accepted and does not change the web build.
exit /b 0

:load_android_signing_file
if defined MARINO_ANDROID_KEYSTORE goto :eof
if defined MARINO_ANDROID_KEYSTORE_PASSWORD goto :eof
if defined MARINO_ANDROID_KEY_ALIAS goto :eof
if defined MARINO_ANDROID_KEY_PASSWORD goto :eof
if not exist "%PROJECT_DIR%\android-signing.properties" goto :eof
for /f "usebackq eol=# tokens=1,* delims==" %%A in ("%PROJECT_DIR%\android-signing.properties") do (
    if /I "%%A"=="storeFile" call :signing_set_store "%%B"
    if /I "%%A"=="storePassword" set "MARINO_ANDROID_KEYSTORE_PASSWORD=%%B"
    if /I "%%A"=="keyAlias" set "MARINO_ANDROID_KEY_ALIAS=%%B"
    if /I "%%A"=="keyPassword" set "MARINO_ANDROID_KEY_PASSWORD=%%B"
)
goto :eof

:signing_set_store
set "MARINO_ANDROID_KEYSTORE=%~1"
if "%MARINO_ANDROID_KEYSTORE:~1,1%"==":" goto :eof
if "%MARINO_ANDROID_KEYSTORE:~0,1%"=="\" goto :eof
if "%MARINO_ANDROID_KEYSTORE:~0,1%"=="/" goto :eof
set "MARINO_ANDROID_KEYSTORE=%PROJECT_DIR%\%MARINO_ANDROID_KEYSTORE%"
goto :eof

:android_signing_ready
set "SIGNING_READY=1"
set "SIGNING_ANY=0"
if not defined MARINO_ANDROID_KEYSTORE set "SIGNING_READY=0"
if not defined MARINO_ANDROID_KEYSTORE_PASSWORD set "SIGNING_READY=0"
if not defined MARINO_ANDROID_KEY_ALIAS set "SIGNING_READY=0"
if not defined MARINO_ANDROID_KEY_PASSWORD set "SIGNING_READY=0"
if defined MARINO_ANDROID_KEYSTORE set "SIGNING_ANY=1"
if defined MARINO_ANDROID_KEYSTORE_PASSWORD set "SIGNING_ANY=1"
if defined MARINO_ANDROID_KEY_ALIAS set "SIGNING_ANY=1"
if defined MARINO_ANDROID_KEY_PASSWORD set "SIGNING_ANY=1"
if "%SIGNING_READY%"=="1" if "%MARINO_ANDROID_KEYSTORE%"=="" set "SIGNING_READY=0"
if "%SIGNING_READY%"=="1" if "%MARINO_ANDROID_KEY_ALIAS%"=="" set "SIGNING_READY=0"
if "%SIGNING_ANY%"=="0" exit /b 0
if "%SIGNING_READY%"=="0" (
    echo Android release signing needs storeFile, storePassword, keyAlias, and keyPassword in android-signing.properties, or MARINO_ANDROID_KEYSTORE, MARINO_ANDROID_KEYSTORE_PASSWORD, MARINO_ANDROID_KEY_ALIAS, and MARINO_ANDROID_KEY_PASSWORD. 1>&2
    exit /b 1
)
if not exist "%MARINO_ANDROID_KEYSTORE%" (
    echo Android keystore not found: %MARINO_ANDROID_KEYSTORE% 1>&2
    exit /b 1
)
exit /b 0

:build_validate_project
if not defined PROJECT_DIR exit /b 1
if not defined PROJECT exit /b 1
for /f "delims=ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._-" %%A in ("%PROJECT%") do exit /b 1
echo.%PROJECT:~0,1%| findstr /r "[A-Za-z0-9]" >nul || exit /b 1
if not exist "%PROJECT_DIR%\%PROJECT%.mfproj" exit /b 1
exit /b 0

:run_main
set "PROJECT_PATH="
set "PLATFORM="
set "PROJECT="
set "DETACH=0"
set "STOP=0"
set "RELEASE=0"

:run_parse_args
if "%~1"=="" goto run_parse_done
if /I "%~1"=="--help" goto run_usage
if /I "%~1"=="-h" goto run_usage
if /I "%~1"=="--detach" set "DETACH=1" & shift & goto run_parse_args
if /I "%~1"=="--stop" set "STOP=1" & shift & goto run_parse_args
if /I "%~1"=="--release" set "RELEASE=1" & shift & goto run_parse_args
if /I "%~1"=="linux" goto run_take_platform
if /I "%~1"=="windows" goto run_take_platform
if /I "%~1"=="android" goto run_take_platform
if /I "%~1"=="web" goto run_take_platform
if "%~1:~0,1%"=="-" goto run_invalid_usage
if defined PROJECT_PATH goto run_invalid_usage
set "PROJECT_PATH=%~1"
shift
goto run_parse_args

:run_take_platform
if defined PLATFORM goto run_invalid_usage
set "PLATFORM=%~1"
shift
goto run_parse_args

:run_parse_done
if not defined PROJECT_PATH set "PROJECT_PATH=."
if not defined PLATFORM set "PLATFORM=windows"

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
if "%RELEASE%"=="1" set "APP=%PROJECT_DIR%\build\linux-release\%PROJECT%"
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
if "%RELEASE%"=="1" goto run_windows_release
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

:run_windows_release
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
echo No windows build for "%PROJECT%" at %WIN_BASE%\release. 1>&2
echo Run marino.bat build "%PROJECT_DIR%" windows --release first. 1>&2
goto run_failed_status

:run_android
set "APK_VARIANT=debug"
if "%RELEASE%"=="1" set "APK_VARIANT=release"
set "APK=%PROJECT_DIR%\build\android\app\outputs\apk\%APK_VARIANT%\%PROJECT%-%APK_VARIANT%.apk"
if not exist "%APK%" if "%RELEASE%"=="1" if exist "%PROJECT_DIR%\build\android\app\outputs\apk\release\%PROJECT%-release-unsigned.apk" set "APK=%PROJECT_DIR%\build\android\app\outputs\apk\release\%PROJECT%-release-unsigned.apk"
if not exist "%APK%" (
    echo No android build for "%PROJECT%" at %PROJECT_DIR%\build\android\app\outputs\apk\%APK_VARIANT%\%PROJECT%-%APK_VARIANT%.apk. 1>&2
    if "%RELEASE%"=="1" (
        echo Run marino.bat build "%PROJECT_DIR%" android --release first. 1>&2
    ) else (
        echo Run marino.bat build "%PROJECT_DIR%" android first. 1>&2
    )
    goto run_failed_status
)
if "%RELEASE%"=="1" (
    python -c "import sys; data=open(sys.argv[1],'rb').read(); raise SystemExit(0 if b'APK Sig Block 42' in data else 1)" "%APK%"
    if errorlevel 1 (
        echo The release APK is unsigned: %APK% 1>&2
        echo Add android-signing.properties or set MARINO_ANDROID_KEYSTORE, MARINO_ANDROID_KEYSTORE_PASSWORD, MARINO_ANDROID_KEY_ALIAS, and MARINO_ANDROID_KEY_PASSWORD, then build again. 1>&2
        goto run_failed_status
    )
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
echo No linux build for "%PROJECT%" at %APP%. 1>&2
if "%RELEASE%"=="1" (
    echo Run marino.bat build "%PROJECT_DIR%" linux --release first. 1>&2
) else (
    echo Run marino.bat build "%PROJECT_DIR%" linux first. 1>&2
)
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
echo Usage: marino.bat run [project-path] [linux^|windows^|android^|web] [--release] [--detach^|--stop]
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
echo --release launches the release build. Android installs the signed release APK.
echo Without --release, Android installs the debug APK.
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
