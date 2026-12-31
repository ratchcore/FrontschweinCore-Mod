; FrontschweinCore setup. The player's game (GOG or Steam) is only read: it is copied to <Zielordner>\Spiel, and HogsFix and the
; launcher go into that copy and next to it. /UPDATE (used by the launcher) replaces the program files only.
Unicode true
!include "MUI2.nsh"
!include "LogicLib.nsh"
!include "FileFunc.nsh"
!include "WordFunc.nsh"
!include "nsDialogs.nsh"

!define NAME "FrontschweinCore"
!define UNINSTALL "Software\Microsoft\Windows\CurrentVersion\Uninstall\${NAME}"

Name "FrontschweinCore ${VERSION}"
OutFile "${OUTFILE}"
RequestExecutionLevel user
InstallDir "$LOCALAPPDATA\${NAME}"
InstallDirRegKey HKCU "${UNINSTALL}" "InstallLocation"
SetCompressor /SOLID lzma
ManifestDPIAware true
BrandingText "RatchCore"
VIProductVersion "${VERSION}.0"
VIAddVersionKey "ProductName" "FrontschweinCore"
VIAddVersionKey "FileDescription" "FrontschweinCore Installer"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "CompanyName" "RatchCore"
VIAddVersionKey "LegalCopyright" "RatchCore"

Var GameDir
Var IsUpdate
Var GogDir
Var SteamDir
Var RadioGog
Var RadioSteam
Var PathBox

!define MUI_ICON "..\src\assets\app.ico"
!define MUI_UNICON "..\src\assets\app.ico"
!define MUI_ABORTWARNING
!define MUI_LANGDLL_ALLLANGUAGES
!define MUI_LANGDLL_REGISTRY_ROOT HKCU
!define MUI_LANGDLL_REGISTRY_KEY "${UNINSTALL}"
!define MUI_LANGDLL_REGISTRY_VALUENAME "Language"

!define MUI_WELCOMEPAGE_TEXT "$(Welcome)"
!insertmacro MUI_PAGE_WELCOME
Page custom GamePage CheckGame
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_TITLE "$(Done)"
!define MUI_FINISHPAGE_RUN "$INSTDIR\Launcher\FCLauncher.exe"
!define MUI_FINISHPAGE_RUN_TEXT "$(RunLauncher)"
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
; the first one is used on a Windows in another language
!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "German"
!insertmacro MUI_RESERVEFILE_LANGDLL

!macro Text name de en
  LangString ${name} ${LANG_GERMAN} "${de}"
  LangString ${name} ${LANG_ENGLISH} "${en}"
!macroend
!insertmacro Text Welcome "Mod für Frontschweine / Hogs of War mit eigenem Launcher.$\r$\n$\r$\nDu brauchst das installierte Spiel von GOG oder Steam. Es wird nicht verändert: Der Installer legt eine eigene Kopie an und richtet alles darin ein.$\r$\n$\r$\nInoffizielles Fanprojekt von RatchCore, ohne Spieldateien." "A mod for Hogs of War with its own launcher.$\r$\n$\r$\nYou need the installed game from GOG or Steam. It is not changed: the setup makes its own copy and puts everything into that.$\r$\n$\r$\nAn unofficial fan project by RatchCore, without game files."
!insertmacro Text Done "Fertig!" "Done!"
!insertmacro Text RunLauncher "FC Launcher starten" "Start FC Launcher"
!insertmacro Text GameTitle "Dein Spiel" "Your game"
!insertmacro Text GameSubtitle "Welche Version hast du, und wo ist sie installiert?" "Which version do you have, and where is it installed?"
!insertmacro Text GogRadio "GOG-Version" "GOG version"
!insertmacro Text SteamRadio "Steam-Version" "Steam version"
!insertmacro Text FolderLabel "Ordner mit warhogs_.exe (wird nur gelesen):" "Folder with warhogs_.exe (it is only read):"
!insertmacro Text Browse "Durchsuchen" "Browse"
!insertmacro Text BrowseTitle "Ordner von Hogs of War wählen" "Choose the folder of Hogs of War"
!insertmacro Text FoundHint "Ein gefundenes Spiel ist schon eingetragen." "A game that was found is filled in already."
!insertmacro Text NoExe "In diesem Ordner liegt keine warhogs_.exe. Wähle den Ordner, in dem Hogs of War installiert ist." "There is no warhogs_.exe in this folder. Choose the folder Hogs of War is installed in."
!insertmacro Text WrongExe "Diese warhogs_.exe ist eine unbekannte Version. Unterstützt werden die von GOG und Steam." "This warhogs_.exe is an unknown version. The GOG and Steam ones are supported."
!insertmacro Text CloseLauncher "Bitte schließe den FC Launcher." "Please close FC Launcher."
!insertmacro Text LauncherRunning "Der FC Launcher läuft noch." "FC Launcher is still running."
!insertmacro Text NotFound "Das Spiel (GOG oder Steam) wurde nicht gefunden." "The game (GOG or Steam) was not found."
!insertmacro Text NotFoundShort "Spiel nicht gefunden." "Game not found."
!insertmacro Text Copying "Kopiere das Spiel aus" "Copying the game from"
!insertmacro Text CopyFailed "Das Spiel ließ sich nicht vollständig kopieren. Ist genug Platz frei?" "The game could not be copied completely. Is there enough free space?"
!insertmacro Text CopyFailedShort "Kopieren fehlgeschlagen." "Copying failed."
!insertmacro Text UpdateFailed "Das Update hat nicht geklappt." "The update failed."
!insertmacro Text DeleteCopy "Auch die Spielkopie löschen? Darin liegen deine Spielstände.$\r$\nDein ursprünglich installiertes Spiel bleibt in jedem Fall." "Also delete the copy of the game? It holds your saved games.$\r$\nThe game you had installed stays in any case."

