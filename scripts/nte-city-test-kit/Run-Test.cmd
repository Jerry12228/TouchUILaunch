@echo off
setlocal DisableDelayedExpansion
cd /d "%~dp0"
echo TouchUILaunch NTE city-skill test
type BUILD-ID.txt
echo.
echo Exit the game and all official launchers before changing test variants.
echo Paste the full path to HTGame.exe. CN and Global installations are supported by this test runner.
set "game="
set /p "game=HTGame.exe path: "
set "game=%game:"=%"
if not exist "%game%" goto missing
if not exist "logs" mkdir "logs"
:context_name
set "context=logs\test-context-%RANDOM%-%RANDOM%.log"
if exist "%context%" goto context_name
type BUILD-ID.txt > "%context%"
echo Local time: %DATE% %TIME% >> "%context%"
echo Game: "%game%" >> "%context%"
ver >> "%context%"
tzutil /g >> "%context%" 2>&1
certutil -hashfile "%game%" SHA256 >> "%context%" 2>&1
"%~dp0TouchUILaunch.exe" --NTE --nte-official --game "%game%" --log
set "result=%ERRORLEVEL%"
echo Launcher exit code: %result% >> "%context%"
echo.
echo Launcher exit code: %result%
echo After finishing the game test, exit the game and fill in RESULTS.txt.
echo Then run Collect-Logs.cmd and return its ZIP, even if startup failed.
pause
exit /b %result%
:missing
echo The selected path does not exist. No game was started.
pause
exit /b 2
