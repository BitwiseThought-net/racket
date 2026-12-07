<#
.SYNOPSIS
    Scans the whole git history (every branch, every commit) for leaked secrets and personal data before the
    repository is made public. Needs nothing installed except git.

.EXAMPLE
    .\scripts\scan-secrets.ps1
#>
$ErrorActionPreference = 'Stop'
Set-Location (Split-Path -Parent $PSScriptRoot)
if (-not (Test-Path .git)) { throw 'Run this inside a git clone.' }

$rules = [ordered]@{
    'private key'          = '-----BEGIN [A-Z ]*PRIVATE KEY-----'
    'AWS access key'       = '\b(AKIA|ASIA)[0-9A-Z]{16}\b'
    'GitHub token'         = '\b(ghp|gho|ghu|ghs|ghr)_[A-Za-z0-9]{30,}\b|\bgithub_pat_[A-Za-z0-9_]{40,}\b'
    'Slack token'          = '\bxox[abprs]-[A-Za-z0-9-]{10,}\b'
    'Google API key'       = '\bAIza[0-9A-Za-z_-]{35}\b'
    'JWT'                  = '\beyJ[A-Za-z0-9_-]{10,}\.eyJ[A-Za-z0-9_-]{10,}\.[A-Za-z0-9_-]{10,}\b'
    'password/secret/token assignment' = '(?i)\b(password|passwd|secret|api[_-]?key|access[_-]?token|auth[_-]?token)\b\s*[:=]\s*["''][^"'']{6,}["'']'
    'e-mail address'       = '\b[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[A-Za-z]{2,}\b'
    'Windows user path'    = '(?i)\b[A-Z]:\\Users\\(?!Public\b|Default\b|%|<|\$)[A-Za-z0-9._ -]+\\'
    'Linux home path'      = '(?<![A-Za-z0-9_.-])/home/(?!runner\b|claude\b|user\b|\$|<)[a-z][a-z0-9_-]+/'
}
# Not worth reporting: the Actions bot's public no-reply address and documentation placeholders.
$ignoreEmail = '41898282\+github-actions\[bot\]@users\.noreply\.github\.com|noreply@|@example\.(com|org)'

$hits = New-Object System.Collections.Generic.List[string]
$commit = ''; $file = ''; $commits = 0
foreach ($line in (& git log --all -p --no-color --no-ext-diff '--format=@@COMMIT %h %ad' --date=short 2>$null)) {
    if ($line.StartsWith('@@COMMIT ')) { $commit = $line.Substring(9); $commits++; continue }
    if ($line.StartsWith('+++ ')) { $file = $line.Substring(4); continue }
    if (-not $line.StartsWith('+') -or $line.Length -gt 4000) { continue }
    foreach ($name in $rules.Keys) {
        $m = [regex]::Match($line, $rules[$name])
        if (-not $m.Success) { continue }
        if ($name -eq 'e-mail address' -and $m.Value -match $ignoreEmail) { continue }
        $snippet = $m.Value; if ($snippet.Length -gt 60) { $snippet = $snippet.Substring(0, 60) }
        $hits.Add(("{0}  {1}  [{2}]  {3}" -f $commit, $file, $name, ($snippet.Substring(0, [Math]::Min(6, $snippet.Length)) + '...')))
    }
}

Write-Host "Scanned $commits commit(s)."
$authors = & git log --all --format='%an <%ae>' | Sort-Object -Unique
Write-Host "`nAuthor identities in the history (check you are happy for these to be public):"
$authors | ForEach-Object { Write-Host "  $_" }

$names = & git log --all --name-only --format= | Sort-Object -Unique |
    Where-Object { $_ -match '(?i)(^|/)(\.env[^/]*|.*\.(pem|key|pfx|p12|keystore|jks)|id_rsa.*|.*credentials.*|.*secrets?\.(json|ya?ml|txt))$' }
if ($names) {
    Write-Host "`nSuspicious file names that were committed at some point:"
    $names | ForEach-Object { Write-Host "  $_" }
}

if ($hits.Count -eq 0 -and -not $names) {
    Write-Host "`nNo findings."
    exit 0
}
if ($hits.Count -gt 0) {
    Write-Host "`nPossible findings (commit  file  [rule]  start of match). Matches are shortened on purpose:"
    $hits | Sort-Object -Unique | ForEach-Object { Write-Host "  $_" }
}
Write-Host "`nReview each one. Anything real must be revoked/rotated, and then removed from history"
Write-Host "(git filter-repo) or the repository published from a fresh history."
exit 1
