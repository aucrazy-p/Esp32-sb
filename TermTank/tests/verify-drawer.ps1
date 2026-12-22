param(
    [ValidateRange(1024, 65535)]
    [int]$Port = 18776,
    [switch]$Rebuild
)

$ErrorActionPreference = 'Stop'
$root = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$url = "http://127.0.0.1:$Port/"
$listenerPattern = "^\s*TCP\s+\S+:$Port\s+\S+\s+LISTENING\s+"
if (netstat -ano -p TCP | Select-String $listenerPattern) {
    throw "Port $Port already has a listener. Choose another port."
}

Push-Location -LiteralPath $root
try {
    $stamp = Get-Date -Format 'yyyyMMdd-HHmmss-fff'
    $evidence = (New-Item -ItemType Directory -Path "sim/build/verification/$stamp").FullName
    Write-Host "Evidence directory $evidence"
    $stdout = Join-Path $evidence 'simulator.log'
    $stderr = Join-Path $evidence 'simulator-errors.log'
    $startArguments = @('-u', 'sim/run.py', '--port', $Port)
    if ($Rebuild) {
        $startArguments += '--rebuild'
    }
    $server = Start-Process -FilePath (Get-Command python).Source -ArgumentList $startArguments -WorkingDirectory $root -RedirectStandardOutput $stdout -RedirectStandardError $stderr -WindowStyle Hidden -PassThru

    $deadline = (Get-Date).AddSeconds(90)
    $readyLine = "TermTank Host Simulator running at $url"
    while (-not (Select-String -LiteralPath $stdout -SimpleMatch $readyLine -Quiet)) {
        if ($server.HasExited -or (Get-Date) -ge $deadline) {
            throw "Simulator failed to start. See $stdout and $stderr."
        }
        Start-Sleep -Milliseconds 200
    }

    $listener = netstat -ano -p TCP | Select-String ($listenerPattern + $server.Id + '\s*$')
    if (-not $listener -or $server.HasExited) {
        throw "Simulator PID $($server.Id) does not own port $Port."
    }
    $served = (Invoke-WebRequest -Uri $url -TimeoutSec 5).Content
    if ($served -cne [IO.File]::ReadAllText((Join-Path $root 'sim/index.html'))) {
        throw 'The simulator workbench differs from this checkout.'
    }
    [ordered]@{
        url = $url
        processId = $server.Id
        sourceRevision = (git rev-parse HEAD)
        trackedChanges = @(git status --short --untracked-files=no)
        launchArguments = $startArguments
        workbenchMatchesCheckout = $true
    } | ConvertTo-Json | Set-Content -Encoding utf8 -LiteralPath (Join-Path $evidence 'doctor.json')

    node (Join-Path $PSScriptRoot 'drive-drawer.cjs') $url $evidence
    if ($LASTEXITCODE -ne 0) {
        throw "Touch drawer verification failed with exit code $LASTEXITCODE. See $evidence."
    }
} finally {
    if ($server -and -not $server.HasExited) {
        $server.Kill($true)
        $server.WaitForExit()
    }
    Pop-Location
}

$report = Get-Content -LiteralPath (Join-Path $evidence 'drawer.json') -Raw | ConvertFrom-Json
if (-not $report.passed -or -not ($report.actions | Where-Object screenshot)) {
    throw "Touch drawer evidence is incomplete. See $evidence."
}
foreach ($action in $report.actions) {
    if (-not (Test-Path -LiteralPath (Join-Path $evidence $action.screenshot) -PathType Leaf)) {
        throw "Screenshot missing after cleanup: $($action.screenshot)"
    }
}
Write-Host "Simulator stopped. Proof remains in $evidence."
