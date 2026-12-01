!include LogicLib.nsh
!include WordFunc.nsh
!getdllversion "${IOJ_REDIST}" IOJ_VC_

SetRegView 64
ReadRegDWORD $0 HKLM "SOFTWARE\Microsoft\VisualStudio\14.0\VC\Runtimes\x64" "Installed"
ReadRegStr $1 HKLM "SOFTWARE\Microsoft\VisualStudio\14.0\VC\Runtimes\x64" "Version"
SetRegView lastused
${If} $0 = 1
  StrCpy $1 $1 "" 1 ; Windows records the version with a leading v.
  ${VersionCompare} "$1" "${IOJ_VC_1}.${IOJ_VC_2}.${IOJ_VC_3}.${IOJ_VC_4}" $2
  StrCmp $2 2 0 ioj_redist_ready
${EndIf}

InitPluginsDir
File "/oname=$PLUGINSDIR\vc_redist.x64.exe" "${IOJ_REDIST}"
ClearErrors
ExecWait '"$PLUGINSDIR\vc_redist.x64.exe" /install /quiet /norestart' $0
IfErrors ioj_redist_failed
${If} $0 = 3010
  SetRebootFlag true
${ElseIf} $0 = 1641
  SetRebootFlag true
${ElseIf} $0 != 0
${AndIf} $0 != 1638
  Goto ioj_redist_failed
${EndIf}
Goto ioj_redist_ready

ioj_redist_failed:
  MessageBox MB_OK|MB_ICONSTOP "Microsoft Visual C++ x64 runtime installation failed ($0)." /SD IDOK
  SetErrorLevel 1
  Abort
ioj_redist_ready:
