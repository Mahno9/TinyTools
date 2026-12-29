# Installs TinyTools for the current user, or updates the installed copy.
# Run .\build.bat first, then:
#   powershell -ExecutionPolicy Bypass -File scripts\install-windows.ps1
$ErrorActionPreference = 'Stop'

$source = Join-Path $PSScriptRoot '..\build\Release\bin'
$target = Join-Path $env:LOCALAPPDATA 'Programs\TinyTools'
$exe = Join-Path $target 'TinyTools.exe'

if (-not (Test-Path "$source\TinyTools.exe")) {
    throw "No build found in $source. Run build.bat first."
}

# Copy next to the old version first: if this fails, the old one still works.
if (Test-Path "$target.new") { Remove-Item "$target.new" -Recurse -Force }
Copy-Item $source "$target.new" -Recurse

# A normal close request only hides the window to the tray.
Get-Process TinyTools -ErrorAction SilentlyContinue | ForEach-Object {
    Stop-Process -Id $_.Id -Force
    $_.WaitForExit()
}

# The browser processes end shortly after the app and lock its files.
for ($try = 1; Test-Path $target; $try++) {
    try { Remove-Item $target -Recurse -Force }
    catch {
        if ($try -ge 10) { throw }
        Start-Sleep -Milliseconds 500
    }
}
Move-Item "$target.new" $target

$link = Join-Path ([Environment]::GetFolderPath('Programs')) 'TinyTools.lnk'
$shortcut = (New-Object -ComObject WScript.Shell).CreateShortcut($link)
$shortcut.TargetPath = $exe
$shortcut.WorkingDirectory = $target
$shortcut.IconLocation = "$exe,0"
$shortcut.Save()

# Auto-start is switched on and off in the app; only correct its path here.
$run = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run'
if ((Get-ItemProperty $run).PSObject.Properties['TinyTools']) {
    Set-ItemProperty $run TinyTools "`"$exe`""
}

Start-Process $exe
Write-Host "TinyTools is installed in $target and started."
