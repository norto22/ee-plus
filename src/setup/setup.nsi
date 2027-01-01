; ${EEP_TITLE} 3.5 - one-file installer (NSIS 3, Unicode)
; Build: make setup (makensis -DGEN=<folder of product.nsh> -DPKG=<the ${EEP_TOOLS_DIR} package folder> setup.nsi)
;
; One run installs everything: it finds every copy of Empire Earth on the PC - Steam's, GOG's (or the CD's) and
; NeoEE's (online play) - and installs ${EEP_NAME} into each one that is ticked (all of them by
; default), with the screen size of the monitor. It unpacks the package to a temporary folder and runs
; the same install script as "Install ${EEP_FILE_NAME}.bat" for each copy (backups, manifest, exe patch,
; settings). The maintenance scripts and an uninstaller stay in <game>\${EEP_TOOLS_DIR}; Windows
; "Apps" lists "${EEP_TITLE}" (and "... (Steam)", "... (NeoEE)") with an Uninstall button.

Unicode true
ManifestDPIAware true
SetCompressor /SOLID lzma
SetCompressorDictSize 64
RequestExecutionLevel admin

!include "${GEN}/product.nsh"            ; every ${EEP_...} name and the version, from src/product.h and src/version.h
!define VERSION "${EEP_VERSION}"
!define UNKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\${EEP_UNINSTALL_ID}"
; by its full path: Windows looks for a bare name in the folder Setup was started from first, and Setup has administrator rights
!define POWERSHELL '"$SYSDIR\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -NonInteractive -ExecutionPolicy Bypass -File'
!ifndef PKG
  !define PKG "..\pkg\${EEP_TOOLS_DIR}"
!endif

Name "${EEP_TITLE} ${VERSION}"
!ifndef OUT
  !define OUT "${EEP_FILE_NAME} Setup.exe"
!endif
OutFile "${OUT}"
InstallDir "C:\GOG Games\Empire Earth"
BrandingText "${EEP_TITLE} ${VERSION}"
ShowInstDetails show
ShowUninstDetails show

VIProductVersion "${EEP_VERSION}.0"
VIAddVersionKey "ProductName" "${EEP_TITLE}"
VIAddVersionKey "FileDescription" "${EEP_TITLE} ${VERSION} setup"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "ProductVersion" "${VERSION}"
VIAddVersionKey "LegalCopyright" "${EEP_TITLE} mod (not affiliated with Sierra, Activision, Valve or GOG)"

!include MUI2.nsh
!include nsDialogs.nsh
!include LogicLib.nsh
!include FileFunc.nsh
!include StrFunc.nsh
!include WordFunc.nsh
${StrStr}

!define MUI_ICON "${EEP_ID}.ico"
!define MUI_UNICON "${EEP_ID}.ico"
!define MUI_WELCOMEFINISHPAGE_BITMAP "wizard.bmp"
!define MUI_UNWELCOMEFINISHPAGE_BITMAP "wizard.bmp"
!define MUI_HEADERIMAGE
!define MUI_HEADERIMAGE_BITMAP "header.bmp"
!define MUI_HEADERIMAGE_RIGHT
!define MUI_ABORTWARNING

Var Screen
Var Hud
Var HD
Var Dgv
Var RadScr0
Var RadScr1
Var RadScr2
Var RadScr3
Var RadHud0
Var RadHud1
Var RadHud2
Var ChkHD
Var ChkDgv
Var MonW
Var MonH
Var UnKey      ; 3.5: GOG / Gold and NeoEE each get their own entry in Windows Settings > Apps
Var UnName
Var SteamDir   ; 3.5: every copy of the game Setup found, installed in one go (3.11: Steam's and GOG's apart)
Var GogDir
Var NeoDir
Var OtherDir
Var UseSteam
Var UseGog
Var UseNeo
Var AocSteam   ; 3.9: The Art of Conquest next to each of them
Var AocGog
Var AocNeo
Var UseAoc
Var ChkAoc
Var ChkSteam
Var ChkGog
Var ChkNeo
Var TxtOther
Var RunDir     ; 3.5.1: the copy the finish page starts (the first one installed)
Var Done
Var Failed
Var FinText
Var Lost       ; 3.13.2: the programs of ${EEP_NAME} that are missing, one on a line ("" = all there)
Var LostAll    ; ... in any of the game folders
Var Taken      ; a folder whose script stopped because a program was gone or blocked
Var Reached    ; 1 = this version's programs were copied to the folder
Var Tag        ; the folder's name in the list of jobs
Var Copied     ; the folders where they were
Var Warn       ; what the finish page adds: a copy whose exe ${EEP_NAME} does not know
Var HudWas     ; the sizes and textures the options page starts with: a copy that has ${EEP_NAME} already
Var ScreenWas  ; keeps its own unless the player changes them there
Var HDWas
Var New        ; 1 = ${EEP_NAME} was not in this folder before
Var Foreign    ; a chosen folder that holds ${EEP_FOREIGN_NAME} ("" if none)
Var ForeignSign  ; what was found there
Var UseOne     ; 3.13.0 (#104): make the one game
Var OneDir     ; its folder
Var OneEE      ; the copies it is made from: Steam's, else GOG's ("" = not both games)
Var OneAoc
Var OneMB
Var ChkOne
Var TxtOne

!define MUI_WELCOMEPAGE_TITLE "${EEP_TITLE} ${VERSION}"
!define MUI_WELCOMEPAGE_TEXT "This installs ${EEP_TITLE} in one go - into your Steam and GOG games and into NeoEE's copy for online play, whichever you have (The Art of Conquest too):$\r$\n$\r$\n\
  - New menus and HUD, sharp at 1440p and 4K$\r$\n\
  - Modern Direct3D 11 graphics: shadows, smooth edges, better water and weather$\r$\n\
  - A launcher, in-game settings (F12) and a report after every match$\r$\n$\r$\n\
  Everything it changes is backed up first, and Windows Settings > Apps can remove it again.$\r$\n$\r$\n\
  Close Empire Earth before you continue."
!insertmacro MUI_PAGE_WELCOME

Page custom OptionsShow OptionsLeave
Page custom OneShow OneLeave

!insertmacro MUI_PAGE_INSTFILES

!define MUI_FINISHPAGE_TITLE "${EEP_TITLE} is installed"
!define MUI_FINISHPAGE_TEXT "$FinText"
!define MUI_FINISHPAGE_RUN
!define MUI_FINISHPAGE_RUN_TEXT "Open the ${EEP_NAME} launcher now"
!define MUI_FINISHPAGE_RUN_FUNCTION RunLauncher
!define MUI_FINISHPAGE_SHOWREADME "$RunDir\${EEP_TOOLS_DIR}\README.txt"
!define MUI_FINISHPAGE_SHOWREADME_TEXT "Show the README"
!define MUI_FINISHPAGE_SHOWREADME_NOTCHECKED
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "English"

; ------------------------------------------------------------------ finding the game
Function GameIn
  ; $R9 = a folder someone chose or the registry named; on return $R9 = the folder that holds
  ; "Empire Earth.exe" ("" if none). 3.5.1: GOG's Gold edition keeps the game one folder down
  ; (<folder>\Empire Earth\Empire Earth.exe, next to "Empire Earth - The Art of Conquest").
  ${If} $R9 == ""
    Return
  ${EndIf}
  StrCpy $R8 $R9 1 -1
  ${If} $R8 == "\"
    StrCpy $R9 $R9 -1
  ${EndIf}
  IfFileExists "$R9\Empire Earth.exe" 0 +2
    Return
  IfFileExists "$R9\Empire Earth\Empire Earth.exe" 0 +3
    StrCpy $R9 "$R9\Empire Earth"
    Return
  StrCpy $R9 ""
FunctionEnd

Function Edition
  ; $R9 = a game folder; $R4 = "NeoEE", "${EEP_EDITION_STEAM}" or "" (GOG, CD). The scripts and the launcher tell them apart in the same way.
  StrCpy $R4 "NeoEE"
  IfFileExists "$R9\neoee.dll" done
  ${StrStr} $R4 "$R9\" "\steamapps\"
  ${If} $R4 != ""
    StrCpy $R4 "${EEP_EDITION_STEAM}"
  ${EndIf}
  done:
FunctionEnd

Function TryDir
  ; $R9 = candidate folder: the first Steam copy goes to $SteamDir, NeoEE's to $NeoDir, any other to $GogDir
  Call GameIn
  ${If} $R9 == ""
    Return
  ${EndIf}
  Call Edition
  ${If} $R4 == "NeoEE"
    ${If} $NeoDir == ""
      StrCpy $NeoDir $R9
    ${EndIf}
  ${ElseIf} $R4 == "${EEP_EDITION_STEAM}"
    ${If} $SteamDir == ""
      StrCpy $SteamDir $R9
    ${EndIf}
  ${ElseIf} $GogDir == ""
    StrCpy $GogDir $R9
  ${EndIf}
FunctionEnd

Function FindGOG
  ; every GOG game entry: the one whose name has "Empire Earth" (not Empire Earth II / III)
  StrCpy $0 0
  ${Do}
    EnumRegKey $1 HKLM "SOFTWARE\GOG.com\Games" $0
    ${If} $1 == ""
      ${Break}
    ${EndIf}
    ReadRegStr $2 HKLM "SOFTWARE\GOG.com\Games\$1" "gameName"
    ${StrStr} $3 $2 "Empire Earth"
    ${If} $3 != ""
      ReadRegStr $R9 HKLM "SOFTWARE\GOG.com\Games\$1" "path"
      Call TryDir
    ${EndIf}
    IntOp $0 $0 + 1
  ${Loop}
FunctionEnd

!macro OwnCopy SUFFIX
  ReadRegStr $R9 HKLM "${UNKEY}${SUFFIX}" "InstallLocation"
  Call TryDir
  ReadRegDWORD $0 HKLM "${UNKEY}${SUFFIX}" "NoHD"
  ${If} $0 == 1
    StrCpy $HD 0
  ${EndIf}
!macroend

Function FindOwn
  ; the copies ${EEP_NAME} is installed in come first: an update goes where it was before
  !insertmacro OwnCopy "${EEP_EDITION_STEAM}"
  !insertmacro OwnCopy ""
  !insertmacro OwnCopy "NeoEE"
FunctionEnd

Function FindSteam
  ; Empire Earth Gold Edition on Steam (app 254760): the game and The Art of Conquest are in its subfolders
  ReadRegStr $R9 HKLM "SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\Steam App 254760" "InstallLocation"
  Call TryDir
  ReadRegStr $R9 HKLM "SOFTWARE\Valve\Steam" "InstallPath"
  ${If} $R9 != ""
    StrCpy $R7 $R9
    StrCpy $R9 "$R7\steamapps\common\Empire Earth Gold Edition"
    Call TryDir
    ; Steam's other library folders: lines like   "path"   "D:\\SteamLibrary". Reading stops at the game, or after
    ; more libraries ($6) or lines ($7) than any PC has: a broken list must not keep Setup busy for minutes.
    StrCpy $6 0
    StrCpy $7 0
    ClearErrors
    StrCpy $R3 0
    FileOpen $0 "$R7\steamapps\libraryfolders.vdf" r
    ${IfNot} ${Errors}
      ${Do}
        ${If} $SteamDir != ""
        ${OrIf} $6 >= 64
        ${OrIf} $7 >= 20000
          ${Break}
        ${EndIf}
        IntOp $7 $7 + 1
        ClearErrors
        FileRead $0 $1
        ${If} ${Errors}
          ${Break}
        ${EndIf}
        ${Do}                                   ; without the tabs before it
          StrCpy $2 $1 1
          ${If} $2 != "$\t"
          ${AndIf} $2 != " "
            ${Break}
          ${EndIf}
          StrCpy $1 $1 "" 1
        ${Loop}
        StrCpy $2 $1 6
        ${If} $2 == '"path"'
          IntOp $6 $6 + 1
          ; the file is UTF-8 and FileRead takes it for the PC's own code page: read the same line again
          FileSeek $0 0 CUR $4
          FileSeek $0 $R3 SET
          IntOp $4 $4 - $R3
          IntOp $5 $4 + 1
          System::Alloc $5                      ; filled with zeros: the text ends at the last one
          Pop $5
          System::Call 'kernel32::ReadFile(p r0, p r5, i r4, *i .r3, p 0)'
          System::Call 'kernel32::MultiByteToWideChar(i 65001, i 0, p r5, i -1, w .r1, i ${NSIS_MAX_STRLEN})'
          System::Free $5
          ${WordFind} $1 '"' "+4" $2
          ${WordReplace} $2 "\\" "\" "+" $R9
          StrCpy $R9 "$R9\steamapps\common\Empire Earth Gold Edition"
          Call TryDir
        ${EndIf}
        FileSeek $0 0 CUR $R3                   ; where the next line starts
      ${Loop}
      FileClose $0
    ${EndIf}
  ${EndIf}
FunctionEnd

Function FindNeoEE
  ; NeoEE's Setup (the Empire Earth Community setup, Inno Setup) lists itself under Uninstall as "NeoEE";
  ; the game is in its "Empire Earth" subfolder
  StrCpy $0 0
  ${Do}
    EnumRegKey $1 HKLM "SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall" $0
    ${If} $1 == ""
      ${Break}
    ${EndIf}
    ReadRegStr $2 HKLM "SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\$1" "DisplayName"
    ${StrStr} $3 $2 "NeoEE"
    ${If} $3 != ""
      ReadRegStr $4 HKLM "SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\$1" "InstallLocation"
      ${If} $4 != ""
        StrCpy $R9 "$4\Empire Earth"
        Call TryDir
        StrCpy $R9 "$4"
        Call TryDir
      ${EndIf}
    ${EndIf}
    IntOp $0 $0 + 1
  ${Loop}
FunctionEnd

Function .onInit
  StrCpy $HD 1
  StrCpy $Dgv 0
  StrCpy $Warn ""
  StrCpy $SteamDir ""
  StrCpy $GogDir ""
  StrCpy $NeoDir ""
  StrCpy $OtherDir ""
  StrCpy $RunDir ""
  StrCpy $R9 "$EXEDIR"
  Call TryDir
  ${GetParent} "$EXEDIR" $R9
  Call TryDir
  Call FindOwn
  SetRegView 64
  Call FindSteam
  SetRegView 32
  Call FindSteam
  StrCpy $R9 "$PROGRAMFILES32\Steam\steamapps\common\Empire Earth Gold Edition"
  Call TryDir
  Call FindGOG
  Call FindNeoEE
  SetRegView 64
  Call FindGOG
  Call FindNeoEE
  SetRegView 32
  ReadRegStr $R9 HKLM "SOFTWARE\Sierra OnLine\Setup\EMPIREEARTH" "Directory"
  Call TryDir
  ReadRegStr $R9 HKLM "SOFTWARE\Sierra OnLine\Setup\EMPIREEARTH" "Path"
  Call TryDir
  SetRegView default
  StrCpy $R9 "C:\GOG Games\Empire Earth"
  Call TryDir
  StrCpy $R9 "$PROGRAMFILES32\GOG Galaxy\Games\Empire Earth"
  Call TryDir
  StrCpy $R9 "$PROGRAMFILES32\GOG.com\Empire Earth"
  Call TryDir
  StrCpy $R9 "$PROGRAMFILES32\Sierra\Empire Earth"
  Call TryDir
  StrCpy $R9 "D:\GOG Games\Empire Earth"
  Call TryDir
  StrCpy $R9 "C:\GOG Games\Empire Earth Gold"
  Call TryDir
  StrCpy $R9 "C:\GOG Games\Empire Earth Gold Edition"    ; 3.9.5: GOG's own folder name
  Call TryDir
  StrCpy $R9 "D:\GOG Games\Empire Earth Gold Edition"
  Call TryDir
  StrCpy $R9 "$PROGRAMFILES32\GOG Galaxy\Games\Empire Earth Gold Edition"
  Call TryDir
  StrCpy $R9 "D:\GOG Games\Empire Earth Gold"
  Call TryDir
  StrCpy $R9 "$PROGRAMFILES32\GOG Galaxy\Games\Empire Earth Gold"
  Call TryDir
  StrCpy $R9 "$PROGRAMFILES32\Neo Empire Earth\Empire Earth"
  Call TryDir
  StrCpy $R9 "$PROGRAMFILES64\Neo Empire Earth\Empire Earth"
  Call TryDir
  StrCpy $R9 "C:\Neo Empire Earth\Empire Earth"
  Call TryDir
  StrCpy $R9 "D:\Neo Empire Earth\Empire Earth"
  Call TryDir
  StrCpy $AocSteam ""
  StrCpy $AocGog ""
  StrCpy $AocNeo ""
  Call FindAocs
  StrCpy $UseAoc 0
  ${If} "$AocSteam$AocGog$AocNeo" != ""
    StrCpy $UseAoc 1
  ${EndIf}
  StrCpy $UseSteam 0
  StrCpy $UseGog 0
  StrCpy $UseNeo 0
  ${If} $SteamDir != ""
    StrCpy $UseSteam 1
  ${EndIf}
  ${If} $GogDir != ""
    StrCpy $UseGog 1
  ${EndIf}
  ${If} $NeoDir != ""
    StrCpy $UseNeo 1
  ${EndIf}

  ; the monitor's own size picks the screen size
  System::Call "user32::GetSystemMetrics(i 0) i .r0"
  System::Call "user32::GetSystemMetrics(i 1) i .r1"
  StrCpy $MonW $0
  StrCpy $MonH $1
  StrCpy $Screen "2560x1440"
  ${If} $MonW == 1920
  ${AndIf} $MonH == 1080
    StrCpy $Screen "1920x1080"
  ${ElseIf} $MonW == 3440
  ${AndIf} $MonH == 1440
    StrCpy $Screen "3440x1440"
  ${ElseIf} $MonW == 3840
  ${AndIf} $MonH == 2160
    StrCpy $Screen "3840x2160"
  ${EndIf}
  StrCpy $Hud "100"
  ; the options page starts with the sizes of the first copy that has ${EEP_NAME}
  StrCpy $R9 $NeoDir
  Call ReadSaved
  StrCpy $R9 $GogDir
  Call ReadSaved
  StrCpy $R9 $SteamDir
  Call ReadSaved
  StrCpy $HudWas $Hud
  StrCpy $ScreenWas $Screen
  StrCpy $HDWas $HD
  Call OneWas

  ; /CHECK: only look for ${EEP_FOREIGN_NAME} in the folders found; /S: look before anything is written.
  ; Exit codes: 0 done, 2 ${EEP_FOREIGN_NAME} found (nothing changed), 3 no game found, 4 stopped half-way,
  ; 5 an antivirus took a program of ${EEP_NAME} (before anything was changed, or afterwards: the log says which)
  ${GetParameters} $0
  ClearErrors
  ${GetOptions} $0 "/CHECK" $1
  ${If} ${Errors}
    ${IfNot} ${Silent}
      Return
    ${EndIf}
    StrCpy $1 "no"
  ${Else}
    StrCpy $1 "yes"
  ${EndIf}
  Call FindForeign
  ${If} $Foreign != ""
    StrCpy $2 "${EEP_FOREIGN_NAME} is installed in $Foreign ($ForeignSign). Uninstall it first (or, if you have, delete what is left of it: ${EEP_FOREIGN_TOOLS}), then run Setup again. Nothing was changed."
    Call WriteLog
    SetErrorLevel 2
    Quit
  ${EndIf}
  ${If} "$SteamDir$GogDir$NeoDir" == ""
    StrCpy $2 "Empire Earth was not found on this PC. Nothing was changed."
    Call WriteLog
    SetErrorLevel 3
    Quit
  ${EndIf}
  ${If} $1 == "yes"
    StrCpy $2 "Ready to install: no ${EEP_FOREIGN_NAME} in the folders found: $SteamDir | $GogDir | $NeoDir | $AocSteam | $AocGog | $AocNeo"
    Call WriteLog
    SetErrorLevel 0
    Quit
  ${EndIf}
FunctionEnd

Function WriteLog
  ; $2 = the line for "%TEMP%\${EEP_FILE_NAME} Setup.log" (a silent run has no window to say it in)
  FileOpen $3 "$TEMP\${EEP_FILE_NAME} Setup.log" w
  FileWriteUTF16LE /BOM $3 "$2$\r$\n"
  FileClose $3
FunctionEnd

!macro CheckForeign USE DIR
  ${If} ${USE} == 1
  ${AndIf} ${DIR} != ""
    ${If} ${FileExists} "${DIR}\${EEP_FOREIGN_BACKUP}\*.*"
      StrCpy $Foreign "${DIR}"
      StrCpy $ForeignSign "${EEP_FOREIGN_BACKUP}"
    ${ElseIf} ${FileExists} "${DIR}\${EEP_FOREIGN_DLL}"
      StrCpy $Foreign "${DIR}"
      StrCpy $ForeignSign "${EEP_FOREIGN_DLL}"
    ${ElseIf} ${FileExists} "${DIR}\${EEP_FOREIGN_TOOLS}\*.*"
      StrCpy $Foreign "${DIR}"
      StrCpy $ForeignSign "${EEP_FOREIGN_TOOLS}"
    ${EndIf}
  ${EndIf}
!macroend

Function FindForeign
  ; ${EEP_FOREIGN_NAME} (the project ${EEP_NAME} comes from) keeps the player's original files in its own backup
  ; folder: installing over it would back up its files as if they were the game's. Every chosen folder is
  ; looked at before the first one is changed.
  StrCpy $Foreign ""
  !insertmacro CheckForeign $UseSteam $SteamDir
  !insertmacro CheckForeign $UseGog $GogDir
  !insertmacro CheckForeign $UseNeo $NeoDir
  !insertmacro CheckForeign 1 $OtherDir
  !insertmacro CheckForeign $UseAoc $AocSteam
  !insertmacro CheckForeign $UseAoc $AocGog
  !insertmacro CheckForeign $UseAoc $AocNeo
FunctionEnd

Function FindAoc
  ; 3.9: $R9 = an Empire Earth folder; The Art of Conquest sits next to it (GOG Gold and NeoEE:
  ; "Empire Earth - The Art of Conquest", the Gold CD: "The Art of Conquest")
  ${If} $R9 == ""
    Return
  ${EndIf}
  ${GetParent} "$R9" $R8
  StrCpy $R7 ""
  IfFileExists "$R8\Empire Earth - The Art of Conquest\EE-AOC.exe" 0 +2
    StrCpy $R7 "$R8\Empire Earth - The Art of Conquest"
  IfFileExists "$R8\The Art of Conquest\EE-AOC.exe" 0 +2
    StrCpy $R7 "$R8\The Art of Conquest"
  ${If} $R7 == ""
    Return
  ${EndIf}
  StrCpy $R9 $R7
  Call SetAoc
FunctionEnd

Function SetAoc
  ; $R9 = a folder of The Art of Conquest
  Call Edition
  ${If} $R4 == "NeoEE"
    StrCpy $AocNeo $R9
  ${ElseIf} $R4 == "${EEP_EDITION_STEAM}"
    StrCpy $AocSteam $R9
  ${Else}
    StrCpy $AocGog $R9
  ${EndIf}
FunctionEnd

Function FindAocs
  StrCpy $R9 $SteamDir
  Call FindAoc
  StrCpy $R9 $GogDir
  Call FindAoc
  StrCpy $R9 $NeoDir
  Call FindAoc
FunctionEnd

Function AocLabel
  ; the text of the Art of Conquest line, into $R6
  StrCpy $R6 ""
  ${If} $AocSteam != ""
    StrCpy $R6 "$R6, ${EEP_EDITION_STEAM}"
  ${EndIf}
  ${If} $AocGog != ""
    StrCpy $R6 "$R6, ${EEP_EDITION_GOG}"
  ${EndIf}
  ${If} $AocNeo != ""
    StrCpy $R6 "$R6, NeoEE"
  ${EndIf}
  ${If} $R6 == ""
    StrCpy $R6 "The Art of Conquest: not found next to Empire Earth"
  ${Else}
    StrCpy $R6 $R6 "" 2
    StrCpy $R6 "The Art of Conquest ($R6)"
  ${EndIf}
FunctionEnd

Function ReadHud
  ; $R9 = a game folder; $R6 = its saved HUD size ("" if none)
  StrCpy $R6 ""
  ${If} ${FileExists} "$R9\${EEP_BACKUP_DIR}\hudsize.txt"
    FileOpen $0 "$R9\${EEP_BACKUP_DIR}\hudsize.txt" r
    FileRead $0 $1
    FileClose $0
    StrCpy $1 $1 3
    ${If} $1 == "100"
    ${OrIf} $1 == "115"
    ${OrIf} $1 == "130"
      StrCpy $R6 $1
    ${EndIf}
  ${EndIf}
FunctionEnd

Function ReadSaved
  ; $R9 = a game folder: its saved HUD size into $Hud, its screen size into $Screen (nothing saved: they stay)
  ${If} $R9 == ""
    Return
  ${EndIf}
  Call ReadHud
  ${If} $R6 != ""
    StrCpy $Hud $R6
  ${EndIf}
  ${If} ${FileExists} "$R9\${EEP_BACKUP_DIR}\screen.txt"
    FileOpen $0 "$R9\${EEP_BACKUP_DIR}\screen.txt" r
    FileRead $0 $1
    FileClose $0
    StrCpy $1 $1 9
    Call KnownScreen
    ; before 3.11.0 the launcher changed the game's own setting only: that one is newer
    StrCpy $R6 "Software\SSSI\Empire Earth"
    ${If} ${FileExists} "$R9\neoee.dll"
      StrCpy $R6 "Software\Neo\Empire Earth"
    ${EndIf}
    ReadRegDWORD $0 HKCU "$R6" "Game Window Width"
    ReadRegDWORD $1 HKCU "$R6" "Game Window Height"
    StrCpy $1 "$0x$1"
    Call KnownScreen
  ${EndIf}
FunctionEnd

Function KnownScreen
  ; $1 = a screen size: into $Screen when it is one of the four
  ${If} $1 == "1920x1080"
  ${OrIf} $1 == "2560x1440"
  ${OrIf} $1 == "3440x1440"
  ${OrIf} $1 == "3840x2160"
    StrCpy $Screen $1
  ${EndIf}
FunctionEnd

; ------------------------------------------------------------------ the options page
!macro CopyLine CHK DIR USE Y TEXT NONE
  ${If} ${DIR} != ""
    ${NSD_CreateCheckbox} 6u ${Y} 100% 11u "${TEXT}:  ${DIR}"
  ${Else}
    ${NSD_CreateCheckbox} 6u ${Y} 100% 11u "${TEXT}: ${NONE}"
  ${EndIf}
  Pop ${CHK}
  ${If} ${DIR} == ""
    EnableWindow ${CHK} 0
  ${ElseIf} ${USE} == 1
    ${NSD_Check} ${CHK}
  ${EndIf}
!macroend

Function NextButton
  ; the options page is the last one unless both games are there for the one game's page
  Call OnePair
  GetDlgItem $0 $HWNDPARENT 1
  ${If} $OneEE == ""
    SendMessage $0 ${WM_SETTEXT} 0 "STR:&Install"
  ${Else}
    SendMessage $0 ${WM_SETTEXT} 0 "STR:&Next >"
  ${EndIf}
FunctionEnd

Function OptionsShow
  ${If} "$SteamDir$GogDir$NeoDir" == ""
    !insertmacro MUI_HEADER_TEXT "Ready to install" "Setup did not find Empire Earth by itself: click $\"Find the game...$\" and choose Empire Earth.exe."
  ${Else}
    Call OnePair
    ${If} $OneEE == ""
      !insertmacro MUI_HEADER_TEXT "Ready to install" "Setup found your Empire Earth. Click Install - everything can be changed later in the launcher."
    ${Else}
      !insertmacro MUI_HEADER_TEXT "Ready to install" "Setup found your Empire Earth. Everything can be changed later in the launcher."
    ${EndIf}
  ${EndIf}
  nsDialogs::Create 1018
  Pop $0
  ${NSD_CreateLabel} 0 0 100% 10u "Install ${EEP_NAME} into:"
  Pop $0
  !insertmacro CopyLine $ChkSteam $SteamDir $UseSteam 9u "Empire Earth (${EEP_EDITION_STEAM})" "not found"
  !insertmacro CopyLine $ChkGog $GogDir $UseGog 20u "Empire Earth (${EEP_EDITION_GOG})" "not found"
  !insertmacro CopyLine $ChkNeo $NeoDir $UseNeo 31u "NeoEE, for online play" "not installed (get it from neoee.net)"
  Call AocLabel
  ${NSD_CreateCheckbox} 6u 42u 100% 11u "$R6"
  Pop $ChkAoc
  ${If} "$AocSteam$AocGog$AocNeo" == ""
    EnableWindow $ChkAoc 0
  ${ElseIf} $UseAoc == 1
    ${NSD_Check} $ChkAoc
  ${EndIf}
  ${NSD_CreateLabel} 6u 57u 58u 10u "Another folder:"
  Pop $0
  ${NSD_CreateText} 64u 55u 58% 12u "$OtherDir"
  Pop $TxtOther
  ${NSD_CreateBrowseButton} 82% 55u 18% 13u "Find the game..."
  Pop $0
  ${NSD_OnClick} $0 BrowseOther

  ${NSD_CreateLabel} 0 71u 100% 10u "Screen size (your monitor: $MonW x $MonH)"
  Pop $0
  ${NSD_CreateRadioButton} 6u 80u 24% 11u "1920 x 1080"
  Pop $RadScr0
  ${NSD_AddStyle} $RadScr0 ${WS_GROUP}
  ${NSD_CreateRadioButton} 26% 80u 24% 11u "2560 x 1440"
  Pop $RadScr1
  ${NSD_CreateRadioButton} 50% 80u 25% 11u "3440 x 1440"
  Pop $RadScr2
  ${NSD_CreateRadioButton} 75% 80u 25% 11u "3840 x 2160"
  Pop $RadScr3
  ${If} $Screen == "1920x1080"
    ${NSD_Check} $RadScr0
  ${ElseIf} $Screen == "3440x1440"
    ${NSD_Check} $RadScr2
  ${ElseIf} $Screen == "3840x2160"
    ${NSD_Check} $RadScr3
  ${Else}
    ${NSD_Check} $RadScr1
  ${EndIf}

  ${NSD_CreateLabel} 0 94u 100% 10u "HUD and text size"
  Pop $0
  ${NSD_CreateRadioButton} 6u 103u 24% 11u "100%  normal"
  Pop $RadHud0
  ${NSD_AddStyle} $RadHud0 ${WS_GROUP}
  ${NSD_CreateRadioButton} 26% 103u 24% 11u "115%  large"
  Pop $RadHud1
  ${NSD_CreateRadioButton} 50% 103u 30% 11u "130%  extra large"
  Pop $RadHud2
  ${If} $Hud == "115"
    ${NSD_Check} $RadHud1
  ${ElseIf} $Hud == "130"
    ${NSD_Check} $RadHud2
  ${Else}
    ${NSD_Check} $RadHud0
  ${EndIf}

  ${NSD_CreateCheckbox} 0 117u 100% 11u "Ultra HD textures: AI-upscaled units, buildings, trees and terrain (recommended)"
  Pop $ChkHD
  ${NSD_AddStyle} $ChkHD ${WS_GROUP}
  ${If} $HD == 1
    ${NSD_Check} $ChkHD
  ${EndIf}
  ${NSD_CreateCheckbox} 0 128u 100% 11u "Also download dgVoodoo2 (only for the old classic renderers - not needed)"
  Pop $ChkDgv
  ${If} $Dgv == 1
    ${NSD_Check} $ChkDgv
  ${EndIf}
  Call NextButton
  nsDialogs::Show
FunctionEnd

Function BrowseOther
  ; 3.9.5: pick the game's program itself ("Empire Earth.exe", or EE-AOC.exe for The Art of Conquest) in the
  ; normal Windows file window; the old folder tree was hard to use (and showed no files)
  ${NSD_GetText} $TxtOther $1
  nsDialogs::SelectFileDialog open "$1" "Empire Earth (Empire Earth.exe, EE-AOC.exe)|Empire Earth.exe;EE-AOC.exe|Programs (*.exe)|*.exe"
  Pop $1
  ${If} $1 == "error"
  ${OrIf} $1 == ""
    Return
  ${EndIf}
  ${GetParent} "$1" $R9
  Call UseFolder
FunctionEnd

!macro CopyChosen CHK TEXT
  ${NSD_SetText} ${CHK} "${TEXT}"
  EnableWindow ${CHK} 1
  ${NSD_Check} ${CHK}
!macroend

Function UseFolder
  ; 3.5.1: a folder chosen with Browse (or typed) is checked at once: it fills and ticks the line of Steam,
  ; GOG or NeoEE; anything else says what is wrong with it
  StrCpy $R7 $R9
  Call GameIn
  ${If} $R9 == ""
    IfFileExists "$R7\EE-AOC.exe" aoc
    IfFileExists "$R7\Empire Earth - The Art of Conquest\EE-AOC.exe" aoc
    MessageBox MB_ICONEXCLAMATION "There is no $\"Empire Earth.exe$\" in$\r$\n$R7$\r$\n$\r$\nChoose the folder Empire Earth is installed in (Steam: usually ...\steamapps\common\Empire Earth Gold Edition\Empire Earth; GOG: usually C:\GOG Games\Empire Earth or ...\Empire Earth Gold)."
    Return
    aoc:
    ; The Art of Conquest has a line of its own
    StrCpy $R6 "$R7"
    IfFileExists "$R7\EE-AOC.exe" +2
      StrCpy $R6 "$R7\Empire Earth - The Art of Conquest"
    StrCpy $R9 $R6
    Call SetAoc
    Call AocLabel
    ${NSD_SetText} $ChkAoc "$R6"
    EnableWindow $ChkAoc 1
    ${NSD_Check} $ChkAoc
    StrCpy $OtherDir ""
    ${NSD_SetText} $TxtOther ""
    Return
  ${EndIf}
  Call Edition
  ${If} $R4 == "NeoEE"
    StrCpy $NeoDir $R9
    !insertmacro CopyChosen $ChkNeo "NeoEE, for online play:  $NeoDir"
  ${ElseIf} $R4 == "${EEP_EDITION_STEAM}"
    StrCpy $SteamDir $R9
    !insertmacro CopyChosen $ChkSteam "Empire Earth (${EEP_EDITION_STEAM}):  $SteamDir"
  ${Else}
    StrCpy $GogDir $R9
    !insertmacro CopyChosen $ChkGog "Empire Earth (${EEP_EDITION_GOG}):  $GogDir"
  ${EndIf}
  StrCpy $OtherDir ""
  ${NSD_SetText} $TxtOther ""
  Call FindAocs                                       ; 3.9.5: The Art of Conquest next to the chosen game
  ${If} "$AocSteam$AocGog$AocNeo" != ""
    Call AocLabel
    ${NSD_SetText} $ChkAoc "$R6"
    EnableWindow $ChkAoc 1
    ${NSD_Check} $ChkAoc
  ${EndIf}
FunctionEnd

Function OptionsLeave
  ${NSD_GetState} $RadScr0 $0
  ${If} $0 == ${BST_CHECKED}
    StrCpy $Screen "1920x1080"
  ${EndIf}
  ${NSD_GetState} $RadScr1 $0
  ${If} $0 == ${BST_CHECKED}
    StrCpy $Screen "2560x1440"
  ${EndIf}
  ${NSD_GetState} $RadScr2 $0
  ${If} $0 == ${BST_CHECKED}
    StrCpy $Screen "3440x1440"
  ${EndIf}
  ${NSD_GetState} $RadScr3 $0
  ${If} $0 == ${BST_CHECKED}
    StrCpy $Screen "3840x2160"
  ${EndIf}
  ${NSD_GetState} $RadHud0 $0
  ${If} $0 == ${BST_CHECKED}
    StrCpy $Hud "100"
  ${EndIf}
  ${NSD_GetState} $RadHud1 $0
  ${If} $0 == ${BST_CHECKED}
    StrCpy $Hud "115"
  ${EndIf}
  ${NSD_GetState} $RadHud2 $0
  ${If} $0 == ${BST_CHECKED}
    StrCpy $Hud "130"
  ${EndIf}
  ${NSD_GetState} $ChkHD $HD
  ${NSD_GetState} $ChkDgv $Dgv
  ${NSD_GetState} $ChkSteam $UseSteam
  ${NSD_GetState} $ChkGog $UseGog
  ${NSD_GetState} $ChkNeo $UseNeo
  ${NSD_GetState} $ChkAoc $UseAoc
  ${NSD_GetText} $TxtOther $OtherDir
  ${If} $OtherDir != ""
    ; a typed folder: the same check as Browse (it then shows on its own line)
    StrCpy $R9 $OtherDir
    StrCpy $R8 $R9 4 -4
    ${If} $R8 == ".exe"                               ; 3.9.5: the program's own path pasted in
      ${GetParent} "$R9" $R9
    ${EndIf}
    Call UseFolder
    ${NSD_GetText} $TxtOther $OtherDir
    ${If} $OtherDir != ""
      Abort
    ${EndIf}
    ${NSD_GetState} $ChkSteam $UseSteam
    ${NSD_GetState} $ChkGog $UseGog
    ${NSD_GetState} $ChkNeo $UseNeo
    ${NSD_GetState} $ChkAoc $UseAoc
  ${EndIf}
  ${If} $UseSteam != 1
  ${AndIf} $UseGog != 1
  ${AndIf} $UseNeo != 1
  ${AndIf} $UseAoc != 1
  ${AndIf} $OtherDir == ""
    MessageBox MB_ICONEXCLAMATION "Setup did not find Empire Earth on this PC. Click $\"Find the game...$\" and choose $\"Empire Earth.exe$\" (Steam: usually ...\steamapps\common\Empire Earth Gold Edition\Empire Earth; GOG: usually C:\GOG Games\Empire Earth Gold Edition\Empire Earth)."
    Abort
  ${EndIf}
  Call FindForeign
  ${If} $Foreign != ""
    MessageBox MB_ICONEXCLAMATION "${EEP_FOREIGN_NAME} is installed in$\r$\n$Foreign$\r$\n$\r$\nIt left $\"$ForeignSign$\" there. Uninstall it first (Windows Settings > Apps, or the $\"Uninstall$\" file in the folder it was installed from), then run this Setup again. If you have uninstalled it already and only $\"${EEP_FOREIGN_TOOLS}$\" is left, delete that folder. Nothing was changed."
    Abort
  ${EndIf}
FunctionEnd

!macro Tool FILE
  CopyFiles /SILENT "${FILE}" "$INSTDIR\${EEP_TOOLS_DIR}"
!macroend

; ------------------------------------------------------------------ the one game (3.13.0, #104)
Function OneWas
  ; an earlier one game is renewed; /ONEGAME=<folder> makes one in a silent run too
  StrCpy $UseOne 0
  StrCpy $OneDir "C:\Games\${EEP_FILE_NAME} One Game"
  ReadRegStr $0 HKLM "${UNKEY}OneGame" "InstallLocation"
  ${If} $0 != ""
    StrCpy $OneDir $0
    StrCpy $UseOne 1
  ${EndIf}
  ${GetParameters} $0
  ClearErrors
  ${GetOptions} $0 "/ONEGAME=" $1
  ${IfNot} ${Errors}
    StrCpy $OneDir $1
    StrCpy $UseOne 1
  ${EndIf}
FunctionEnd

Function OnePair
  ; both games of one edition, Steam's first
  StrCpy $OneEE ""
  StrCpy $OneAoc ""
  ${If} $SteamDir != ""
  ${AndIf} $AocSteam != ""
    StrCpy $OneEE $SteamDir
    StrCpy $OneAoc $AocSteam
  ${ElseIf} $GogDir != ""
  ${AndIf} $AocGog != ""
    StrCpy $OneEE $GogDir
    StrCpy $OneAoc $AocGog
  ${EndIf}
FunctionEnd

Function OneSize
  ; about how many MB it takes: The Art of Conquest, Empire Earth's data and its campaigns once more
  ${GetSize} "$OneAoc" "/S=0M" $OneMB $1 $2
  ${GetSize} "$OneEE\Data" "/S=0M" $0 $1 $2
  IntOp $OneMB $OneMB + $0
  ${GetSize} "$OneEE\Data\Campaigns" "/S=0M" $0 $1 $2
  IntOp $OneMB $OneMB + $0
  IntOp $OneMB $OneMB + 100
FunctionEnd

Function OneShow
  Call OnePair
  ${If} $OneEE == ""
    Abort                                             ; not both games: no page
  ${EndIf}
  Call OneSize
  !insertmacro MUI_HEADER_TEXT "The one game (optional)" "All eight campaigns in one game."
  nsDialogs::Create 1018
  Pop $0
  ${NSD_CreateLabel} 0 0 100% 30u "Setup can also make one game that has all eight campaigns: The Art of Conquest with Empire Earth's four. Both are copied from your own games into a new folder. Your two games stay as they are."
  Pop $0
  ${NSD_CreateCheckbox} 0 38u 100% 11u "Make the one game  (it needs about $OneMB MB of free disk space)"
  Pop $ChkOne
  ${If} $UseOne == 1
    ${NSD_Check} $ChkOne
  ${EndIf}
  ${NSD_CreateLabel} 0 58u 26u 10u "Folder:"
  Pop $0
  ${NSD_CreateText} 30u 56u 68% 12u "$OneDir"
  Pop $TxtOne
  ${NSD_CreateBrowseButton} 82% 55u 18% 13u "Browse..."
  Pop $0
  ${NSD_OnClick} $0 BrowseOne
  ${NSD_CreateLabel} 0 78u 100% 40u "To play it, choose $\"The one game$\" at the top of the launcher, then Play Campaign and Custom Campaign.$\r$\n$\r$\nThe folder must be new or empty. Removing the one game later keeps your saved games."
  Pop $0
  nsDialogs::Show
FunctionEnd

Function BrowseOne
  nsDialogs::SelectFolderDialog "A new or empty folder for the one game" "$OneDir"
  Pop $0
  ${If} $0 != "error"
    ${NSD_SetText} $TxtOne $0
  ${EndIf}
FunctionEnd

Function OneLeave
  ${NSD_GetState} $ChkOne $UseOne
  ${NSD_GetText} $TxtOne $OneDir
  ${If} $UseOne != 1
    Return
  ${EndIf}
  ; the same check the installation makes, before anything is written
  SetOutPath "$PLUGINSDIR\one"
  File "${PKG}\${EEP_FILE_PREFIX}onegame.ps1"
  File "${PKG}\${EEP_FILE_PREFIX}uninstall.ps1"
  SetOutPath "$TEMP"
  nsExec::ExecToStack '${POWERSHELL} "$PLUGINSDIR\one\${EEP_FILE_PREFIX}onegame.ps1" -GameDir "$OneDir" -EmpireEarth "$OneEE" -Conquest "$OneAoc" -CheckOnly'
  Pop $0
  Pop $1
  ${If} $0 != 0
    MessageBox MB_ICONEXCLAMATION "The one game cannot be made there:$\r$\n$\r$\n$1"
    Abort
  ${EndIf}
FunctionEnd

Function PlanOneGame
  StrCpy $UnKey "${UNKEY}OneGame"
  StrCpy $UnName "${EEP_TITLE} - the one game"
  ; the script checks the folder first and then puts these there, so that a copy that stops half-way can be removed.
  ; The entry in Apps goes again when the folder is refused (DoneOneGame)
  CreateDirectory "$PLUGINSDIR\tools"
  CopyFiles /SILENT "$PLUGINSDIR\pkg\${EEP_FILE_PREFIX}onegame.ps1" "$PLUGINSDIR\tools"
  CopyFiles /SILENT "$PLUGINSDIR\pkg\${EEP_FILE_PREFIX}uninstall.ps1" "$PLUGINSDIR\tools"
  CopyFiles /SILENT "$PLUGINSDIR\pkg\README.txt" "$PLUGINSDIR\tools"
  WriteUninstaller "$PLUGINSDIR\tools\Uninstall ${EEP_FILE_NAME}.exe"
  StrCpy $New 0
  ReadRegStr $0 HKLM "$UnKey" "InstallLocation"         ; there is one: its entry stays until the new one is done
  ${If} $0 == ""
    StrCpy $New 1
    Call AddEntry
    WriteRegDWORD HKLM "$UnKey" "EstimatedSize" 620000
  ${EndIf}
  StrCpy $1 "onegame|GameDir=$INSTDIR|EmpireEarth=$OneEE|Conquest=$OneAoc|Tools=$PLUGINSDIR\tools"
  Call AddJob
FunctionEnd

Function DoneOneGame
  ${If} $0 != 0
    DetailPrint "The one game is not finished (error $0): the list above says why."
    ${If} $0 == 9
      StrCpy $Reached 1
    ${EndIf}
    IntOp $Failed $Failed + 1
    ; refused: the script put nothing there. The uninstaller alone says little: the folder can be that of a game with ${EEP_NAME}
    ${If} $New == 1
    ${AndIfNot} ${FileExists} "$INSTDIR\${EEP_TOOLS_DIR}\${EEP_FILE_PREFIX}onegame.ps1"
      DeleteRegKey HKLM "$UnKey"
    ${EndIf}
    Return
  ${EndIf}
  Call AddEntry                                        ; this version's
  WriteRegDWORD HKLM "$UnKey" "EstimatedSize" 620000
  Call Installed
FunctionEnd

; ------------------------------------------------------------------ 3.13.2: what an antivirus took
!define LOST_WHY "An antivirus has probably taken it. It is then listed in Windows Security > Virus & threat protection > Protection history."
!define LOST_DO "Do not turn the antivirus off. Look for a newer ${EEP_NAME} on github.com/norto22/ee-plus, or report it there with the name the antivirus gives."

; In each message the list comes last: with many folders it is cut off at 1024 letters, and the advice must not be.
; By Setup itself: a hidden PowerShell for each of these checks made Microsoft Defender take Setup for a trojan (3.13.2)
!macro CheckOne FILE
  ClearErrors
  FileOpen $0 "$R9\${FILE}" r
  ${If} ${Errors}
    StrCpy $Lost "$Lost$R9\${FILE}$\r$\n"
  ${Else}
    FileSeek $0 0 END $1
    FileClose $0
    ${If} $1 == 0
      StrCpy $Lost "$Lost$R9\${FILE}$\r$\n"
    ${EndIf}
  ${EndIf}
!macroend

Function CheckPrograms
  ; $R9 = the folder; $Lost = the programs that are missing there, or that an antivirus does not let anyone read. Whether
  ; they are this version's, the install scripts have looked at by then (Get-Lost in ${EEP_FILE_PREFIX}uninstall.ps1)
  StrCpy $Lost ""
  !insertmacro CheckOne "${EEP_LAUNCHER_EXE}"
  !insertmacro CheckOne "${EEP_DLL}"
  ${IfNot} ${FileExists} "$R9\EE-AOC.exe"                ; The Art of Conquest gets no spare copy
    !insertmacro CheckOne "${EEP_DIR}\repair\${EEP_DLL}"
  ${EndIf}
FunctionEnd

; 3.13.2: one PowerShell does every folder (${EEP_FILE_PREFIX}all.ps1). Setup first prepares each one and writes down what is to be
; done there (Plan...), then runs that, then looks at each one's exit code (Done...).
Function AddJob
  ; $1 = the script and its parameters, $Tag = the folder's name in the list
  FileOpen $R7 "$PLUGINSDIR\jobs.txt" a
  FileSeek $R7 0 END
  FileWriteUTF16LE /BOM $R7 "$Tag|"
  FileWriteUTF16LE $R7 "$1$\r$\n"
  FileClose $R7
  WriteINIStr "$PLUGINSDIR\plan.ini" "$Tag" "New" "$New"
  WriteINIStr "$PLUGINSDIR\plan.ini" "$Tag" "Key" "$UnKey"
  WriteINIStr "$PLUGINSDIR\plan.ini" "$Tag" "Name" "$UnName"
FunctionEnd

Function RunJobs
  ; $R9 = "" for all of them, or "-Only <name>"
  nsExec::ExecToLog '${POWERSHELL} "$PLUGINSDIR\pkg\${EEP_FILE_PREFIX}all.ps1" -Jobs "$PLUGINSDIR\jobs.txt" $R9'
  Pop $0
FunctionEnd

Function JobCode
  ; $0 = how the folder $Tag went; 1 when PowerShell did not come to it
  ReadINIStr $UnKey "$PLUGINSDIR\plan.ini" "$Tag" "Key"
  ReadINIStr $UnName "$PLUGINSDIR\plan.ini" "$Tag" "Name"
  ReadINIStr $New "$PLUGINSDIR\plan.ini" "$Tag" "New"
  ${If} $UnKey == ""                                   ; not readable: then no key is deleted
    StrCpy $New 0
  ${EndIf}
  ${Do}
    ClearErrors
    ReadINIStr $0 "$PLUGINSDIR\jobs.txt.ini" "codes" "$Tag"
    ${If} ${Errors}
      StrCpy $0 1
    ${EndIf}
    Call AskAgain
    ${If} $R5 != "yes"
      ${Break}
    ${EndIf}
    StrCpy $R9 "-Only $Tag"
    Call RunJobs
  ${Loop}
  ${If} $0 == 8
  ${OrIf} $0 == 9
    StrCpy $Taken $INSTDIR
  ${EndIf}
FunctionEnd

!macro Plan USE DIR HOW TAG
  ${If} ${USE} == 1
  ${AndIf} "${DIR}" != ""
    StrCpy $INSTDIR "${DIR}"
    StrCpy $Tag "${TAG}"
    Call Plan${HOW}
  ${EndIf}
!macroend

; $Copied names the folders this version's programs were copied to: one that was left alone (the game was running) still has
; the programs from before, and no antivirus took those
!macro Done USE DIR HOW TAG
  ${If} ${USE} == 1
  ${AndIf} "${DIR}" != ""
    StrCpy $INSTDIR "${DIR}"
    StrCpy $Tag "${TAG}"
    StrCpy $Reached 0
    Call JobCode
    Call Done${HOW}
    ${If} $Reached == 1
      StrCpy $Copied "$Copied[${TAG}]"
    ${EndIf}
  ${EndIf}
!macroend

!macro EveryFolder WHAT
  !insertmacro ${WHAT} $UseSteam $SteamDir Game "Steam"
  !insertmacro ${WHAT} $UseGog $GogDir Game "GOG"
  !insertmacro ${WHAT} $UseNeo $NeoDir Game "NeoEE"
  !insertmacro ${WHAT} 1 $OtherDir Game "other"
  !insertmacro ${WHAT} $UseAoc $AocSteam Aoc "AoCSteam"
  !insertmacro ${WHAT} $UseAoc $AocGog Aoc "AoCGOG"
  !insertmacro ${WHAT} $UseAoc $AocNeo Aoc "AoCNeoEE"
  ${If} $OneEE != ""
    !insertmacro ${WHAT} $UseOne $OneDir OneGame "one"
  ${EndIf}
!macroend

!macro LookAgain DIR TAG
  ${StrStr} $0 "$Copied" "[${TAG}]"
  ${If} $0 != ""
    StrCpy $R9 "${DIR}"
    Call CheckPrograms
    !insertmacro CheckOne "${EEP_TOOLS_DIR}\Uninstall ${EEP_FILE_NAME}.exe"
    StrCpy $LostAll "$LostAll$Lost"
  ${EndIf}
!macroend

Function LookEverywhere
  ; the unpacked programs, which can go while the scripts run, and those in every folder they were copied to: an antivirus
  ; can also take one a while after that
  StrCpy $R9 "$PLUGINSDIR\pkg\files"
  Call CheckPrograms
  StrCpy $LostAll $Lost
  !insertmacro LookAgain $SteamDir "Steam"
  !insertmacro LookAgain $GogDir "GOG"
  !insertmacro LookAgain $NeoDir "NeoEE"
  !insertmacro LookAgain $OtherDir "other"
  !insertmacro LookAgain $AocSteam "AoCSteam"
  !insertmacro LookAgain $AocGog "AoCGOG"
  !insertmacro LookAgain $AocNeo "AoCNeoEE"
  !insertmacro LookAgain $OneDir "one"
  ${If} $LostAll == ""
  ${AndIf} $Taken != ""
    StrCpy $LostAll "a file of ${EEP_NAME} for $Taken$\r$\n"
  ${EndIf}
FunctionEnd

; ------------------------------------------------------------------ install
Section "Install"
  SetDetailsPrint both
  DetailPrint "Unpacking ${EEP_TITLE} ${VERSION}..."
  SetDetailsPrint listonly
  SetOutPath "$PLUGINSDIR\pkg"
  File /r "${PKG}\*.*"
  SetDetailsPrint both
  StrCpy $Done 0
  StrCpy $Failed 0
  DetailPrint "Checking ${EEP_NAME}'s programs..."
  StrCpy $R9 "$PLUGINSDIR\pkg\files"
  Call CheckPrograms
  ${If} $Lost != ""
    DetailPrint "Missing: $Lost"
    StrCpy $2 "Nothing was changed: a program of ${EEP_NAME} went missing while Setup unpacked it. ${LOST_WHY} ${LOST_DO} Missing: $Lost"
    Call WriteLog
    MessageBox MB_ICONSTOP "${EEP_TITLE} was not installed, and nothing in your games was changed.$\r$\n$\r$\n${LOST_WHY}$\r$\n$\r$\n${LOST_DO}$\r$\n$\r$\nThis went missing while Setup unpacked it:$\r$\n$Lost" /SD IDOK
    SetErrorLevel 5
    ${If} ${Silent}
      Quit
    ${EndIf}
    Abort
  ${EndIf}
  StrCpy $Copied ""
  StrCpy $Taken ""
  Call OnePair
  !insertmacro EveryFolder Plan
  SetOutPath "$TEMP"
  StrCpy $R9 ""
  Call RunJobs
  !insertmacro EveryFolder Done
  DetailPrint "Checking ${EEP_NAME}'s programs once more..."
  Call LookEverywhere
  ${If} $LostAll != ""
    DetailPrint "Missing: $LostAll"
    StrCpy $2 "${EEP_TITLE} is not completely installed. ${LOST_WHY} ${LOST_DO} Missing: $LostAll"
    Call WriteLog
    MessageBox MB_ICONSTOP "${EEP_TITLE} is not completely installed.$\r$\n$\r$\n${LOST_WHY}$\r$\n$\r$\n${LOST_DO}$\r$\n$\r$\nYour own files are safe. To take out the rest, use Windows Settings > Apps.$\r$\n$\r$\nMissing:$\r$\n$LostAll" /SD IDOK
    SetErrorLevel 5
    ${If} ${Silent}
      Quit
    ${EndIf}
    Abort
  ${EndIf}
  ${If} $Failed > 0
    MessageBox MB_ICONSTOP "The installation did not finish in $Failed folder(s). The list says where it stopped.$\r$\nYour own files are safe: run Setup again to continue, or remove ${EEP_NAME} in Windows Settings > Apps." /SD IDOK
    StrCpy $2 "The installation did not finish in $Failed folder(s)."
    Call WriteLog
    SetErrorLevel 4
    ${If} ${Silent}
      Quit
    ${EndIf}
    Abort
  ${EndIf}
  DetailPrint "Done: ${EEP_TITLE} installed ($Done of the game's folders)."
  StrCpy $2 "Installed ($Done of the game's folders).$Warn"
  Call WriteLog
  ; 3.9.9: one shortcut and one launcher for every copy: pick the game at the top of the launcher
  StrCpy $FinText "Start the game with the $\"${EEP_SHORTCUT}$\" shortcut on the desktop. At the top of the launcher, pick the game to play:"
  ${If} $UseSteam == 1
    StrCpy $FinText "$FinText$\r$\n  - Empire Earth (${EEP_EDITION_STEAM})"
  ${EndIf}
  ${If} $UseGog == 1
    StrCpy $FinText "$FinText$\r$\n  - Empire Earth (${EEP_EDITION_GOG})"
  ${EndIf}
  ${If} $UseNeo == 1
    StrCpy $FinText "$FinText$\r$\n  - Empire Earth (NeoEE): online play"
  ${EndIf}
  ${If} $OtherDir != ""
    StrCpy $FinText "$FinText$\r$\n  - Empire Earth in $OtherDir"
  ${EndIf}
  ${If} $UseAoc == 1
    StrCpy $FinText "$FinText$\r$\n  - The Art of Conquest"
  ${EndIf}
  ${If} $UseOne == 1
  ${AndIf} $OneEE != ""
    StrCpy $FinText "$FinText$\r$\n  - The one game: all eight campaigns"
  ${EndIf}
  StrCpy $FinText "$FinText$\r$\n$\r$\nIn a game, F12 opens the ${EEP_NAME} settings.$Warn"
SectionEnd

Function AskAgain
  ; $0 = the script's exit code; asks when the game or the launcher was running. $R5 = "yes": try once more
  StrCpy $R5 "no"
  ${If} $0 == 5
    MessageBox MB_ICONEXCLAMATION|MB_RETRYCANCEL "Empire Earth or the ${EEP_NAME} launcher is still running in$\r$\n$INSTDIR$\r$\n$\r$\nClose it, then click Retry." /SD IDCANCEL IDCANCEL +2
      StrCpy $R5 "yes"
  ${EndIf}
FunctionEnd

Function AppsKey
  ; $INSTDIR's entry in Windows Settings > Apps: $UnKey and $UnName. $R2 = "" or "AoC", $R1 = the name before the edition.
  StrCpy $R9 $INSTDIR
  Call Edition
  StrCpy $UnKey "${UNKEY}$R2$R4"
  StrCpy $UnName "$R1"
  ${If} $R2 == "AoC"
    StrCpy $UnName "$R1 (The Art of Conquest)"
    ${If} $R4 != ""
      StrCpy $UnName "$R1 (The Art of Conquest, $R4)"
    ${EndIf}
  ${ElseIf} $R4 != ""
    StrCpy $UnName "$R1 ($R4)"
  ${EndIf}
  ; before 3.11.0 Steam's copy had the entry that is GOG's now: the copy it points at takes it along
  ${If} $R4 == "${EEP_EDITION_STEAM}"
    ReadRegStr $0 HKLM "${UNKEY}$R2" "InstallLocation"
    ${If} $0 == $INSTDIR
      ReadRegDWORD $0 HKLM "${UNKEY}$R2" "NoHD"
      ${If} $0 == 1
        WriteRegDWORD HKLM "$UnKey" "NoHD" 1
      ${EndIf}
      WriteRegStr HKLM "$UnKey" "InstallLocation" "$INSTDIR"
      DeleteRegKey HKLM "${UNKEY}$R2"
    ${EndIf}
  ${EndIf}
FunctionEnd

Function AddApp
  ; the uninstaller and the entry in Windows Settings > Apps
  WriteUninstaller "$INSTDIR\${EEP_TOOLS_DIR}\Uninstall ${EEP_FILE_NAME}.exe"
  Call AddEntry
FunctionEnd

Function AddEntry
  WriteRegStr HKLM "$UnKey" "DisplayName" "$UnName"
  WriteRegStr HKLM "$UnKey" "DisplayVersion" "${VERSION}"
  WriteRegStr HKLM "$UnKey" "Publisher" "${EEP_TITLE} mod"
  WriteRegStr HKLM "$UnKey" "InstallLocation" "$INSTDIR"
  WriteRegStr HKLM "$UnKey" "DisplayIcon" "$INSTDIR\${EEP_LAUNCHER_EXE},0"
  WriteRegStr HKLM "$UnKey" "UninstallString" '"$INSTDIR\${EEP_TOOLS_DIR}\Uninstall ${EEP_FILE_NAME}.exe"'
  WriteRegStr HKLM "$UnKey" "QuietUninstallString" '"$INSTDIR\${EEP_TOOLS_DIR}\Uninstall ${EEP_FILE_NAME}.exe" /S'
  WriteRegDWORD HKLM "$UnKey" "NoModify" 1
  WriteRegDWORD HKLM "$UnKey" "NoRepair" 1
FunctionEnd

Function NotInstalled
  ; $0 = the script's exit code: say so, and take the uninstaller away again when the script changed nothing
  DetailPrint "Not finished in $INSTDIR (error $0): the list above says where it stopped."
  ${If} $0 == 9                                        ; a program was gone right after it was copied
    StrCpy $Reached 1
  ${EndIf}
  IntOp $Failed $Failed + 1
  ${If} $New == 1
    ${If} $0 == 2
    ${OrIf} $0 == 5
    ${OrIf} $0 == 6
    ${OrIf} $0 == 8
      RMDir /r "$INSTDIR\${EEP_TOOLS_DIR}"
      DeleteRegKey HKLM "$UnKey"
    ${EndIf}
  ${EndIf}
FunctionEnd

Function PlanGame
  StrCpy $R1 "${EEP_TITLE}"
  StrCpy $R2 ""
  Call AppsKey
  StrCpy $New 1
  ${If} ${FileExists} "$INSTDIR\${EEP_BACKUP_DIR}\manifest.txt"
    StrCpy $New 0
  ${EndIf}
  ; a copy that has ${EEP_NAME} keeps its own sizes and textures, unless the player changed them on the page
  StrCpy $R9 $INSTDIR
  Call ReadHud
  ReadRegDWORD $R3 HKLM "$UnKey" "NoHD"
  ${If} $New == 1
  ${OrIf} $R6 == ""
  ${OrIf} $Hud != $HudWas
    StrCpy $R6 $Hud
  ${EndIf}
  StrCpy $1 "install|GameDir=$INSTDIR|HudSize=$R6"
  ${If} $New == 1
  ${OrIf} $Screen != $ScreenWas
    StrCpy $1 "$1|Screen=$Screen"
  ${EndIf}
  ${If} $New == 1
  ${OrIf} $HD != $HDWas
    StrCpy $R3 0
    ${If} $HD != 1
      StrCpy $R3 1
    ${EndIf}
  ${EndIf}
  ${If} $R3 == 1
    StrCpy $1 "$1|NoHD"
  ${EndIf}
  ${If} $Dgv != 1
    StrCpy $1 "$1|SkipDgVoodoo"
  ${EndIf}

  ; the maintenance tools stay next to the game: HUD size, renderer switches, README, the uninstaller. They come
  ; first: an install that is broken off can be removed.
  DetailPrint "Installing into $INSTDIR..."
  CreateDirectory "$INSTDIR\${EEP_TOOLS_DIR}"
  !insertmacro Tool "$PLUGINSDIR\pkg\README.txt"
  !insertmacro Tool "$PLUGINSDIR\pkg\${EEP_FILE_PREFIX}hudsize.ps1"
  !insertmacro Tool "$PLUGINSDIR\pkg\${EEP_FILE_PREFIX}safe_renderer.ps1"
  !insertmacro Tool "$PLUGINSDIR\pkg\${EEP_FILE_PREFIX}uninstall.ps1"
  !insertmacro Tool "$PLUGINSDIR\pkg\dgVoodoo.${EEP_ID}.conf"
  !insertmacro Tool "$PLUGINSDIR\pkg\Change HUD size.bat"
  !insertmacro Tool "$PLUGINSDIR\pkg\Use ${EEP_FILE_NAME} Renderer.bat"
  !insertmacro Tool "$PLUGINSDIR\pkg\${EEP_FILE_NAME} Renderer - classic mode (dgVoodoo).bat"
  !insertmacro Tool "$PLUGINSDIR\pkg\Safe Renderer (fixes crash on map start).bat"
  RMDir /r "$INSTDIR\${EEP_TOOLS_DIR}\classic"      ; lists for the navy look, up to 3.11.0
  Call AddApp
  WriteRegStr HKLM "$UnKey" "Comments" "New menus and HUD, widescreen and modern Direct3D 11 graphics for Empire Earth"
  WriteRegDWORD HKLM "$UnKey" "NoHD" "0$R3"
  ${If} $R3 == 1
    WriteRegDWORD HKLM "$UnKey" "EstimatedSize" 390000
  ${Else}
    WriteRegDWORD HKLM "$UnKey" "EstimatedSize" 520000
  ${EndIf}
  Call AddJob
FunctionEnd

Function DoneGame
  ${If} $0 == 7
    StrCpy $Warn "$Warn$\r$\n$\r$\nThe Empire Earth.exe in $INSTDIR is a build ${EEP_NAME} does not know: the menus may not fit the screen there."
  ${ElseIf} $0 != 0
    Call NotInstalled
    Return
  ${EndIf}
  Call Installed
FunctionEnd

Function Installed
  StrCpy $Reached 1
  ${If} $RunDir == ""
    StrCpy $RunDir $INSTDIR
  ${EndIf}
  IntOp $Done $Done + 1
  DetailPrint "Installed into $INSTDIR."
FunctionEnd

Function PlanAoc
  ; The Art of Conquest: ${EEP_FILE_PREFIX}aoc.ps1, with its own uninstaller
  DetailPrint "The Art of Conquest: installing into $INSTDIR..."
  StrCpy $R1 "${EEP_TITLE} Renderer"
  StrCpy $R2 "AoC"
  Call AppsKey
  StrCpy $New 1
  ${If} ${FileExists} "$INSTDIR\${EEP_BACKUP_DIR}\*.*"
    StrCpy $New 0
  ${EndIf}
  CreateDirectory "$INSTDIR\${EEP_TOOLS_DIR}"
  !insertmacro Tool "$PLUGINSDIR\pkg\${EEP_FILE_PREFIX}aoc.ps1"
  !insertmacro Tool "$PLUGINSDIR\pkg\${EEP_FILE_PREFIX}uninstall.ps1"
  !insertmacro Tool "$PLUGINSDIR\pkg\README.txt"
  Call AddApp
  WriteRegDWORD HKLM "$UnKey" "EstimatedSize" 200000
  ; its own saved sizes stay, unless the player changed them on the page
  StrCpy $1 "aoc|GameDir=$INSTDIR"
  ${If} $New == 1
  ${OrIf} $Hud != $HudWas
    StrCpy $1 "$1|HudSize=$Hud"
  ${EndIf}
  ${If} $New == 1
  ${OrIf} $Screen != $ScreenWas
    StrCpy $1 "$1|Screen=$Screen"
  ${EndIf}
  ${If} $HD != 1
    StrCpy $1 "$1|NoHD"
  ${EndIf}
  Call AddJob
FunctionEnd

Function DoneAoc
  ${If} $0 != 0
    Call NotInstalled
    Return
  ${EndIf}
  Call Installed
FunctionEnd

Function RunLauncher
  ; 3.5.1: start the launcher from the folder Setup just installed into (it was started through
  ; Explorer before, and Explorer opened a folder window instead on some PCs)
  ${If} $RunDir == ""
  ${OrUnless} ${FileExists} "$RunDir\${EEP_LAUNCHER_EXE}"
    MessageBox MB_ICONEXCLAMATION "The ${EEP_NAME} launcher is not there any more.$\r$\n${LOST_WHY}$\r$\n$\r$\n${LOST_DO}"
    Return
  ${EndIf}
  ; 3.13.2: Setup has administrator rights: Windows' desktop opens the launcher, with the player's own. Not one that is
  ; not this version's (an antivirus can take the new one at any time)
  SetOutPath "$TEMP"
  nsExec::ExecToStack '${POWERSHELL} "$PLUGINSDIR\pkg\${EEP_FILE_PREFIX}open.ps1" -GameDir "$RunDir"'
  Pop $0
  Pop $1
  ${If} $0 == 8
    MessageBox MB_ICONEXCLAMATION "The ${EEP_NAME} launcher was not started. This is missing now:$\r$\n$1$\r$\n${LOST_WHY}$\r$\n$\r$\n${LOST_DO}"
  ${ElseIf} $0 != 0
    MessageBox MB_ICONINFORMATION "${EEP_NAME} is installed. Start it with its $\"${EEP_SHORTCUT}$\" shortcut on the desktop."
  ${EndIf}
FunctionEnd

; ------------------------------------------------------------------ uninstall
Function un.WriteLog
  ; $2 = the line for "%TEMP%\${EEP_FILE_NAME} Uninstall.log"
  FileOpen $3 "$TEMP\${EEP_FILE_NAME} Uninstall.log" w
  FileWriteUTF16LE /BOM $3 "$2$\r$\n"
  FileClose $3
FunctionEnd

Function un.onInit
  ; it deletes the folder it is in: only <game>\${EEP_TOOLS_DIR} with its script
  ${GetFileName} "$INSTDIR" $R1
  ${If} $R1 == "${EEP_TOOLS_DIR}"
    ${If} ${FileExists} "$INSTDIR\${EEP_FILE_PREFIX}uninstall.ps1"
    ${OrIf} ${FileExists} "$INSTDIR\${EEP_FILE_PREFIX}aoc.ps1"
    ${OrIf} ${FileExists} "$INSTDIR\${EEP_FILE_PREFIX}onegame.ps1"
      Return
    ${EndIf}
  ${EndIf}
  StrCpy $2 "This uninstaller only works in the ${EEP_TOOLS_DIR} folder of the game, not in $INSTDIR. Nothing was changed."
  Call un.WriteLog
  MessageBox MB_ICONSTOP "$2" /SD IDOK
  SetErrorLevel 2
  Quit
FunctionEnd

!macro DropApp SUFFIX
  ReadRegStr $1 HKLM "${UNKEY}${SUFFIX}" "InstallLocation"
  ${If} $1 == $R0
    DeleteRegKey HKLM "${UNKEY}${SUFFIX}"
  ${EndIf}
!macroend

Section "Uninstall"
  SetDetailsPrint both
  ; the uninstaller lives in <game>\${EEP_TOOLS_DIR}
  ${GetParent} "$INSTDIR" $R0
  ${If} ${FileExists} "$INSTDIR\${EEP_FILE_PREFIX}onegame.ps1"
    ; 3.13.0: the one game: what Setup made goes, saved games and the player's own files stay
    StrCpy $R1 '"$INSTDIR\${EEP_FILE_PREFIX}onegame.ps1" -GameDir "$R0" -Uninstall'
  ${ElseIf} ${FileExists} "$R0\EE-AOC.exe"
  ${AndIf} ${FileExists} "$INSTDIR\${EEP_FILE_PREFIX}aoc.ps1"
    ; 3.9: The Art of Conquest had the ${EEP_RENDERER_NAME} only
    StrCpy $R1 '"$INSTDIR\${EEP_FILE_PREFIX}aoc.ps1" -GameDir "$R0" -Uninstall'
  ${Else}
    StrCpy $R1 '"$INSTDIR\${EEP_FILE_PREFIX}uninstall.ps1" -GameDir "$R0"'
  ${EndIf}
  again:
  DetailPrint "Removing ${EEP_TITLE} from $R0..."
  nsExec::ExecToLog '${POWERSHELL} $R1'
  Pop $0
  ; 0 done, 3 done but a file of the player's own was not put back, 4 there was nothing to remove
  ${If} $0 != 0
  ${AndIf} $0 != 3
  ${AndIf} $0 != 4
    StrCpy $2 "${EEP_TITLE} was not removed from $R0 (error $0). It is still listed in Windows Settings > Apps: try again there."
    Call un.WriteLog
    ${If} $0 == 5
      MessageBox MB_ICONEXCLAMATION|MB_RETRYCANCEL "Empire Earth or the ${EEP_NAME} launcher is still running. Close it, then click Retry." /SD IDCANCEL IDRETRY again
    ${Else}
      MessageBox MB_ICONEXCLAMATION|MB_RETRYCANCEL "${EEP_TITLE} is not completely removed (error $0). The list says where it stopped.$\r$\n$\r$\nClick Retry to try again, or Cancel to do it later in Windows Settings > Apps." /SD IDCANCEL IDRETRY again
    ${EndIf}
    SetErrorLevel 1
    Abort "$2"
  ${EndIf}
  StrCpy $2 "${EEP_TITLE} has been removed from $R0."
  ${If} $0 == 3
    StrCpy $2 "$2 Something was left as it is: the list says what."
    MessageBox MB_ICONINFORMATION "$2" /SD IDOK
  ${EndIf}
  Call un.WriteLog
  SetOutPath "$TEMP"
  RMDir /r "$INSTDIR"
  RMDir "$R0"                                         ; the one game's folder, when nothing of the player's is in it
  !insertmacro DropApp "OneGame"
  !insertmacro DropApp ""
  !insertmacro DropApp "${EEP_EDITION_STEAM}"
  !insertmacro DropApp "NeoEE"
  !insertmacro DropApp "AoC"
  !insertmacro DropApp "AoC${EEP_EDITION_STEAM}"
  !insertmacro DropApp "AoCNeoEE"
SectionEnd