; keeps the folder in the variable if the game is there and none was found yet
!macro Try var path
  ${If} ${var} == ""
  ${AndIf} ${FileExists} "${path}\warhogs_.exe"
    StrCpy ${var} "${path}"
  ${EndIf}
!macroend

; Looks for both versions; $GameDir becomes GOG's if there is one, else Steam's
Function FindGame
  SetRegView 32
  StrCpy $1 0
  ${Do}
    EnumRegKey $2 HKLM "SOFTWARE\GOG.com\Games" $1
    ${If} $2 == ""
      ${ExitDo}
    ${EndIf}
    ReadRegStr $0 HKLM "SOFTWARE\GOG.com\Games\$2" "path"
    ${If} $0 != ""
      !insertmacro Try $GogDir "$0"
    ${EndIf}
    IntOp $1 $1 + 1
  ${Loop}
  ReadRegStr $0 HKLM "SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\Hogs Of War" "InstallLocation"
  ${If} $0 != ""
    !insertmacro Try $GogDir "$0"
  ${EndIf}
  !insertmacro Try $GogDir "C:\GOG Games\Hogs of War"
  !insertmacro Try $GogDir "C:\Program Files (x86)\GOG Galaxy\Games\Hogs of War"
  SetRegView lastused
  Call FindSteam
  StrCpy $GameDir $GogDir
  ${If} $GameDir == ""
    StrCpy $GameDir $SteamDir
  ${EndIf}
FunctionEnd

; Steam's own folder and every library listed in libraryfolders.vdf
Function FindSteam
  ReadRegStr $0 HKCU "Software\Valve\Steam" "SteamPath"
  ${If} $0 == ""
    StrCpy $0 "$PROGRAMFILES32\Steam"
  ${EndIf}
  ${WordReplace} $0 "/" "\" "+" $0
  !insertmacro Try $SteamDir "$0\steamapps\common\HogsofWar"
  ClearErrors
  FileOpen $1 "$0\steamapps\libraryfolders.vdf" r
  ${If} ${Errors}
    Return
  ${EndIf}
  ${Do}
    ClearErrors
    FileRead $1 $2
    ${If} ${Errors}
      ${ExitDo}
    ${EndIf}
    ; <tabs>"path"<tabs>"E:\\SteamLibrary"
    ${WordFind} $2 '"' "+2" $3
    ${If} $3 == "path"
      ${WordFind} $2 '"' "+4" $4
      ${WordReplace} $4 "\\" "\" "+" $4
      !insertmacro Try $SteamDir "$4\steamapps\common\HogsofWar"
    ${EndIf}
  ${Loop}
  FileClose $1
FunctionEnd

Function GamePage
  ${If} ${FileExists} "$INSTDIR\Spiel\warhogs_.exe"
    Abort       ; the copy is there already, only the program files are renewed
  ${EndIf}
  !insertmacro MUI_HEADER_TEXT "$(GameTitle)" "$(GameSubtitle)"
  nsDialogs::Create 1018
  Pop $0
  ${NSD_CreateRadioButton} 0 4u 100u 12u "$(GogRadio)"
  Pop $RadioGog
  ${NSD_CreateRadioButton} 110u 4u 120u 12u "$(SteamRadio)"
  Pop $RadioSteam
  ${NSD_CreateLabel} 0 30u 100% 10u "$(FolderLabel)"
  Pop $0
  ${NSD_CreateText} 0 42u 230u 13u "$GameDir"
  Pop $PathBox
  ${NSD_CreateButton} 236u 41u 64u 15u "$(Browse)"
  Pop $0
  ${NSD_OnClick} $0 BrowseGame
  ${NSD_CreateLabel} 0 64u 100% 20u "$(FoundHint)"
  Pop $0
  ${If} $GameDir != ""
  ${AndIf} ${FileExists} "$GameDir\steam_api.dll"
    ${NSD_Check} $RadioSteam
  ${Else}
    ${NSD_Check} $RadioGog
  ${EndIf}
  ${NSD_OnClick} $RadioGog ChooseGog
  ${NSD_OnClick} $RadioSteam ChooseSteam
  nsDialogs::Show
