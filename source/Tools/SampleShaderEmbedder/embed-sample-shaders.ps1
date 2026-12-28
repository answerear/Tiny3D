<#
.SYNOPSIS
    PowerShell compatibility wrapper for generate_sample_shaders.py.

.DESCRIPTION
    Delegates all compilation and embedding work to generate_sample_shaders.py
    and its single authoritative manifest shaders.json. No separate shader
    mapping table is maintained here.

.EXAMPLE
    .\embed-sample-shaders.ps1
    .\embed-sample-shaders.ps1 -Verify
    .\embed-sample-shaders.ps1 -Headers SampleShaders_gl4.h,SampleShaders_gles3.h
    .\embed-sample-shaders.ps1 -Sample Common -Target glsl
#>
param(
    [string]$Scc,
    [switch]$Verify,
    [string[]]$Headers,
    [string[]]$Sample,
    [string[]]$Target,
    [switch]$NoCache,
    [switch]$VerboseOutput
)

$ErrorActionPreference = "Stop"

$pyScript = Join-Path $PSScriptRoot "generate_sample_shaders.py"
if (-not (Test-Path $pyScript)) {
    throw "Generator script not found: $pyScript"
}

$python = Get-Command python -ErrorAction SilentlyContinue
if (-not $python) {
    $python = Get-Command python3 -ErrorAction SilentlyContinue
}
if (-not $python) {
    throw "Python 3 is required to run generate_sample_shaders.py."
}

$headerToTarget = @{
    "SampleShaders_hlsl.h"    = "hlsl"
    "SampleShaders_gl4.h"     = "glsl"
    "SampleShaders_gles3.h"   = "essl"
    "SampleShaders_vk.h"      = "spirv"
    "SampleShaders_msl_osx.h" = "msl_macos"
    "SampleShaders_msl_ios.h" = "msl_ios"
}

$pyArgs = @($pyScript)

$resolvedTargets = [System.Collections.Generic.List[string]]::new()
foreach ($t in $Target) {
    if ($t -and -not $resolvedTargets.Contains($t)) { $resolvedTargets.Add($t) }
}
foreach ($h in $Headers) {
    if (-not $headerToTarget.ContainsKey($h)) {
        throw "Unsupported -Headers entry '$h'. Supported: $($headerToTarget.Keys -join ', ')"
    }
    $mapped = $headerToTarget[$h]
    if (-not $resolvedTargets.Contains($mapped)) { $resolvedTargets.Add($mapped) }
}

if ($Verify) {
    $pyArgs += "--verify"
}
elseif ($Sample.Count -eq 0 -and $resolvedTargets.Count -eq 0) {
    $pyArgs += "--all"
}

foreach ($s in $Sample) {
    if ($s) { $pyArgs += @("--sample", $s) }
}
foreach ($t in $resolvedTargets) {
    $pyArgs += @("--target", $t)
}
if ($Scc) {
    $pyArgs += @("--scc", $Scc)
}
if ($NoCache) {
    $pyArgs += "--no-cache"
}
if ($VerboseOutput) {
    $pyArgs += "--verbose"
}

& $python.Source @pyArgs
exit $LASTEXITCODE
