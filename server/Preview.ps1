# Run a local train with sample cars, or add an exported JSON file to it.
# All invocations share the same development database under build/train.
param(
    [string] $AddCar
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$folder = Join-Path $root 'build/train'
$database = Join-Path $folder 'demo.sqlite'
$project = Join-Path $PSScriptRoot 'Train.csproj'
$service = Join-Path $PSScriptRoot 'bin/Debug/net9.0/Train.dll'
$domain = 'http://127.0.0.1:5274'
$settings = @('--environment', 'Development', '--TrainDb', $database,
              '--contentRoot', $PSScriptRoot)

if ($AddCar) {
    $AddCar = (Resolve-Path -LiteralPath $AddCar).Path
}
New-Item -ItemType Directory -Path $folder -Force | Out-Null
if (!$AddCar -or !(Test-Path -LiteralPath $service)) {
    dotnet build $project
    if ($LASTEXITCODE) { throw 'Could not build the preview.' }
}

# Only seed a new database. Restarting the preview keeps the same car numbers.
if (!(Test-Path -LiteralPath $database)) {
    foreach ($sample in 'rocket', 'duck', 'overhang') {
        $file = Join-Path $root "tests/cars/$sample.json"
        dotnet $service @settings --ImportCar $file
        if ($LASTEXITCODE) { throw "Could not import $sample." }
    }
}
if ($AddCar) {
    dotnet $service @settings --ImportCar $AddCar
    if ($LASTEXITCODE) { throw 'Could not import this creation.' }
    return
}

Write-Host "Open $domain and press Ctrl+C here to stop the server."
dotnet $service @settings --urls $domain