FunctionEnd

Function ChooseGog
  Pop $0
  ${NSD_SetText} $PathBox "$GogDir"
FunctionEnd

Function ChooseSteam
  Pop $0
  ${NSD_SetText} $PathBox "$SteamDir"
FunctionEnd

Function BrowseGame
  Pop $0
  ${NSD_GetText} $PathBox $1
  nsDialogs::SelectFolderDialog "$(BrowseTitle)" "$1"
  Pop $0
  ${If} $0 != error
    ${NSD_SetText} $PathBox "$0"
  ${EndIf}
FunctionEnd

Function .onInit
  StrCpy $GameDir ""
  StrCpy $GogDir ""
  StrCpy $SteamDir ""
  StrCpy $IsUpdate 0
  ${GetParameters} $R0
  ClearErrors
  ${GetOptions} $R0 "/UPDATE" $R1
  ${IfNot} ${Errors}
    StrCpy $IsUpdate 1
  ${EndIf}
  ${If} $IsUpdate == 0
    !insertmacro MUI_LANGDLL_DISPLAY
  ${EndIf}
  ; /GAME=folder for installing without the pages
  ClearErrors
  ${GetOptions} $R0 "/GAME=" $R1
  ${IfNot} ${Errors}
    StrCpy $GameDir $R1
  ${EndIf}
  ${If} $GameDir == ""
    Call FindGame
  ${EndIf}
FunctionEnd

; Sets the error flag unless $GameDir holds the warhogs_.exe of GOG and Steam (the header value HogsFix knows it by)
Function IsKnownGame
  ClearErrors
  FileOpen $0 "$GameDir\warhogs_.exe" r
  ${If} ${Errors}
    Return
  ${EndIf}
  FileSeek $0 60 SET
  FileReadWord $0 $1          ; start of the PE header
  IntOp $1 $1 + 8
  FileSeek $0 $1 SET
  FileReadWord $0 $2          ; time stamp 0x3A069F75
  FileReadWord $0 $3
  FileClose $0
  ${If} $2 != 40821
  ${OrIf} $3 != 14854
    SetErrors
  ${EndIf}
FunctionEnd

Function CheckGame
  ${NSD_GetText} $PathBox $GameDir
  ${IfNot} ${FileExists} "$GameDir\warhogs_.exe"
    MessageBox MB_ICONEXCLAMATION "$(NoExe)"
    Abort
  ${EndIf}
  Call IsKnownGame
  ${If} ${Errors}
    MessageBox MB_ICONEXCLAMATION "$(WrongExe)"
    Abort
  ${EndIf}
FunctionEnd

; The launcher cannot be replaced while it is open
Function WaitForLauncher
  ${IfNot} ${FileExists} "$INSTDIR\Launcher\FCLauncher.exe"
    Return
  ${EndIf}
  StrCpy $1 0
  ${Do}
    ClearErrors
    FileOpen $0 "$INSTDIR\Launcher\FCLauncher.exe" a
    ${IfNot} ${Errors}
      FileClose $0
      Return
    ${EndIf}
    IntOp $1 $1 + 1
    ${If} $1 > 60
      MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "$(CloseLauncher)" /SD IDCANCEL IDRETRY again
      Abort "$(LauncherRunning)"
      again:
      StrCpy $1 0
    ${EndIf}
    Sleep 500
  ${Loop}
FunctionEnd

