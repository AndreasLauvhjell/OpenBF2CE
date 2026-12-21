# Brings bf2cebase-test (local, with test logging) into bf2cebase (clean, for GitHub) and checks that no test logging is left.
# Run from anywhere inside the bf2cebase worktree.
#   powershell -File tools\make-bf2cebase-export.ps1            merge, then check
#   powershell -File tools\make-bf2cebase-export.ps1 -CheckOnly  only check
# The script never commits and never pushes.
param(
    [string]$Source = 'bf2cebase-test',
    [string]$Base = 'kr4uzi-fork',
    [switch]$CheckOnly
)

$root = git rev-parse --show-toplevel
if ($LASTEXITCODE -ne 0) { Write-Error 'Not inside a git worktree.'; exit 2 }
Set-Location $root

$branch = git rev-parse --abbrev-ref HEAD
if ($branch -ne 'bf2cebase') { Write-Error "Current branch is '$branch', not bf2cebase."; exit 2 }

if (-not $CheckOnly) {
    if (git status --porcelain --untracked-files=no) { Write-Error 'The worktree has uncommitted changes.'; exit 2 }
    # rerere records how a conflict was solved and replays it the next time.
    git -c rerere.enabled=true merge --no-ff --no-commit $Source
    $conflicts = git diff --name-only --diff-filter=U
    if ($conflicts) {
        Write-Host 'Solve these conflicts (keep test logging out), git add them, then run with -CheckOnly:'
        $conflicts
        exit 1
    }
}

# Every line that this branch adds on top of the base must be free of test logging.
$pattern = '\[TEMP|RETIRE-WHEN|META[\\/]notes|detaillog|TempLog|templog::|frametiming::|serverstats::|loadlog|BF2_[A-Z_]*_LOG'
$file = ''
$found = @()
git diff -U0 $Base -- Code CMakeLists.txt ':(exclude)Code/BF2/External' | ForEach-Object {
    if ($_.StartsWith('+++ ')) { $file = $_.Substring(4) -replace '^b/', '' }
    elseif ($_.StartsWith('+') -and $_ -match $pattern) { $found += "${file}: $($_.Substring(1).Trim())" }
}

# Build lists must not name a source file that the strip removed.
Get-ChildItem Code\Build\*.cmd | ForEach-Object {
    Select-String -Path $_ -Pattern '"%BF2%\\([^"]+\.(cpp|c))"' -AllMatches | ForEach-Object {
        foreach ($m in $_.Matches) {
            if (-not (Test-Path (Join-Path 'Code\BF2' $m.Groups[1].Value))) { $found += "build list names a missing file: $($m.Groups[1].Value)" }
        }
    }
}

if ($found) {
    Write-Host "FAIL: $($found.Count) line(s) to remove:"
    $found
    exit 1
}
Write-Host 'PASS: no test logging in added lines. Build all targets, then commit.'
