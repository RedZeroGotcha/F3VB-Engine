@echo off
rem F3VB Engine v22.4 - gera o APK de teste (debug) pelo Gradle, com log em android\logs\build_apk_<data>.txt
rem   build_apk.bat          -> o Gradle compila a libf3vb.so (NDK 27.3 + CMake 3.22.1 do SDK) e monta o APK
rem   build_apk.bat pronto   -> usa as .so ja feitas pelo build_so.bat (app\src\main\jniLibs)
rem Java: usa JAVA_HOME; se nao tiver, o Java que vem com o Android Studio (jbr).
setlocal
set "HERE=%~dp0"
cd /d "%HERE%"
if not exist logs mkdir logs
for /f %%T in ('powershell -NoProfile -Command "Get-Date -Format yyyy-MM-dd_HH-mm-ss"') do set "STAMP=%%T"
if "%STAMP%"=="" set "STAMP=ultimo"
set "LOG=%HERE%logs\build_apk_%STAMP%.txt"
if "%JAVA_HOME%"=="" if exist "%ProgramFiles%\Android\Android Studio\jbr\bin\java.exe" set "JAVA_HOME=%ProgramFiles%\Android\Android Studio\jbr"
if "%ANDROID_HOME%"=="" if exist "%LOCALAPPDATA%\Android\Sdk" set "ANDROID_HOME=%LOCALAPPDATA%\Android\Sdk"
if not exist local.properties if not "%ANDROID_HOME%"=="" (echo sdk.dir=%ANDROID_HOME:\=\\%)> local.properties
set "EXTRA="
if /i "%1"=="pronto" set "EXTRA=-PprebuiltSo"
echo F3VB Engine v22.4 - build do APK > "%LOG%"
echo data: %DATE% %TIME%  JAVA_HOME=%JAVA_HOME%  ANDROID_HOME=%ANDROID_HOME% >> "%LOG%"
echo log: %LOG%
echo gerando o APK (a 1a vez baixa o Gradle 8.11.1 e o plugin do Android, demora)...
call gradlew.bat assembleDebug %EXTRA% --stacktrace >> "%LOG%" 2>&1
if errorlevel 1 (
  echo FALHOU >> "%LOG%"
  echo ===== FALHOU - ultimas linhas do log =====
  powershell -NoProfile -Command "Get-Content -LiteralPath '%LOG%' -Tail 80"
  echo log completo: %LOG%
  pause
  exit /b 1
)
echo TUDO OK >> "%LOG%"
echo APK: app\build\outputs\apk\debug\app-debug.apk
echo log: %LOG%
pause
