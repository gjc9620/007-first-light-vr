[CmdletBinding()]
param(
    [string]$BuildDirectory,
    [string]$OutputDirectory
)

$ErrorActionPreference = 'Stop'
$sourceDirectory = Split-Path -Parent $PSScriptRoot
if (-not $BuildDirectory) {
    $BuildDirectory = Join-Path (Split-Path -Parent $sourceDirectory) 'FirstLightVR-build'
}
$BuildDirectory = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($BuildDirectory)
if (-not $OutputDirectory) {
    $OutputDirectory = Join-Path $BuildDirectory 'packages'
}
$OutputDirectory = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDirectory)

& cmake -S $sourceDirectory -B $BuildDirectory -A x64 -DFLVR_BUILD_ZKNT_PLUGINS=ON
if ($LASTEXITCODE) { throw 'CMake configuration failed.' }
& cmake --build $BuildDirectory --config Release --parallel
if ($LASTEXITCODE) { throw 'Release build failed.' }
& ctest --test-dir $BuildDirectory -C Release --output-on-failure --no-tests=error
if ($LASTEXITCODE) { throw 'Release tests failed.' }

# A fresh staging directory isolates this package from earlier build outputs.
$stageDirectory = Join-Path $BuildDirectory ('packages-staging/' + [Guid]::NewGuid().ToString('N'))
$originalEpoch = $env:SOURCE_DATE_EPOCH
try {
    if (-not $originalEpoch) { $env:SOURCE_DATE_EPOCH = '1704067200' }
    & cpack --config (Join-Path $BuildDirectory 'CPackConfig.cmake') -C Release -B $stageDirectory
    if ($LASTEXITCODE) { throw 'CPack failed.' }
} finally {
    $env:SOURCE_DATE_EPOCH = $originalEpoch
}

$archives = @(Get-ChildItem -LiteralPath $stageDirectory -File -Filter '*.zip')
if ($archives.Count -ne 1) { throw 'Expected exactly one release ZIP.' }
$archive = $archives[0]
$checksumPath = "$($archive.FullName).sha256"
$expected = ((Get-Content -Raw -LiteralPath $checksumPath).Trim() -split '\s+')[0]
if ((Get-FileHash $archive.FullName -Algorithm SHA256).Hash -ne $expected) {
    throw 'The release ZIP failed its checksum verification.'
}
New-Item -ItemType Directory -Force -Path $OutputDirectory | Out-Null
Copy-Item -LiteralPath $archive.FullName, $checksumPath -Destination $OutputDirectory -Force
Write-Output (Join-Path $OutputDirectory $archive.Name)
