@echo off
setlocal EnableExtensions DisableDelayedExpansion
pushd "%~dp0" || exit /b 1
if /i not "%VSCMD_ARG_TGT_ARCH%"=="x64" (
  for /f "usebackq tokens=*" %%V in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%V"
)
if /i not "%VSCMD_ARG_TGT_ARCH%"=="x64" call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 goto failed
if not exist build mkdir build
set "opts=/nologo /std:c++17 /fp:precise /O2 /MT /GL /Gw /Gy /permissive- /EHsc /W4 /utf-8 /DUNICODE /D_UNICODE /D_WIN32_WINNT=0x0A00 /D_CRT_SECURE_NO_WARNINGS /I. /Fo:build\"
set "libs=user32.lib gdi32.lib comctl32.lib shell32.lib ole32.lib uuid.lib shlwapi.lib advapi32.lib"
set "target=RE RAND Tool_x64.dll"
rc /nologo /fo build\RERand.res RERand.rc || goto failed
cl %opts% /DNDEBUG /guard:cf /LD windows\WinEditor.cpp /Fe:"build\%target%" /link build\RERand.res /LTCG /OPT:REF,ICF /incremental:no /Brepro /guard:cf %libs% || goto failed
copy /B /Y "assets\RE RAND Tool.fst" "build\RE RAND Tool.fst" >nul || goto failed
copy /B /Y assets\Plugin.nfo build\Plugin.nfo >nul || goto failed
copy /B /Y skins\Light.rertskin build\Light.rertskin >nul || goto failed
copy /B /Y skins\Dark.rertskin build\Dark.rertskin >nul || goto failed
if /i not "%~1"=="test" goto success
cl %opts% /UNDEBUG core\tests\Motion.cpp /Fe:build\Motion.exe || goto failed
cl %opts% /UNDEBUG core\tests\StrayAudit.cpp /Fe:build\StrayAudit.exe || goto failed
cl %opts% /UNDEBUG test\WindowsCore.cpp /Fe:build\WindowsCore.exe /link %libs% || goto failed
cl %opts% /UNDEBUG test\WindowsUI.cpp /Fe:build\WindowsUI.exe /link build\RERand.res gdiplus.lib %libs% || goto failed
cl %opts% /UNDEBUG test\Parity.cpp /Fe:build\Parity.exe /link %libs% || goto failed
cl %opts% /UNDEBUG test\EngineMatch.cpp /Fe:build\EngineMatch.exe /link %libs% || goto failed
cl %opts% /UNDEBUG test\PresetExchange.cpp /Fe:build\PresetExchange.exe /link %libs% || goto failed
cl %opts% /UNDEBUG test\LegacyImport.cpp /Fe:build\LegacyImport.exe /link %libs% || goto failed
cd build || goto failed
Motion.exe || goto failed
StrayAudit.exe || goto failed
WindowsCore.exe ".\%target%" || goto failed
WindowsUI.exe ".\%target%" || goto failed
Parity.exe ".\%target%" parity.bin || goto failed
EngineMatch.exe ".\%target%" wave-matrix.bin || goto failed
if not exist exchange mkdir exchange
cd exchange || goto failed
..\PresetExchange.exe write || goto failed
..\PresetExchange.exe read || goto failed
cd .. || goto failed
powershell.exe -NoProfile -NonInteractive -Command "$ErrorActionPreference='Stop';if((Get-FileHash -LiteralPath 'parity.bin' -Algorithm SHA256).Hash -ne '8BE14EE80C3582F6E6AFF6B3FA2A4DEBC5D735442A3B4F92D3D53C7A307B9E94'){exit 1};if((Get-FileHash -LiteralPath 'wave-matrix.bin' -Algorithm SHA256).Hash -ne '67E3D9D29F5A164A66BF6C7874036A819698F8579FBE9F31380BC460924F4A55'){exit 1}" || goto failed
echo All Windows controller and UI checks passed.
:success
popd
exit /b 0
:failed
popd
echo Build or test failed. Use Visual Studio x64 C++ tools and a Windows SDK.
exit /b 1
