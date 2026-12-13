[CmdletBinding()]
param(
    [ValidateRange(1, 4294967295)][long]$AppId,
    [ValidateRange(1, 4294967295)][long]$DepotId
)

$ErrorActionPreference = 'Stop'
if ([bool]$AppId -ne [bool]$DepotId) { throw 'Supply both Steam IDs or omit both.' }
$root = Split-Path $PSScriptRoot
$build = Join-Path $root 'build/steam-windows-x86'
cmake -S $root -B $build -G 'Visual Studio 17 2022' -A Win32 -DBUILD_TESTING=ON
if ($LASTEXITCODE) { throw 'CMake configuration failed.' }
cmake --build $build --config Release --target Blokaroka
if ($LASTEXITCODE) { throw 'Windows release build failed.' }

# Use a fresh depot each time so a local save, SDK or test binary can never
# hitch a ride in the upload. Include the sources used for this binary.
$stage = Join-Path $build ('depot-' + [guid]::NewGuid().ToString('N'))
$content = New-Item -ItemType Directory -Path "$stage/content" -Force
$source = New-Item -ItemType Directory -Path "$stage/source"
$box = New-Item -ItemType Directory -Path "$source/extern/box2d" -Force
Copy-Item -LiteralPath "$build/Release/Blokaroka.exe", "$root/LICENSE" -Destination $content
Copy-Item -LiteralPath "$root/extern/box2d/LICENSE" -Destination "$content/Box2D-LICENSE.txt"
Copy-Item -LiteralPath "$root/CMakeLists.txt", "$root/README.md", "$root/LICENSE",
    "$root/blokarokaicon.ico", "$root/blokarokaicon-32.ico" -Destination $source
foreach ($dir in 'src', 'tests', 'Sounds', 'packaging') {
    $dest = New-Item -ItemType Directory -Path "$source/$dir"
    # Use Git's tracked-file list so a developer's private files stay local.
    $files = git -C $root ls-files -- $dir
    if ($LASTEXITCODE) { throw "Could not list $dir sources." }
    foreach ($file in $files) {
        if ($file -eq 'src/log.txt') { continue }
        $target = Join-Path $source $file
        $null = New-Item -ItemType Directory -Force -Path (Split-Path $target)
        Copy-Item -LiteralPath (Join-Path $root $file) -Destination $target
    }
}
Copy-Item -LiteralPath "$root/extern/box2d/CMakeLists.txt", "$root/extern/box2d/LICENSE",
    "$root/extern/box2d/include", "$root/extern/box2d/src" -Destination $box -Recurse
Compress-Archive -Path "$source/*" -DestinationPath "$content/Source.zip"
Compress-Archive -Path "$content/*" -DestinationPath "$stage/Blokaroka-Windows.zip"
if ($AppId) {
    # The upload creates an unpublished build. A beta branch can be assigned
    # separately in Steamworks after inspecting its depot and launch options.
    @"
"AppBuild"
{
    "AppID" "$AppId"
    "Desc" "Blokaroka Windows"
    "ContentRoot" "content"
    "BuildOutput" "output"
    "Depots"
    {
        "$DepotId"
        {
            "FileMapping" { "LocalPath" "*" "DepotPath" "." "Recursive" "0" }
        }
    }
}
"@ | Set-Content -Encoding ascii -LiteralPath "$stage/app_build.vdf"
}
Write-Output "$stage/Blokaroka-Windows.zip"
