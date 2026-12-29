; Installs the simulator for the current user, without administrator rights.
; From the project folder: makensis -NOCD -DSRC=<folder with the program> -DOUT=<setup.exe> -DVERSION=<text> deploy/windows/installer.nsi
Unicode true
!include "MUI2.nsh"
!define KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\FPVSimulator"
Name "FPV Simulator"
OutFile "${OUT}"
InstallDir "$LOCALAPPDATA\Programs\FPV Simulator"
InstallDirRegKey HKCU "Software\FPVSimulator" "Dir"
RequestExecutionLevel user
SetCompressor /SOLID lzma
!define MUI_ICON "deploy/windows/fpvsim.ico"
!define MUI_UNICON "deploy/windows/fpvsim.ico"
!define MUI_FINISHPAGE_RUN "$INSTDIR\fpv_client.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Start FPV Simulator"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"
Section
  SetOutPath "$INSTDIR"
  File "${SRC}/fpv_client.exe"
  File "${SRC}/README.txt"
  File "${SRC}/LICENSE"
  SetOutPath "$INSTDIR\data"
  File /r "${SRC}/data/*"
  SetOutPath "$INSTDIR"
  CreateShortcut "$SMPROGRAMS\FPV Simulator.lnk" "$INSTDIR\fpv_client.exe"
  CreateShortcut "$DESKTOP\FPV Simulator.lnk" "$INSTDIR\fpv_client.exe"
  WriteUninstaller "$INSTDIR\uninstall.exe"
  WriteRegStr HKCU "Software\FPVSimulator" "Dir" "$INSTDIR"
  WriteRegStr HKCU "${KEY}" "DisplayName" "FPV Simulator"
  WriteRegStr HKCU "${KEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "${KEY}" "DisplayIcon" "$INSTDIR\fpv_client.exe"
  WriteRegStr HKCU "${KEY}" "UninstallString" '"$INSTDIR\uninstall.exe"'
  WriteRegStr HKCU "${KEY}" "QuietUninstallString" '"$INSTDIR\uninstall.exe" /S'
  WriteRegDWORD HKCU "${KEY}" "NoModify" 1
  WriteRegDWORD HKCU "${KEY}" "NoRepair" 1
SectionEnd
Section "Uninstall"
  ; Only what was installed. Settings, rates and lap times in %APPDATA%\fpvsim stay.
  Delete "$INSTDIR\fpv_client.exe"
  Delete "$INSTDIR\README.txt"
  Delete "$INSTDIR\LICENSE"
  RMDir /r "$INSTDIR\data"
  Delete "$INSTDIR\uninstall.exe"
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\FPV Simulator.lnk"
  Delete "$DESKTOP\FPV Simulator.lnk"
  DeleteRegKey HKCU "${KEY}"
  DeleteRegKey HKCU "Software\FPVSimulator"
SectionEnd
