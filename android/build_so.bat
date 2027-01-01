@echo off
rem F3VB Engine v22.4 - compila a engine Android (libf3vb.so) com o NDK direto, para app\src\main\jniLibs\<abi>\
rem   Depois:  gradlew assembleDebug -PprebuiltSo   (ou abra a pasta "android" no Android Studio)
rem
rem v22.4:
rem   - acha o NDK sozinho: ANDROID_NDK_HOME, senao %LOCALAPPDATA%\Android\Sdk\ndk\<versao> (prefere 27.3.13750724, depois a mais nova)
rem   - acha o CMake e o ninja do SDK (Sdk\cmake\3.22.1\bin) antes do PATH
rem   - TUDO vai para o log android\logs\build_so_<data>_<hora>.txt (comandos, versoes, erros do compilador);
rem     se der erro, as ultimas 60 linhas aparecem aqui e o log fica salvo para enviar.
rem uso:  build_so.bat              (arm64-v8a e x86_64)
rem       build_so.bat arm64-v8a    (so uma ABI)
setlocal EnableExtensions EnableDelayedExpansion
set "HERE=%~dp0"
if not exist "%HERE%logs" mkdir "%HERE%logs"
for /f %%T in ('powershell -NoProfile -Command "Get-Date -Format yyyy-MM-dd_HH-mm-ss"') do set "STAMP=%%T"
if "%STAMP%"=="" set "STAMP=ultimo"
set "LOG=%HERE%logs\build_so_%STAMP%.txt"

set "ABIS=%*"
if "%ABIS%"=="" set "ABIS=arm64-v8a x86_64"

echo F3VB Engine v22.4 - build da libf3vb.so > "%LOG%"
echo data: %DATE% %TIME% >> "%LOG%"
echo pasta: %HERE% >> "%LOG%"
ver >> "%LOG%"

rem ---------- SDK ----------
set "SDK=%ANDROID_HOME%"
if "%SDK%"=="" set "SDK=%ANDROID_SDK_ROOT%"
if "%SDK%"=="" set "SDK=%LOCALAPPDATA%\Android\Sdk"
echo SDK: %SDK% >> "%LOG%"

rem ---------- NDK ----------
set "NDK=%ANDROID_NDK_HOME%"
if "%NDK%"=="" set "NDK=%ANDROID_NDK_ROOT%"
if "%NDK%"=="" if exist "%SDK%\ndk\27.3.13750724\build\cmake\android.toolchain.cmake" set "NDK=%SDK%\ndk\27.3.13750724"
if "%NDK%"=="" (
  for /f "delims=" %%D in ('dir /b /ad /o-n "%SDK%\ndk" 2^>nul') do (
    if "!NDK!"=="" if exist "%SDK%\ndk\%%D\build\cmake\android.toolchain.cmake" set "NDK=%SDK%\ndk\%%D"
  )
)
if "%NDK%"=="" if exist "%SDK%\ndk-bundle\build\cmake\android.toolchain.cmake" set "NDK=%SDK%\ndk-bundle"
if not exist "%NDK%\build\cmake\android.toolchain.cmake" (
  echo ERRO: NDK nao encontrado. Instale pelo Android Studio ^(SDK Manager ^> SDK Tools ^> NDK^) ou defina ANDROID_NDK_HOME.
  echo ERRO: NDK nao encontrado ^(SDK=%SDK%, ANDROID_NDK_HOME=%ANDROID_NDK_HOME%^) >> "%LOG%"
  echo log: %LOG%
  pause
  exit /b 1
)
echo NDK: %NDK% >> "%LOG%"
if exist "%NDK%\source.properties" type "%NDK%\source.properties" >> "%LOG%"

rem ---------- CMake e ninja (do SDK primeiro) ----------
set "CMK="
if exist "%SDK%\cmake\3.22.1\bin\cmake.exe" set "CMK=%SDK%\cmake\3.22.1\bin"
if "%CMK%"=="" (
  for /f "delims=" %%D in ('dir /b /ad /o-n "%SDK%\cmake" 2^>nul') do (
    if "!CMK!"=="" if exist "%SDK%\cmake\%%D\bin\cmake.exe" set "CMK=%SDK%\cmake\%%D\bin"
  )
)
if not "%CMK%"=="" set "PATH=%CMK%;%PATH%"
where cmake >nul 2>nul || ( echo ERRO: cmake nao encontrado ^(instale "CMake" no SDK Manager^) & echo ERRO: cmake nao encontrado >> "%LOG%" & echo log: %LOG% & pause & exit /b 1 )
where ninja >nul 2>nul || ( echo ERRO: ninja nao encontrado ^(vem junto do CMake do SDK^) & echo ERRO: ninja nao encontrado >> "%LOG%" & echo log: %LOG% & pause & exit /b 1 )
echo cmake: >> "%LOG%" & where cmake >> "%LOG%" & cmake --version >> "%LOG%" 2>&1
echo ninja: >> "%LOG%" & where ninja >> "%LOG%" & ninja --version >> "%LOG%" 2>&1
set "NINJA="
for /f "delims=" %%N in ('where ninja') do if "!NINJA!"=="" set "NINJA=%%N"

echo NDK:   %NDK%
echo CMake: %CMK%
echo log:   %LOG%

for %%A in (%ABIS%) do (
  echo.
  echo === %%A ===
  echo. >> "%LOG%"
  echo ===================== %%A : configurar ===================== >> "%LOG%"
  if exist "%HERE%_so\%%A\CMakeCache.txt" del /q "%HERE%_so\%%A\CMakeCache.txt"
  cmake -S "%HERE%app\src\main\cpp" -B "%HERE%_so\%%A" -G Ninja "-DCMAKE_MAKE_PROGRAM=!NINJA!" "-DCMAKE_TOOLCHAIN_FILE=%NDK%\build\cmake\android.toolchain.cmake" -DANDROID_ABI=%%A -DANDROID_PLATFORM=android-24 -DANDROID_STL=c++_static -DCMAKE_BUILD_TYPE=Release >> "%LOG%" 2>&1
  if errorlevel 1 goto :falhou
  echo ===================== %%A : compilar ===================== >> "%LOG%"
  cmake --build "%HERE%_so\%%A" --target f3vb -- -k 0 >> "%LOG%" 2>&1
  if errorlevel 1 goto :falhou
  if not exist "%HERE%app\src\main\jniLibs\%%A" mkdir "%HERE%app\src\main\jniLibs\%%A"
  copy /y "%HERE%_so\%%A\libf3vb.so" "%HERE%app\src\main\jniLibs\%%A\" >nul || goto :falhou
  for %%F in ("%HERE%app\src\main\jniLibs\%%A\libf3vb.so") do echo ok: app\src\main\jniLibs\%%A\libf3vb.so ^(%%~zF bytes^)
  for %%F in ("%HERE%app\src\main\jniLibs\%%A\libf3vb.so") do echo ok: %%A libf3vb.so %%~zF bytes >> "%LOG%"
)
echo.
echo TUDO OK. Agora: gradlew assembleDebug -PprebuiltSo   (o APK sai em app\build\outputs\apk\debug\)
echo TUDO OK >> "%LOG%"
echo log: %LOG%
pause
exit /b 0

:falhou
echo FALHOU >> "%LOG%"
echo.
echo ===== FALHOU - ultimas linhas do log =====
powershell -NoProfile -Command "Get-Content -LiteralPath '%LOG%' -Tail 60"
echo.
echo O log completo esta em: %LOG%
echo Envie esse arquivo para analisar o erro.
pause
exit /b 1
