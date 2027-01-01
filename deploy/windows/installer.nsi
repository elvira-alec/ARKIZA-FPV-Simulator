; Installs the simulator for the current user, without administrator rights.
; From the project folder: makensis -NOCD -DSRC=<folder with the program> -DOUT=<setup.exe> -DVERSION=<text> deploy/windows/installer.nsi
Target amd64-unicode
!include "MUI2.nsh"
!include "FileFunc.nsh"
!define EXE "$INSTDIR\ARKIZA Flight Sim.exe"
Var Update ; 1 when the game started this to update itself
!define KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\ARKIZAFlightSim"
Name "ARKIZA Flight Sim"
OutFile "${OUT}"
InstallDir "$LOCALAPPDATA\Programs\ARKIZA Flight Sim"
InstallDirRegKey HKCU "Software\ARKIZAFlightSim" "Dir"
RequestExecutionLevel user
SetCompressor /SOLID lzma
SetCompressorDictSize 64  ; several maps share the same photographs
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
Function .onInit
  ${GetParameters} $0
  ClearErrors
  ${GetOptions} $0 "/UPDATE" $1
  StrCpy $Update 0
  IfErrors +2
  StrCpy $Update 1
  ReadRegStr $1 HKCU "${KEY}" "DisplayVersion"
  StrCmp $1 "" +2
  StrCpy $1 " (installed: $1)"
  StrCpy $1 "Version ${VERSION}$1"
FunctionEnd
Section
  ; The game may still be closing. A program that runs cannot be opened for writing.
  StrCpy $2 0
wait:
  IfFileExists "${EXE}" 0 free
  ClearErrors
  FileOpen $3 "${EXE}" a
  IfErrors 0 close
  IntOp $2 $2 + 1
  Sleep 250
  IntCmp $2 120 0 wait 0
  IfSilent +2
  MessageBox MB_OK|MB_ICONEXCLAMATION "Please close ARKIZA Flight Sim, then start the setup again."
  SetErrorLevel 3
  Abort "The game is still running."
close:
  FileClose $3
free:
  DetailPrint $1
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
  StrCmp $Update 1 0 +2
  Exec '"${EXE}"'
SectionEnd
Section "Uninstall"
  ; Settings, rates and lap times stay unless the pilot says otherwise. Without windows (/S) they always stay.
  Delete "$INSTDIR\ARKIZA Flight Sim.exe"
  Delete "$INSTDIR\README.txt"
  Delete "$INSTDIR\LICENSE"
  RMDir /r "$INSTDIR\data"
  Delete "$INSTDIR\uninstall.exe"
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\ARKIZA Flight Sim.lnk"
  Delete "$DESKTOP\ARKIZA Flight Sim.lnk"
  DeleteRegKey HKCU "${KEY}"
  MessageBox MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2 "Also delete your settings, rates and lap times?" /SD IDNO IDNO keep
  RMDir /r "$APPDATA\fpvsim"
keep:
  DeleteRegKey HKCU "Software\ARKIZAFlightSim"
SectionEnd
