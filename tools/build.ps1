# Run in a Visual Studio Developer PowerShell with the matching x86 tools and ATL.
[CmdletBinding()]
param(
    [switch]$TestsOnly,
    [ValidateSet('v142', 'v143')]
    [string]$Toolset = 'v143'
)

$ErrorActionPreference = 'Stop'
Push-Location (Join-Path $PSScriptRoot '..')
try {
    $out = New-Item -ItemType Directory -Force -Path 'build'
    foreach ($test in Get-ChildItem 'tests/*.cpp') {
        $exe = Join-Path $out.FullName ($test.BaseName + '.exe')
        $obj = Join-Path $out.FullName ($test.BaseName + '.obj')
        & cl.exe /nologo /EHsc /std:c++17 /utf-8 /W4 /O2 "/Fo$obj" "/Fe$exe" $test.FullName
        if ($LASTEXITCODE) { throw "Compilation failed for $($test.Name)" }
        & $exe
        if ($LASTEXITCODE) { throw "$($test.Name) failed with exit code $LASTEXITCODE" }
        Write-Host "Passed $($test.BaseName)"
    }
    if ($TestsOnly) { return }

    if (!(Test-Path 'foobar2000/SDK/foobar2000.h')) {
        throw 'Missing SDK. Run git submodule update --init --recursive first.'
    }
    & msbuild.exe vc16/ipod_manager.sln /m /p:Configuration=Release /p:Platform=Win32 "/p:PlatformToolset=$Toolset" /v:minimal
    if ($LASTEXITCODE) { throw 'Win32 release build failed.' }

    # Package only the two runtime DLLs, never the build tree or debug symbols.
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $package = Join-Path $out.FullName 'foo_dop.fb2k-component'
    $temporary = Join-Path $out.FullName ('foo_dop-' + [guid]::NewGuid().ToString() + '.zip')
    $archive = [System.IO.Compression.ZipFile]::Open($temporary, 'Create')
    try {
        foreach ($path in 'vc16/Release/foo_dop.dll', 'MobileDeviceSign/iTunesCrypt.dll') {
            $dll = Get-Item $path
            $image = [IO.File]::ReadAllBytes($dll.FullName)
            $pe = [BitConverter]::ToInt32($image, 60)
            if ([BitConverter]::ToUInt32($image, $pe) -ne 0x4550 -or
                [BitConverter]::ToUInt16($image, $pe + 4) -ne 0x14c) {
                throw "Expected an x86 PE file at $path"
            }
            [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive, $dll.FullName, $dll.Name)
        }
    } finally {
        $archive.Dispose()
    }
    Move-Item -LiteralPath $temporary -Destination $package -Force
    Get-FileHash -Algorithm SHA256 $package
} finally {
    Pop-Location
}
