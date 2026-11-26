@echo off
setlocal
cd /d "%~dp0"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not defined VSCMD_ARG_TGT_ARCH (
  if not exist "%VSWHERE%" goto :novs
  for /f "usebackq delims=" %%V in (`"%VSWHERE%" -all -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -latest -property installationPath`) do call "%%V\VC\Auxiliary\Build\vcvars64.bat"
)
if /I not "%VSCMD_ARG_TGT_ARCH%"=="x64" goto :novs
set "PATH=%CD%\.build-tools\Qt\6.5.3\msvc2019_64\bin;%PATH%"
cmake --preset windows-x64 || exit /b 1
cmake --build --preset windows-x64 || exit /b 1
ctest --preset windows-x64 || exit /b 1
exit /b 0
:novs
echo Install the Visual Studio x64 C++ build tools, Windows SDK, CMake and Ninja.
exit /b 1
