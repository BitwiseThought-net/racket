<#
.SYNOPSIS
    Pins every GitHub Action in .github/workflows/*.yml to a full commit SHA (supply-chain hardening).
    Needs nothing installed: it asks the public GitHub API which commit each tag points at.

.EXAMPLE
    .\scripts\pin-actions.ps1            # rewrites "uses: actions/checkout@v4" to "uses: actions/checkout@<sha> # v4"
    .\scripts\pin-actions.ps1 -WhatIf    # show what would change
#>
[CmdletBinding(SupportsShouldProcess)]
param()
$ErrorActionPreference = 'Stop'
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
$root = Split-Path -Parent $PSScriptRoot
$headers = @{ 'User-Agent' = 'racket-pin-actions'; 'Accept' = 'application/vnd.github+json' }
if ($env:GITHUB_TOKEN) { $headers['Authorization'] = "Bearer $env:GITHUB_TOKEN" }
$cache = @{}

function Resolve-Sha([string]$Repo, [string]$Tag) {
    $key = "$Repo@$Tag"
    if ($cache.ContainsKey($key)) { return $cache[$key] }
    $ref = Invoke-RestMethod -Headers $headers -Uri "https://api.github.com/repos/$Repo/git/ref/tags/$Tag"
    $obj = $ref.object
    if ($obj.type -eq 'tag') {                      # annotated tag: follow it to the commit
        $obj = (Invoke-RestMethod -Headers $headers -Uri $obj.url).object
    }
    $cache[$key] = $obj.sha
    return $obj.sha
}

$pattern = '(?m)^(?<pre>\s*-?\s*uses:\s*)(?<repo>[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+)(?<path>/[^@\s]*)?@(?<ref>[^\s#]+)(?<rest>[ \t]*(#.*)?)$'
$files = Get-ChildItem -Path (Join-Path $root '.github') -Recurse -Include *.yml, *.yaml
foreach ($f in $files) {
    $text = [IO.File]::ReadAllText($f.FullName)
    $new = [regex]::Replace($text, $pattern, {
        param($m)
        $ref = $m.Groups['ref'].Value
        if ($ref -match '^[0-9a-f]{40}$') { return $m.Value }          # already pinned
        $sha = Resolve-Sha $m.Groups['repo'].Value $ref
        Write-Host ("{0}: {1}{2}@{3} -> {4}" -f $f.Name, $m.Groups['repo'].Value, $m.Groups['path'].Value, $ref, $sha.Substring(0, 12))
        return "$($m.Groups['pre'].Value)$($m.Groups['repo'].Value)$($m.Groups['path'].Value)@$sha # $ref"
    })
    if ($new -ne $text) {
        if ($PSCmdlet.ShouldProcess($f.FullName, 'pin actions to commit SHAs')) {
            [IO.File]::WriteAllText($f.FullName, $new, (New-Object Text.UTF8Encoding($false)))
        }
    }
}
Write-Host 'Done. Review with "git diff", then commit. Dependabot keeps SHA-pinned actions up to date.'
