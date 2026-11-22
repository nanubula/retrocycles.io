; The per-user Windows installer. No admin rights, nothing outside the player's own folders.
;
;   makensis -DSOURCE=<stage>/Retrocycles -DOUTFILE=<setup.exe> -DCLASSIC=0|1 -DRELEASE=N desktop/release/installer.nsi
;
; Switches, also for tests in a scratch folder:
;   /D=<folder>       where to install (NSIS's own, must be the last argument)
;   /S                silent
;   /NOSHELL          no shortcuts and no Apps & Features entry. The uninstaller then touches neither.
;   /DATADIR=<folder> the player data the uninstaller may remove when asked, instead of %APPDATA%\Retrocycles Desktop
; Uninstaller: /S silent; /REMOVEDATA also removes the player data. Without it the data stays, and silent never asks.
; Passwords and sessions in the Windows Credential Manager stay in any case: desktop/release/README.md.

Unicode true
SetCompressor /SOLID lzma
RequestExecutionLevel user
ManifestDPIAware true

!include "MUI2.nsh"
!include "FileFunc.nsh"
!include "LogicLib.nsh"

!if ${CLASSIC} == 1
  !define PRODUCT "Retrocycles Classic"
  !define KEYNAME "RetrocyclesClassic"
!else
  !define PRODUCT "Retrocycles"
  !define KEYNAME "Retrocycles"
!endif
!define UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\${KEYNAME}"
; retrocycles:// links (src/tron/gDesktopLink.h), for this player only: the last package installed takes them
!define LINK_KEY "Software\Classes\retrocycles"
!define EXE "${PRODUCT}.exe"

Name "${PRODUCT}"
OutFile "${OUTFILE}"
InstallDir "$LOCALAPPDATA\Programs\${PRODUCT}"
BrandingText "${PRODUCT} desktop.${RELEASE}"
ShowInstDetails nevershow
Icon "..\..\tron.ico"
UninstallIcon "..\..\tron.ico"

!define MUI_ICON "..\..\tron.ico"
!define MUI_UNICON "..\..\tron.ico"
!define MUI_ABORTWARNING
!define MUI_FINISHPAGE_RUN "$INSTDIR\${EXE}"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

Var NoShell
Var DataDir

Section "Install"
  ${GetParameters} $0
  ClearErrors
  ${GetOptions} $0 "/NOSHELL" $1
  ${If} ${Errors}
    StrCpy $NoShell "0"
  ${Else}
    StrCpy $NoShell "1"
  ${EndIf}
  ClearErrors
  ${GetOptions} $0 "/DATADIR=" $DataDir
  ${If} ${Errors}
    StrCpy $DataDir "$APPDATA\Retrocycles Desktop"
  ${EndIf}
  ClearErrors

  SetOutPath "$INSTDIR"
  ; a game that runs here holds app/: this says so before anything is deleted
  ClearErrors
  ${If} ${FileExists} "$INSTDIR\app\*.*"
    Rename "$INSTDIR\app" "$INSTDIR\app.old"
    ${If} ${Errors}
      MessageBox MB_OK|MB_ICONSTOP "Please close ${PRODUCT} and run this again." /SD IDOK
      SetErrorLevel 2
      Quit
    ${EndIf}
  ${EndIf}
  ; a release before this one, and what its updater left. The player's data is elsewhere.
  RMDir /r "$INSTDIR\app.old"
  RMDir /r "$INSTDIR\versions"
  RMDir /r "$INSTDIR\update"
  ClearErrors
  File /r "${SOURCE}\*.*"
  ${If} ${Errors}
    MessageBox MB_OK|MB_ICONSTOP "Some files could not be written. Please close ${PRODUCT} and run this again." /SD IDOK
    Abort
  ${EndIf}

  ; what the uninstaller needs to know
  WriteINIStr "$INSTDIR\install.ini" "install" "noshell" "$NoShell"
  WriteINIStr "$INSTDIR\install.ini" "install" "datadir" "$DataDir"
  WriteUninstaller "$INSTDIR\uninstall.exe"

  ${If} $NoShell == "0"
    CreateShortCut "$SMPROGRAMS\${PRODUCT}.lnk" "$INSTDIR\${EXE}"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayName" "${PRODUCT}"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayIcon" "$INSTDIR\${EXE}"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayVersion" "desktop.${RELEASE}"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "Publisher" "Retrocycles"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "InstallLocation" "$INSTDIR"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "UninstallString" '"$INSTDIR\uninstall.exe"'
    WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoModify" 1
    WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoRepair" 1
    ; the links go to this install's launcher, which checks each one (desktop/launcher/launcher.c)
    DeleteRegKey HKCU "${LINK_KEY}"
    WriteRegStr HKCU "${LINK_KEY}" "" "URL:Retrocycles link"
    WriteRegStr HKCU "${LINK_KEY}" "URL Protocol" ""
    WriteRegStr HKCU "${LINK_KEY}\DefaultIcon" "" '"$INSTDIR\${EXE}",0'
    WriteRegStr HKCU "${LINK_KEY}\shell\open\command" "" '"$INSTDIR\${EXE}" "%1"'
  ${EndIf}
SectionEnd

Section "Uninstall"
  ReadINIStr $NoShell "$INSTDIR\install.ini" "install" "noshell"
  ReadINIStr $DataDir "$INSTDIR\install.ini" "install" "datadir"

  ; what install added, and what the updater and the launcher wrote beside it
  RMDir /r "$INSTDIR\app"
  RMDir /r "$INSTDIR\versions"
  RMDir /r "$INSTDIR\update"
  Delete "$INSTDIR\${EXE}"
  Delete "$INSTDIR\${EXE}.old"
  Delete "$INSTDIR\${EXE}.new"
  Delete "$INSTDIR\install.ini"
  Delete "$INSTDIR\uninstall.exe"
  RMDir "$INSTDIR"

  ${If} $NoShell != "1"
    Delete "$SMPROGRAMS\${PRODUCT}.lnk"
    DeleteRegKey HKCU "${UNINSTALL_KEY}"
    ; the links, if they are still this install's (another package may have taken them since)
    ReadRegStr $0 HKCU "${LINK_KEY}\shell\open\command" ""
    ${If} $0 == '"$INSTDIR\${EXE}" "%1"'
      DeleteRegKey HKCU "${LINK_KEY}"
    ${EndIf}
  ${EndIf}

  ; the player's settings stay unless the player asks: both packages share this folder
  ${If} $DataDir != ""
    ${GetParameters} $0
    ClearErrors
    ${GetOptions} $0 "/REMOVEDATA" $1
    ${IfNot} ${Errors}
      RMDir /r "$DataDir"
    ${ElseIfNot} ${Silent}
      MessageBox MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2 "Also remove your settings, key map and saved games from$\n$DataDir?$\n$\nBoth Retrocycles and Retrocycles Classic use this folder." IDNO keep
      RMDir /r "$DataDir"
      keep:
    ${EndIf}
  ${EndIf}
SectionEnd
