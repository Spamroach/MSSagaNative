param([string]$BuildDir = 'build', [switch]$SkipBuild)
$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
try {
    if (!$SkipBuild) {
        if ($BuildDir -ne 'build') { throw 'Custom build directories require -SkipBuild' }
        & ./build.ps1
        if ($LASTEXITCODE) { throw 'Build failed' }
    }
    $bin = (Resolve-Path "$BuildDir/Release").Path
    $compiler = "$env:windir/Microsoft.NET/Framework64/v4.0.30319/csc.exe"
    $flags = @('/nologo','/optimize+','/resource:portable-files.txt,files','/r:System.IO.Compression.dll',
               '/r:System.Web.Extensions.dll','/r:System.Windows.Forms.dll','/r:System.Drawing.dll')
    & $compiler @flags /target:winexe /win32icon:MSSaga.ico "/out:$bin/MSSagaUpdate.exe" Updater.cs
    if ($LASTEXITCODE) { throw 'Updater build failed' }
    & $compiler @flags /target:exe /main:UpdaterTests "/out:$bin/UpdaterTests.exe" Updater.cs UpdaterTests.cs
    if ($LASTEXITCODE) { throw 'Test build failed' }
    & "$bin/UpdaterTests.exe"
    if ($LASTEXITCODE) { throw 'Updater tests failed' }

    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $path = Join-Path (Resolve-Path $BuildDir).Path 'MSSagaNative-Windows-x64.zip'
    $tmp = "$path.$([guid]::NewGuid()).tmp"
    $zip = [IO.Compression.ZipFile]::Open($tmp,'Create')
    try {
        foreach ($name in Get-Content portable-files.txt) {
            if ($name -notmatch '^[a-zA-Z0-9_-]+\.(exe|dll|txt|md)$') { throw "Invalid name $name" }
            $file = Join-Path $bin $name
            if ($name -in 'START-HERE.txt','THIRD-PARTY.txt','DEVELOPER_TOOLS.md') { $file = Join-Path $PSScriptRoot $name }
            [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip,$file,$name)
        }
        [void]$zip.CreateEntry('disc_extracted/')
    } finally { $zip.Dispose() }
    Move-Item -LiteralPath $tmp -Destination $path -Force
    $hash = (Get-FileHash $path -Algorithm SHA256).Hash.ToLowerInvariant()
    "$hash  $(Split-Path $path -Leaf)" | Set-Content -Encoding ascii "$path.sha256"
    Write-Output "$path  $hash"
} finally { Pop-Location }
