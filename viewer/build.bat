@echo off
rem Compila o F3VB Viewer (64 bits). Rode no "Developer Command Prompt for VS" (cmd), nao no PowerShell.
rem Tenta primeiro Ninja (sem -A x64: Ninja nao aceita plataforma); se falhar, tenta o gerador do Visual Studio.
setlocal
cd /d "%~dp0"

rem v22.4: tudo que o CMake e o compilador escrevem vai para logs\build_<data>_<hora>.txt (ao lado deste build.bat).
rem Se falhar, as ultimas linhas aparecem aqui e o log fica salvo para enviar.
if not exist logs mkdir logs
for /f %%T in ('powershell -NoProfile -Command "Get-Date -Format yyyy-MM-dd_HH-mm-ss"') do set "STAMP=%%T"
if "%STAMP%"=="" set "STAMP=ultimo"
set "LOG=%CD%\logs\build_%STAMP%.txt"
echo F3VB Engine v23.3 - compilando (pode levar alguns minutos)...
echo log: %LOG%
call :principal > "%LOG%" 2>&1
if errorlevel 1 (
  echo.
  echo ===== FALHOU - ultimas linhas do log =====
  powershell -NoProfile -Command "Get-Content -LiteralPath '%LOG%' -Tail 60"
  echo.
  echo O log completo esta em: %LOG%
  echo Envie esse arquivo para analisar o erro.
  pause
  exit /b 1
)
powershell -NoProfile -Command "$l = Get-Content -LiteralPath '%LOG%'; $i = [array]::LastIndexOf($l, ($l | Where-Object { $_ -like 'Pronto:*' } | Select-Object -Last 1)); if ($i -ge 0) { $l[$i..($l.Count-1)] } else { $l | Select-Object -Last 15 }"
echo.
echo log: %LOG%
pause
exit /b 0

:principal
echo F3VB Engine v23.3 - build do Windows
echo data: %DATE% %TIME%
ver
echo pasta: %CD%
echo VS: %VSINSTALLDIR%  arquitetura: %VSCMD_ARG_TGT_ARCH%

where cmake 2>nul && cmake --version
where cmake >nul 2>nul
if errorlevel 1 (
  echo CMake nao encontrado. Abra o "Developer Command Prompt for VS" ou instale com:  winget install Kitware.CMake
  exit /b 1
)
where cl 2>nul
where cl >nul 2>nul
if errorlevel 1 (
  echo O compilador cl.exe nao esta no PATH. Abra pelo "Developer Command Prompt for VS" ^(nao pelo PowerShell comum^).
  exit /b 1
)
if /i not "%VSCMD_ARG_TGT_ARCH%"=="x64" (
  if not "%VSCMD_ARG_TGT_ARCH%"=="" echo AVISO: o prompt esta em "%VSCMD_ARG_TGT_ARCH%". Para 64 bits use o "x64 Native Tools Command Prompt" ou rode: vcvars64.bat
)

rem Ignora um CMAKE_GENERATOR herdado do ambiente e comeca de uma pasta limpa
set CMAKE_GENERATOR=
set CMAKE_GENERATOR_PLATFORM=
if exist build rmdir /s /q build

echo.
echo === Tentativa 1: Ninja ===
cmake -S . -B build\_cmake -G Ninja -DCMAKE_BUILD_TYPE=Release "-DF3VB_OUT=%CD%\build"
if errorlevel 1 goto :tenta_vs
cmake --build build\_cmake
if errorlevel 1 goto :falhou
set "EXE=build\F3VB.exe"
goto :pronto

:tenta_vs
echo.
echo === Tentativa 2: Visual Studio 18 2026 ===
if exist build rmdir /s /q build
cmake -S . -B build\_cmake -G "Visual Studio 18 2026" -A x64 "-DF3VB_OUT=%CD%\build"
if errorlevel 1 goto :falhou
cmake --build build\_cmake --config Release
if errorlevel 1 goto :falhou
set "EXE=build\F3VB.exe"
goto :pronto

:falhou
echo.
echo Falha ao compilar. Copie a mensagem inteira acima e envie.
exit /b 1

:pronto
echo %EXE%> build\_cmake\exe_path.txt
call :video32 "build\ferramentas\F3VBCheck.exe"
echo.
echo Pronto: %EXE%
echo   F3VB Engine v23.3: o JOGO e  build\F3VB.exe  (na 1a vez escolha a pasta da demo; F3VB.exe --autoteste confere tudo sozinho)
echo        conferencia sem janela:  build\ferramentas\F3VBCheck.exe --demo "pasta da demo" --maps --models --tudo
echo   ferramentas e testes: build\ferramentas\ (F3VBCheck, F3VBVideo32, test_*; v23.6: sem os visualizadores OpenGL)
exit /b 0

rem v20: ajudante de video de 32 BITS (F3VBVideo32.exe). Os videos de abertura (.mve) da demo sao Bink 1 e quem decodifica e a
rem binkw32.dll da PROPRIA demo, que e de 32 bits; por isso o ajudante e compilado a parte, com o compilador x86, e fica ao lado do F3VB.exe.
rem Sem ele o jogo funciona normalmente, so pula os videos.
:video32
setlocal
for %%D in ("%~dp1.") do set "OUTDIR=%%~fD"
set "VCVARS=%VSINSTALLDIR%VC\Auxiliary\Build\vcvarsall.bat"
if not exist "%VCVARS%" (
  echo AVISO: vcvarsall.bat nao achado ^(VSINSTALLDIR="%VSINSTALLDIR%"^): F3VBVideo32.exe nao compilado ^(opcional: os videos tocam pelo decodificador Bink proprio do jogo^).
  endlocal & exit /b 0
)
if not exist build\_cmake\video32 mkdir build\_cmake\video32
cmd /c ""%VCVARS%" x86 >nul && cl /nologo /O2 /EHsc /MT /W3 /D_CRT_SECURE_NO_WARNINGS src\video_helper32.cpp /Fo:build\_cmake\video32\ /Fe:"%OUTDIR%\F3VBVideo32.exe" user32.lib"
if errorlevel 1 (
  echo AVISO: falha ao compilar o F3VBVideo32.exe ^(32 bits^) ^(opcional: os videos tocam pelo decodificador Bink proprio do jogo^).
) else (
  echo Ajudante de video: %OUTDIR%\F3VBVideo32.exe
)
endlocal & exit /b 0
