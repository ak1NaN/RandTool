@echo off
setlocal EnableExtensions DisableDelayedExpansion
set "mode=test"
if /i "%~1"=="core" set "mode=core"
call "%~dp0Build.cmd" %mode%
exit /b %errorlevel%
