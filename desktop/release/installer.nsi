; The per-user Windows installer. No admin rights, nothing outside the player's own folders.
;
;   makensis -DSOURCE=<stage>/Retrocycles -DOUTFILE=<setup.exe> -DVERSION=<label> desktop/release/installer.nsi
;
; Both packages are "Retrocycles": the same folder, shortcut, Apps & Features entry and links, so one replaces the other.
; SOURCE says which package it is (app/config/classic.cfg, app/release.txt). An older Classic install had its own name: the
; installer removes it (OLD_CLASSIC_KEY), but never the player's data.
;
; There is no folder page: an install goes to the player's own %LOCALAPPDATA%\Programs\Retrocycles, which other users of the
; computer cannot write, or into the folder of the install that is there already (its InstallLocation), so an upgrade stays where it is.
;
; Switches, also for tests in a scratch folder:
;   /D=<folder>       where to install (NSIS's own, must be the last argument)
;   /S                silent
;   /NOSHELL          no shortcuts and no Apps & Features entry. The uninstaller then touches neither.
;   /DATADIR=<folder> the player data the uninstaller may remove when asked, instead of %APPDATA%\Retrocycles Desktop
; Uninstaller: /S silent; /REMOVEDATA also removes the player data. Without it the data stays, and silent never asks.
; Removing the data also removes our entries in the Windows Credential Manager: the sign-in ("Retrocycles device session")
; and the kept logins ("Retrocycles classic login/<name>/<method>"), found by that prefix. Nothing else there is touched.
;   /CREDTEST=rc-test-<n>  for tests: in place of ours, the entries "rc-test-<n> session" and "rc-test-<n> login/*"

Unicode true
SetCompressor /SOLID lzma
RequestExecutionLevel user
ManifestDPIAware true

!include "MUI2.nsh"
!include "FileFunc.nsh"
!include "LogicLib.nsh"

!define PRODUCT "Retrocycles"
!define UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\Retrocycles"
; the Classic package's own entry before both packages had one name
!define OLD_CLASSIC "Retrocycles Classic"
!define OLD_CLASSIC_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\RetrocyclesClassic"
; retrocycles:// links (src/tron/gDesktopLink.h), for this player only: the last package installed takes them
!define LINK_KEY "Software\Classes\retrocycles"
!define EXE "${PRODUCT}.exe"

Name "${PRODUCT}"
OutFile "${OUTFILE}"
InstallDir "$LOCALAPPDATA\Programs\${PRODUCT}"
InstallDirRegKey HKCU "${UNINSTALL_KEY}" "InstallLocation"
BrandingText "${PRODUCT} ${VERSION}"
ShowInstDetails nevershow
Icon "..\..\tron.ico"
UninstallIcon "..\..\tron.ico"

!define MUI_ICON "..\..\tron.ico"
!define MUI_UNICON "..\..\tron.ico"
!define MUI_ABORTWARNING
!define MUI_FINISHPAGE_RUN "$INSTDIR\${EXE}"
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

Var NoShell
Var DataDir
Var OldDir
Var OldMoved
Var FilesFailed

; Removes our entries in the Windows Credential Manager (src/tron/gBrowserDesktop.cpp sg_sessionStoreDefault,
; src/engine/ePlayer.cpp se_LoginStoreKey): the session by its name, the logins by their prefix (CredEnumerateW's filter).
Function un.RemoveCredentials
  StrCpy $R0 "Retrocycles device session"
  StrCpy $R1 "Retrocycles classic login/*"
  ${GetParameters} $0
  ClearErrors
  ${GetOptions} $0 "/CREDTEST=" $R2
  ${IfNot} ${Errors}
    StrCpy $R3 $R2 8
    ${If} $R3 != "rc-test-"
      Return ; a test's names only
    ${EndIf}
    StrCpy $R0 "$R2 session"
    StrCpy $R1 "$R2 login/*"
  ${EndIf}
  ClearErrors
  ; CRED_TYPE_GENERIC = 1
  System::Call 'advapi32::CredDeleteW(w R0, i 1, i 0) i .r0'
  System::Call 'advapi32::CredEnumerateW(w R1, i 0, *i .r1, *p .r2) i .r0'
  ${If} $0 <> 0
    StrCpy $3 0
    ${DoWhile} $3 < $1
      ; the array holds pointers to CREDENTIALW; TargetName is at offset 8 (after Flags and Type) in both builds
      IntOp $4 $3 * ${NSIS_PTR_SIZE}
      IntPtrOp $5 $2 + $4
      System::Call '*$5(p .r6)'
      IntPtrOp $6 $6 + 8
      System::Call '*$6(p .r7)'
      System::Call 'advapi32::CredDeleteW(p r7, i 1, i 0) i .r0'
      IntOp $3 $3 + 1
    ${Loop}
    System::Call 'advapi32::CredFree(p r2)'
  ${EndIf}
FunctionEnd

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

  ; an older Classic install in its own folder (only with shortcuts: a /NOSHELL test never touches another install). A game
  ; that runs there holds its app/, as below.
  StrCpy $OldDir ""
  StrCpy $OldMoved "0"
  ${If} $NoShell == "0"
    ReadRegStr $OldDir HKCU "${OLD_CLASSIC_KEY}" "InstallLocation"
  ${EndIf}
  ClearErrors
  ${If} $OldDir != ""
  ${AndIf} $OldDir != $INSTDIR
  ${AndIf} ${FileExists} "$OldDir\app\*.*"
    Rename "$OldDir\app" "$OldDir\app.old"
    ${If} ${Errors}
      MessageBox MB_OK|MB_ICONSTOP "Please close ${OLD_CLASSIC} and run this again." /SD IDOK
      SetErrorLevel 2
      Quit
    ${EndIf}
    StrCpy $OldMoved "1"
  ${EndIf}

  SetOutPath "$INSTDIR"
  ; a game that runs here holds app/: this says so before anything is deleted
  ClearErrors
  ${If} ${FileExists} "$INSTDIR\app\*.*"
    Rename "$INSTDIR\app" "$INSTDIR\app.old"
    ${If} ${Errors}
      ${If} $OldMoved == "1"
        Rename "$OldDir\app.old" "$OldDir\app"
      ${EndIf}
      MessageBox MB_OK|MB_ICONSTOP "Please close ${PRODUCT} and run this again." /SD IDOK
      SetErrorLevel 2
      Quit
    ${EndIf}
  ${EndIf}
  ; a release before this one, and what its updater left. The player's data is elsewhere. launcher.log stays: it tells
  ; what happened before this install (a game that ended with an error, a release that was rolled back), and players
  ; often install again after such a start. The launcher keeps it below 64 KB.
  ; a .keep left by an install that was stopped (its own file error box's Abort) is that log: back into update\ first,
  ; unless the launcher wrote a newer one since
  ${If} ${FileExists} "$INSTDIR\launcher.log.keep"
    ${IfNot} ${FileExists} "$INSTDIR\update\launcher.log"
      CreateDirectory "$INSTDIR\update"
      Rename "$INSTDIR\launcher.log.keep" "$INSTDIR\update\launcher.log"
    ${EndIf}
    Delete "$INSTDIR\launcher.log.keep"
  ${EndIf}
  Rename "$INSTDIR\update\launcher.log" "$INSTDIR\launcher.log.keep"
  RMDir /r "$INSTDIR\app.old"
  RMDir /r "$INSTDIR\versions"
  RMDir /r "$INSTDIR\update"
  ClearErrors
  File /r "${SOURCE}\*.*"
  StrCpy $FilesFailed "0"
  ${If} ${Errors}
    StrCpy $FilesFailed "1"
  ${EndIf}
  ; the log goes back also when the files failed: the next install keeps it again
  ${If} ${FileExists} "$INSTDIR\launcher.log.keep"
    CreateDirectory "$INSTDIR\update"
    Rename "$INSTDIR\launcher.log.keep" "$INSTDIR\update\launcher.log"
  ${EndIf}
  ClearErrors
  ${If} $FilesFailed == "1"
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
    WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayVersion" "${VERSION}"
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

  ; the older Classic install: its shortcut, its Apps & Features entry and its files, as its uninstaller would. The data stays.
  ${If} $OldDir != ""
    Delete "$SMPROGRAMS\${OLD_CLASSIC}.lnk"
    DeleteRegKey HKCU "${OLD_CLASSIC_KEY}"
    Delete "$OldDir\${OLD_CLASSIC}.exe"
    Delete "$OldDir\${OLD_CLASSIC}.exe.old"
    Delete "$OldDir\${OLD_CLASSIC}.exe.new"
    ${If} $OldDir != $INSTDIR
      RMDir /r "$OldDir\app.old"
      RMDir /r "$OldDir\versions"
      RMDir /r "$OldDir\update"
      Delete "$OldDir\install.ini"
      Delete "$OldDir\uninstall.exe"
      RMDir "$OldDir"
    ${EndIf}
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
  Delete "$INSTDIR\launcher.log.keep"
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

  ; the player's settings, sign-in and kept logins stay unless the player asks: both packages use them
  ${If} $DataDir != ""
    ${GetParameters} $0
    ClearErrors
    ${GetOptions} $0 "/REMOVEDATA" $1
    ${IfNot} ${Errors}
      RMDir /r "$DataDir"
      Call un.RemoveCredentials
    ${ElseIfNot} ${Silent}
      MessageBox MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2 "Also remove your settings, key map, saved games, sign-in and saved passwords?$\n$\nThe files are in $DataDir." IDNO keep
      RMDir /r "$DataDir"
      Call un.RemoveCredentials
      keep:
    ${EndIf}
  ${EndIf}
SectionEnd
