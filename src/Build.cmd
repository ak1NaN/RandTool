@echo off
setlocal EnableExtensions DisableDelayedExpansion
pushd "%~dp0" || exit /b 1
if /i not "%VSCMD_ARG_TGT_ARCH%"=="x64" (
  for /f "usebackq tokens=*" %%V in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%V"
)
if /i not "%VSCMD_ARG_TGT_ARCH%"=="x64" call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 goto failed
if not exist build mkdir build
set "opts=/nologo /std:c++17 /fp:precise /O1 /MT /GL /Gw /Gy /permissive- /EHsc /W4 /utf-8 /DUNICODE /D_UNICODE /D_WIN32_WINNT=0x0A00 /D_CRT_SECURE_NO_WARNINGS /Fo:build\"
set "libs=user32.lib gdi32.lib gdiplus.lib comctl32.lib ole32.lib"
if /i "%~1"=="core" goto core
rc /nologo /fo build\RunTool.res RunTool.rc || goto failed
cl %opts% /DNDEBUG /guard:cf /LD core\windows\WinEditor.cpp /Fe:"build\RAND Tool_x64.dll" /link build\RunTool.res /LTCG /OPT:REF,ICF /incremental:no /Brepro /guard:cf %libs% || goto failed
copy /B /Y "assets\RAND Tool.fst" "build\RAND Tool.fst" >nul || goto failed
copy /B /Y "assets\Plugin.nfo" "build\Plugin.nfo" >nul || goto failed
if /i not "%~1"=="test" goto success
cl %opts% /UNDEBUG core\tests\Motion.cpp /Fe:build\Motion.exe || goto failed
cl %opts% /UNDEBUG test\Checks.cpp /Fe:build\Checks.exe /link %libs% || goto failed
cl %opts% /UNDEBUG test\Parity.cpp /Fe:build\Parity.exe /link ole32.lib || goto failed
:core
cl %opts% /UNDEBUG test\WindowsCore.cpp /Fe:build\WindowsCore.exe /link ole32.lib || goto failed
cd build || goto failed
WindowsCore.exe || goto failed
if /i "%~1"=="core" goto success
WindowsCore.exe ".\RAND Tool_x64.dll" || goto failed
Motion.exe || goto failed
Checks.exe || goto failed
Parity.exe ".\RAND Tool_x64.dll" parity.bin || goto failed
powershell.exe -NoProfile -NonInteractive -Command "$ErrorActionPreference='Stop';$sha=[System.Security.Cryptography.SHA256]::Create();$h=$sha.ComputeHash([System.IO.File]::ReadAllBytes([System.IO.Path]::GetFullPath('parity.bin')));if([System.BitConverter]::ToString($h).Replace('-','') -ne '8BE14EE80C3582F6E6AFF6B3FA2A4DEBC5D735442A3B4F92D3D53C7A307B9E94'){exit 1}" || goto failed
echo PASS  Original 1.5.1 random stream matches. All RAND Tool 1.7.0 Windows tests passed.
:success
popd
exit /b 0
:failed
popd
echo RAND Tool build or test failed. Use the x64 Visual Studio C++ tools with a Windows SDK.
exit /b 1
