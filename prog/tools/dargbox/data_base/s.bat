taskkill /f /im dargbox-dev.exe
call dargbox.cmd -config:script:t=browser\filebrowser.ui.nut -config:use_system_cursor:b=no -path:. %1 %2 %3