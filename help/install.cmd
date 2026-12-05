REM Don't have a Windows machine to test this on right now

@ECHO OFF

TITLE "GAME INSTALLER"

MOVE . "Documents\\My Games\\RHENG\\"

winget search lua
ECHO "You will need LUA to run this program"
ECHO "install using winget install"
winget help