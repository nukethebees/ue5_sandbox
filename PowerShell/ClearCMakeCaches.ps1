Get-ChildItem -LiteralPath "$PSScriptRoot/.." -Filter CMakeCache.txt -File -Recurse -Force | Remove-Item -Force
