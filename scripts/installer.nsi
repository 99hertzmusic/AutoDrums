!include "MUI2.nsh"

Name "AutoDrums"
!define PRODUCT_VERSION "2.1.0"
!ifdef OUTFILE
  OutFile "${OUTFILE}"
!else
  OutFile "AutoDrums-windows-setup.exe"
!endif
InstallDir "$COMMONFILES64\VST3"
RequestExecutionLevel admin

!define MUI_ABORTWARNING

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "English"

Section "AutoDrums VST3" SecMain
  SetOutPath "$COMMONFILES64\VST3"
  File /r "AutoDrums.vst3"

  WriteUninstaller "$INSTDIR\AutoDrums-uninstall.exe"

  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\AutoDrums" \
    "DisplayName" "AutoDrums VST3 Plugin"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\AutoDrums" \
    "UninstallString" '"$INSTDIR\AutoDrums-uninstall.exe"'
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\AutoDrums" \
    "Publisher" "99Hertz"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\AutoDrums" \
    "DisplayVersion" "${PRODUCT_VERSION}"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\AutoDrums" \
    "DisplayIcon" "$INSTDIR\AutoDrums.vst3\Contents\x86_64-win\AutoDrums.vst3"
SectionEnd

Section "Uninstall"
  RMDir /r "$COMMONFILES64\VST3\AutoDrums.vst3"
  Delete "$INSTDIR\AutoDrums-uninstall.exe"
  DeleteRegKey HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\AutoDrums"
SectionEnd