Section
  Call WaitForLauncher

  ${IfNot} ${FileExists} "$INSTDIR\Spiel\warhogs_.exe"
    Call IsKnownGame
    ${If} ${Errors}
      MessageBox MB_ICONSTOP "$(NotFound)" /SD IDOK
      SetErrorLevel 2
      Abort "$(NotFoundShort)"
    ${EndIf}
    DetailPrint "$(Copying) $GameDir ..."
    CreateDirectory "$INSTDIR\Spiel"
    ClearErrors
    CopyFiles /SILENT "$GameDir\*.*" "$INSTDIR\Spiel"
    ${If} ${Errors}
      ; without the exe the next run copies again
      Delete "$INSTDIR\Spiel\warhogs_.exe"
      MessageBox MB_ICONSTOP "$(CopyFailed)" /SD IDOK
      SetErrorLevel 3
      Abort "$(CopyFailedShort)"
    ${EndIf}
    ; GOG's uninstaller in the copy could remove the original installation
    Delete "$INSTDIR\Spiel\unins*.*"
    Delete "$INSTDIR\Spiel\*.lnk"
    ; the copy of the game's settings must not point back at the original
    ${If} ${FileExists} "$INSTDIR\Spiel\warhogs_.ini"
      WriteINIStr "$INSTDIR\Spiel\warhogs_.ini" "Installation" "InitialPath" "$INSTDIR\Spiel"
    ${EndIf}
  ${EndIf}

  SetOutPath "$INSTDIR\Spiel"
  File "${STAGE}\Spiel\dinput.dll"
  File "${STAGE}\Spiel\HogsFix.asi"
  File "${STAGE}\Spiel\HogsFix-README.txt"
  File "${STAGE}\Spiel\LICENSE-UltimateASILoader.txt"
  SetOverwrite off          ; keeps the player's settings
  File "${STAGE}\Spiel\HogsFix.ini"
  SetOverwrite on

  SetOutPath "$INSTDIR\Launcher"
  File /r "${STAGE}\Launcher\*.*"

  ${If} $IsUpdate == 0
    SetOutPath "$INSTDIR\Launcher"       ; working folder of the shortcuts
    CreateShortcut "$DESKTOP\FC Launcher.lnk" "$INSTDIR\Launcher\FCLauncher.exe"
    CreateShortcut "$SMPROGRAMS\FC Launcher.lnk" "$INSTDIR\Launcher\FCLauncher.exe"
    WriteUninstaller "$INSTDIR\Deinstallieren.exe"
    CreateDirectory "$LOCALAPPDATA\${NAME}"
    FileOpen $0 "$LOCALAPPDATA\${NAME}\sprache.txt" w
    ${If} $LANGUAGE == ${LANG_GERMAN}
      FileWrite $0 "de"
    ${Else}
      FileWrite $0 "en"
    ${EndIf}
    FileClose $0
    WriteRegStr HKCU "${UNINSTALL}" "DisplayName" "FrontschweinCore"
    WriteRegStr HKCU "${UNINSTALL}" "DisplayVersion" "${VERSION}"
    WriteRegStr HKCU "${UNINSTALL}" "Publisher" "RatchCore"
    WriteRegStr HKCU "${UNINSTALL}" "DisplayIcon" "$INSTDIR\Launcher\FCLauncher.exe"
    WriteRegStr HKCU "${UNINSTALL}" "InstallLocation" "$INSTDIR"
    WriteRegStr HKCU "${UNINSTALL}" "UninstallString" '"$INSTDIR\Deinstallieren.exe"'
    WriteRegDWORD HKCU "${UNINSTALL}" "NoModify" 1
    WriteRegDWORD HKCU "${UNINSTALL}" "NoRepair" 1
  ${Else}
    ReadRegStr $0 HKCU "${UNINSTALL}" "InstallLocation"
    ${If} $0 == $INSTDIR
      WriteRegStr HKCU "${UNINSTALL}" "DisplayVersion" "${VERSION}"
    ${EndIf}
  ${EndIf}
SectionEnd

Function .onInstSuccess
  ${If} $IsUpdate == 1
    Exec '"$INSTDIR\Launcher\FCLauncher.exe"'
  ${EndIf}
FunctionEnd

Function .onInstFailed
  ${If} $IsUpdate == 1
    MessageBox MB_ICONSTOP "$(UpdateFailed)" /SD IDOK
  ${EndIf}
FunctionEnd

Function un.onInit
  !insertmacro MUI_UNGETLANGUAGE
FunctionEnd

Section "Uninstall"
  RMDir /r "$INSTDIR\Launcher"      ; with the intro made on this PC
  MessageBox MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2 "$(DeleteCopy)" /SD IDNO IDNO keep
    RMDir /r "$INSTDIR\Spiel"
    ; second copy the launcher may have made of the other version
    RMDir /r "$INSTDIR\Spiel-GOG"
    RMDir /r "$INSTDIR\Spiel-Steam"
  keep:
  Delete "$INSTDIR\Deinstallieren.exe"
  RMDir "$INSTDIR"
  Delete "$DESKTOP\FC Launcher.lnk"
  Delete "$SMPROGRAMS\FC Launcher.lnk"
  DeleteRegKey HKCU "${UNINSTALL}"
SectionEnd
