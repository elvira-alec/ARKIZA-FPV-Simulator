; Installs the simulator for the current user, without administrator rights.
; From the project folder: makensis -NOCD -DSRC=<folder with the program> -DOUT=<setup.exe> -DVERSION=<text> deploy/windows/installer.nsi
Target amd64-unicode
!include "MUI2.nsh"
!define KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\ARKIZAFlightSim"
Name "ARKIZA Flight Sim"
OutFile "${OUT}"
InstallDir "$LOCALAPPDATA\Programs\ARKIZA Flight Sim"
InstallDirRegKey HKCU "Software\ARKIZAFlightSim" "Dir"
RequestExecutionLevel user
SetCompressor /SOLID lzma
!define MUI_ICON "deploy/windows/fpvsim.ico"
!define MUI_UNICON "deploy/windows/fpvsim.ico"
!define MUI_FINISHPAGE_RUN "$INSTDIR\ARKIZA Flight Sim.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Start ARKIZA Flight Sim"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"
Section
  SetOutPath "$INSTDIR"
  File "${SRC}/ARKIZA Flight Sim.exe"
  File "${SRC}/README.txt"
  File "${SRC}/LICENSE"
  SetOutPath "$INSTDIR\data"
  File /r "${SRC}/data/*"
  SetOutPath "$INSTDIR"
  CreateShortcut "$SMPROGRAMS\ARKIZA Flight Sim.lnk" "$INSTDIR\ARKIZA Flight Sim.exe"
  CreateShortcut "$DESKTOP\ARKIZA Flight Sim.lnk" "$INSTDIR\ARKIZA Flight Sim.exe"
  WriteUninstaller "$INSTDIR\uninstall.exe"
  WriteRegStr HKCU "Software\ARKIZAFlightSim" "Dir" "$INSTDIR"
  WriteRegStr HKCU "${KEY}" "DisplayName" "ARKIZA Flight Sim"
  WriteRegStr HKCU "${KEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "${KEY}" "DisplayIcon" "$INSTDIR\ARKIZA Flight Sim.exe"
  WriteRegStr HKCU "${KEY}" "UninstallString" '"$INSTDIR\uninstall.exe"'
  WriteRegStr HKCU "${KEY}" "QuietUninstallString" '"$INSTDIR\uninstall.exe" /S'
  WriteRegDWORD HKCU "${KEY}" "NoModify" 1
  WriteRegDWORD HKCU "${KEY}" "NoRepair" 1
SectionEnd
Section "Uninstall"
  ; Only what was installed. Settings, rates and lap times in %APPDATA%\fpvsim stay.
  Delete "$INSTDIR\ARKIZA Flight Sim.exe"
  Delete "$INSTDIR\README.txt"
  Delete "$INSTDIR\LICENSE"
  RMDir /r "$INSTDIR\data"
  Delete "$INSTDIR\uninstall.exe"
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\ARKIZA Flight Sim.lnk"
  Delete "$DESKTOP\ARKIZA Flight Sim.lnk"
  DeleteRegKey HKCU "${KEY}"
  DeleteRegKey HKCU "Software\ARKIZAFlightSim"
SectionEnd
