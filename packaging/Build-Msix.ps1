[CmdletBinding(DefaultParameterSetName = 'Store')]
param(
    [Parameter(Mandatory, ParameterSetName = 'Preview')]
    [switch]$Preview,
    [Parameter(Mandatory, ParameterSetName = 'Store')]
    [ValidatePattern('^[a-zA-Z0-9.-]{3,50}$')]
    [string]$IdentityName,
    [Parameter(Mandatory, ParameterSetName = 'Store')]
    [string]$Publisher,
    [Parameter(Mandatory, ParameterSetName = 'Store')]
    [string]$PublisherDisplayName,
    [ValidatePattern('^[1-9][0-9]*\.[0-9]+\.[0-9]+\.0$')]
    [string]$Version = '1.3.1.0'
)

$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$build = Join-Path $root 'build/store-x86'
$sdkBin = Join-Path ${env:ProgramFiles(x86)} 'Windows Kits/10/bin'
$makeAppx = Get-ChildItem "$sdkBin/10.*/x64/makeappx.exe" |
    Sort-Object { [version]$_.Directory.Parent.Name } -Descending |
    Select-Object -First 1
if (!$makeAppx) { throw 'Install the Windows 10 or 11 SDK packaging tools.' }

# Use the static release CRT for both the executable and Box2D.
cmake -S $root -B $build -G 'Visual Studio 17 2022' -A Win32 `
    -DCMAKE_POLICY_DEFAULT_CMP0091=NEW -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded
if ($LASTEXITCODE) { throw 'CMake configuration failed.' }
cmake --build $build --config Release --target Blokaroka
if ($LASTEXITCODE) { throw 'Release build failed.' }

[xml]$manifest = Get-Content -Raw (Join-Path $PSScriptRoot 'AppxManifest.xml')
$identity = $manifest.Package.Identity
if ($PSCmdlet.ParameterSetName -eq 'Store') {
    $identity.SetAttribute('Name', $IdentityName)
    $identity.SetAttribute('Publisher', $Publisher)
    $manifest.Package.Properties.PublisherDisplayName = $PublisherDisplayName
}
$identity.SetAttribute('Version', $Version)

$stage = Join-Path $build ([guid]::NewGuid().ToString('N'))
$null = New-Item -ItemType Directory -Path $stage
try {
    $manifest.Save((Join-Path $stage 'AppxManifest.xml'))
    Copy-Item -LiteralPath "$build/Release/Blokaroka.exe", "$root/LICENSE" -Destination $stage
    Copy-Item -LiteralPath "$root/extern/box2d/LICENSE" -Destination "$stage/Box2D-LICENSE.txt"
    Copy-Item -LiteralPath "$PSScriptRoot/Assets" -Destination $stage -Recurse

    $packages = Join-Path $root 'AppPackages'
    $null = New-Item -ItemType Directory -Force -Path $packages
    $package = Join-Path $packages "$($identity.GetAttribute('Name'))_${Version}_x86.msix"
    & $makeAppx.FullName pack /d $stage /p $package /o
    if ($LASTEXITCODE) { throw 'MakeAppx validation or packaging failed.' }
    Write-Output $package
} finally {
    if ((Resolve-Path -LiteralPath $stage).Path -eq [IO.Path]::GetFullPath($stage)) {
        Remove-Item -LiteralPath $stage -Recurse -Force
    }
}
