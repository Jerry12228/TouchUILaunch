@echo off
setlocal DisableDelayedExpansion
cd /d "%~dp0"
if not exist "logs" goto missing
set "build="
set /p "build=" < BUILD-ID.txt
:archive_name
set "archive=logs-%build%-%RANDOM%-%RANDOM%.zip"
if exist "%archive%" goto archive_name
tar.exe -a -c -f "%archive%" logs RESULTS.txt BUILD-ID.txt manifest.json
if errorlevel 1 goto failed
echo Created: "%~dp0%archive%"
echo Return this ZIP for this variant. Original logs remain in place.
pause
exit /b 0
:missing
echo No logs directory exists. Run Run-Test.cmd first, or return a screenshot of the startup error.
pause
exit /b 2
:failed
echo Collection failed. Keep any partial archive and manually ZIP logs, RESULTS.txt, BUILD-ID.txt and manifest.json.
pause
exit /b 2
