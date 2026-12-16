# Run from any directory with PowerShell 7 after mingw32-make all.
param([ValidateRange(10000,100000000)][int]$Steps = 1024000)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path "$PSScriptRoot/../..").Path
$exe = Join-Path $root 'bin/genesis-evolve.exe'
$ref = Join-Path $root 'test/reference.json'

function Invoke-OrbitCheck {
    $output = & $exe @args
    $result = $output | ConvertFrom-Json -AsHashtable
    if ($LASTEXITCODE -ne 0 -or !$result.ok) { throw $result.error }
    return $result
}

foreach ($scene in 'binary','triple','satellite','eccentric') {
    $start = @('--world',$ref,'--preset',$scene)
    $path = Join-Path ([IO.Path]::GetTempPath()) ("Genesis-" + [guid]::NewGuid() + ".json")
    $part = Invoke-OrbitCheck @start --steps 1234 --save $path
    try {
        $resume = Invoke-OrbitCheck --load $path --steps 8766
        $direct = Invoke-OrbitCheck @start --steps 10000
        if ($part.completedSteps -ne 1234 -or $resume.completedSteps -ne 8766 -or
            ($resume.state | ConvertTo-Json -Depth 10 -Compress) -cne
            ($direct.state | ConvertTo-Json -Depth 10 -Compress)) {
            throw "$scene snapshot continuity"
        }
    } finally {
        Remove-Item -LiteralPath $path
    }

    $result = Invoke-OrbitCheck @start --steps $Steps
    $peak = $result.peakDrift
    if ($result.completedSteps -ne $Steps -or [double]$peak.energy -gt 1e-10 -or
        [double]$peak.momentum -gt 1e-10 -or [double]$peak.angular -gt 1e-10) {
        throw "$scene conservation or step count"
    }
    [PSCustomObject]@{
        Preset=$scene; Steps=$result.completedSteps; Bits=$result.significandBits
        PeakEnergy=$peak.energy; PeakMomentum=$peak.momentum
        PeakAngular=$peak.angular; PeakCenterMetres=$peak.center_m
        ResumeExact=$true
    }
}
