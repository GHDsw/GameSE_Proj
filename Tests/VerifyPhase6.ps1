param(
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Debug'
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
# Share the maintained regression suite while preserving Phase 5 receipts.
& (Join-Path $PSScriptRoot 'VerifyPhase5.ps1') -Configuration $Configuration -OutputPhase phase6
