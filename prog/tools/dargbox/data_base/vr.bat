taskkill /f /im dargbox-dev.exe
call dargbox.cmd -config:script:t=browser\filebrowser.ui.nut -path:. %1 %2 %3 -config:gameplay/enableVR:b=yes