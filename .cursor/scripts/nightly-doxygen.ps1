<#
.SYNOPSIS
    用 Cursor CLI 调 doxygen-agent 给有改动的头文件写 Doxygen 注释，再生成 HTML/CHM 文档。

.DESCRIPTION
    - 扫描 source/ 下各自研模块的 Include/（排除 External、dependencies 与构建目录）。
    - 每个头文件的指纹 = 去掉注释后的「头文件 + 同名 .inl + 对应 .cpp」哈希，记录在
      $StateDir\fingerprints.json。只处理指纹缺失或变化的头文件；只改注释不会触发重新处理。
    - 从未处理过的头文件统一重写注释；处理过但代码有变化的头文件只更新不符或缺失的注释。
    - 待处理头文件按目录分组、每批最多 -SplitThreshold 个，每批起一个独立 agent 会话；
      批次成功才写入指纹，失败的下次重试。到 -Deadline 时间点不再开始新批次。
    - 有批次成功、或 doc/api/html 不存在、或指定 -ForceDocs 时，调用
      .cursor/skills/doxygen-generate-docs/scripts/generate-docs.ps1 生成文档。
#>
param(
    [string]$RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path,
    [string]$StateDir = (Join-Path $env:LOCALAPPDATA 'Tiny3D\nightly-doxygen'),
    [string]$Deadline = '08:00',
    [int]$SplitThreshold = 30,
    [int]$BatchTimeoutMinutes = 60,
    [string]$Model = '',
    [switch]$Force,
    [switch]$ForceDocs,
    [switch]$SkipComments,
    [switch]$SkipDocs,
    [switch]$DryRun
)

$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [Text.Encoding]::UTF8
$OutputEncoding = [Text.Encoding]::UTF8

$env:Path = [Environment]::GetEnvironmentVariable('Path', 'Machine') + ';' +
            [Environment]::GetEnvironmentVariable('Path', 'User')

New-Item -ItemType Directory -Force -Path $StateDir | Out-Null
$logDir = Join-Path $StateDir 'logs'
New-Item -ItemType Directory -Force -Path $logDir | Out-Null
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$runLog = Join-Path $logDir "run-$stamp.log"
$fingerprintFile = Join-Path $StateDir 'fingerprints.json'
$legacyProgressFile = Join-Path $StateDir 'progress.txt'

function Write-Log([string]$msg) {
    $line = "[{0}] {1}" -f (Get-Date -Format 'yyyy-MM-dd HH:mm:ss'), $msg
    Write-Host $line
    Add-Content -Path $runLog -Value $line -Encoding UTF8
}

$now = Get-Date
$deadlineTime = [datetime]::ParseExact($Deadline, 'HH:mm', $null)
$deadlineTime = $now.Date.Add($deadlineTime.TimeOfDay)
if ($deadlineTime -le $now) { $deadlineTime = $deadlineTime.AddDays(1) }

$excludePattern = '\\(External|dependencies|vs2019[^\\]*|nmake|bin|lib|\.cxx|Android|Projects|CMakeFiles)(\\|$)'
$headerExt = @('*.h', '*.hpp', '*.hxx', '*.hh', '*.inl')
$sourceExt = @('.cpp', '.cc', '.cxx', '.mm')

function Get-RelPath([string]$path) {
    return $path.Substring($RepoRoot.Length).TrimStart('\').Replace('\', '/')
}

function Get-IncludeDirs {
    return @(Get-ChildItem -Path (Join-Path $RepoRoot 'source') -Directory -Recurse -Filter 'Include' |
        Where-Object { $_.FullName -notmatch $excludePattern } |
        Sort-Object FullName)
}

function Get-Headers([string]$dir, [switch]$TopOnly) {
    if ($TopOnly) {
        return @(Get-ChildItem -Path (Join-Path $dir '*') -Include $headerExt -File -ErrorAction SilentlyContinue)
    }
    return @(Get-ChildItem -Path $dir -Recurse -Include $headerExt -File -ErrorAction SilentlyContinue)
}

function Remove-Comments([string]$text) {
    $text = $text -replace "`r", ''
    $text = $text -replace '(?s)/\*.*?\*/', ''
    return ($text -split "`n" | ForEach-Object { ($_ -replace '//.*$', '').Trim() } | Where-Object { $_ -ne '' }) -join "`n"
}

$sha1 = [Security.Cryptography.SHA1]::Create()
function Get-CodeHash([string]$path) {
    $code = Remove-Comments ([IO.File]::ReadAllText($path))
    return [BitConverter]::ToString($sha1.ComputeHash([Text.Encoding]::UTF8.GetBytes($code))).Replace('-', '')
}

# 模块 Source/ 下按文件名（不含扩展名）建索引，用于头文件找不到同路径 .cpp 时兜底。
$sourceIndexCache = @{}
function Get-SourceIndex([string]$moduleDir) {
    if (-not $sourceIndexCache.ContainsKey($moduleDir)) {
        $index = @{}
        $srcDir = Join-Path $moduleDir 'Source'
        if (Test-Path $srcDir) {
            Get-ChildItem -Path $srcDir -Recurse -File | Where-Object { $sourceExt -contains $_.Extension } | ForEach-Object {
                if (-not $index.ContainsKey($_.BaseName)) { $index[$_.BaseName] = New-Object System.Collections.Generic.List[string] }
                $index[$_.BaseName].Add($_.FullName)
            }
        }
        $sourceIndexCache[$moduleDir] = $index
    }
    return $sourceIndexCache[$moduleDir]
}

function Get-Fingerprint($header, $includeDir) {
    $moduleDir = Split-Path -Parent $includeDir
    $relDir = (Split-Path -Parent $header.FullName).Substring($includeDir.Length).TrimStart('\')
    $files = New-Object System.Collections.Generic.List[string]
    $files.Add($header.FullName)

    $inl = [IO.Path]::ChangeExtension($header.FullName, '.inl')
    if ($header.Extension -ne '.inl' -and (Test-Path $inl)) { $files.Add($inl) }

    $paired = @()
    foreach ($ext in $sourceExt) {
        $candidate = Join-Path (Join-Path (Join-Path $moduleDir 'Source') $relDir) ($header.BaseName + $ext)
        if (Test-Path $candidate) { $paired += $candidate }
    }
    if ($paired.Count -eq 0) {
        $index = Get-SourceIndex $moduleDir
        if ($index.ContainsKey($header.BaseName)) { $paired = @($index[$header.BaseName]) }
    }
    $paired | Sort-Object | ForEach-Object { $files.Add($_) }

    return (($files | ForEach-Object { Get-CodeHash $_ }) -join ':')
}

function Get-AllHeaders {
    $result = New-Object System.Collections.Generic.List[object]
    foreach ($inc in (Get-IncludeDirs)) {
        foreach ($h in (Get-Headers $inc.FullName | Sort-Object FullName)) {
            $relToInc = $h.FullName.Substring($inc.FullName.Length).TrimStart('\')
            $group = if ($relToInc.Contains('\')) { Join-Path $inc.FullName ($relToInc.Split('\')[0]) } else { $inc.FullName }
            $result.Add([pscustomobject]@{
                Rel         = Get-RelPath $h.FullName
                File        = $h
                IncludeDir  = $inc.FullName
                Group       = Get-RelPath $group
                Fingerprint = $null
            })
        }
    }
    return $result
}

function Read-Fingerprints {
    $map = @{}
    if (Test-Path $fingerprintFile) {
        $obj = Get-Content $fingerprintFile -Raw -Encoding UTF8 | ConvertFrom-Json
        foreach ($p in $obj.PSObject.Properties) { $map[$p.Name] = $p.Value }
    }
    return $map
}

function Save-Fingerprints($map) {
    $ordered = [ordered]@{}
    foreach ($k in ($map.Keys | Sort-Object)) { $ordered[$k] = $map[$k] }
    $tmp = "$fingerprintFile.tmp"
    $ordered | ConvertTo-Json | Set-Content -Path $tmp -Encoding UTF8
    Move-Item -Path $tmp -Destination $fingerprintFile -Force
}

# 旧版按「批次 Id」记录进度（progress.txt），迁移为逐文件指纹，已完成批次不重做。
function Convert-LegacyProgress($headers, $map) {
    if (-not (Test-Path $legacyProgressFile)) { return }
    $ids = @(Get-Content $legacyProgressFile -Encoding UTF8 | Where-Object { $_ })
    $count = 0
    foreach ($id in $ids) {
        if ($id -match '^(.*)/\*#(\d+)$') {
            $incDir = $Matches[1]; $chunk = [int]$Matches[2]
            $top = @($headers | Where-Object { $_.Group -eq $incDir } | Sort-Object { $_.File.Name })
            $selected = @($top | Select-Object -Skip (($chunk - 1) * 30) -First 30)
        } else {
            $selected = @($headers | Where-Object { $_.Rel.StartsWith("$id/") })
        }
        foreach ($h in $selected) { $map[$h.Rel] = $h.Fingerprint; $count++ }
    }
    if ($DryRun) {
        Write-Log "Legacy progress would migrate: $($ids.Count) batches -> $count header fingerprints (dry run, not saved)."
        return
    }
    Save-Fingerprints $map
    Move-Item -Path $legacyProgressFile -Destination "$legacyProgressFile.migrated" -Force
    Write-Log "Migrated legacy progress: $($ids.Count) batches -> $count header fingerprints."
}

function Get-Batches($pendingHeaders) {
    $batches = New-Object System.Collections.Generic.List[object]
    $groups = foreach ($byInclude in ($pendingHeaders | Group-Object { "$($_.Mode)|$(Get-RelPath $_.IncludeDir)" })) {
        if ($byInclude.Count -le $SplitThreshold) {
            foreach ($h in $byInclude.Group) { $h.Group = Get-RelPath $h.IncludeDir }
            $byInclude
        } else {
            $byInclude.Group | Group-Object { "$($_.Mode)|$($_.Group)" }
        }
    }
    foreach ($g in ($groups | Sort-Object Name)) {
        $items = @($g.Group)
        $chunks = [Math]::Ceiling($items.Count / $SplitThreshold)
        for ($i = 0; $i -lt $items.Count; $i += $SplitThreshold) {
            $chunk = @($items[$i..([Math]::Min($i + $SplitThreshold, $items.Count) - 1)])
            $id = $items[0].Group
            if ($chunks -gt 1) { $id += "#$([int]($i / $SplitThreshold) + 1)" }
            $batches.Add([pscustomobject]@{ Id = $id; Mode = $items[0].Mode; Headers = $chunk })
        }
    }
    return $batches
}

function Get-AgentCommand {
    $cmd = Get-Command agent -ErrorAction SilentlyContinue
    if (-not $cmd) {
        $fallback = Join-Path $env:LOCALAPPDATA 'cursor-agent\agent.ps1'
        if (Test-Path $fallback) { return $fallback }
        throw 'Cursor CLI (agent) not found. Install: https://cursor.com/cli'
    }
    return $cmd.Source
}

# Windows PowerShell 5 下，外部命令写 stderr 时若 ErrorActionPreference=Stop 会直接终止整个脚本，
# 因此 agent 放在独立作业里以 Continue 运行，stderr 一并写入批次日志。
function Invoke-AgentBatch([string]$agent, [string[]]$agentArgs, [string]$batchLog, [int]$timeoutMinutes) {
    $startedAt = Get-Date
    $job = Start-Job -ArgumentList $agent, $agentArgs, $batchLog, $RepoRoot -ScriptBlock {
        param($agent, $agentArgs, $batchLog, $repoRoot)
        $ErrorActionPreference = 'Continue'
        [Console]::OutputEncoding = [Text.Encoding]::UTF8
        $OutputEncoding = [Text.Encoding]::UTF8
        Set-Location $repoRoot
        & $agent @agentArgs *>&1 | ForEach-Object { "$_" } | Out-File -FilePath $batchLog -Encoding UTF8
        $LASTEXITCODE
    }

    if (Wait-Job $job -Timeout ($timeoutMinutes * 60)) {
        $code = Receive-Job $job -ErrorAction SilentlyContinue | Select-Object -Last 1
        Remove-Job $job -Force
        if ($null -eq $code) { return -1 }
        return [int]$code
    }

    Stop-Job $job
    Remove-Job $job -Force
    Get-CimInstance Win32_Process -Filter "Name = 'node.exe'" |
        Where-Object { $_.CommandLine -match 'cursor-agent' -and $_.CreationDate -ge $startedAt } |
        ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }
    return 'timeout'
}

function New-Prompt($batch) {
    $targets = ($batch.Headers | ForEach-Object { "- $($_.Rel)" }) -join "`n"
    if ($batch.Mode -eq 'rewrite') {
        $mode = '- 模式：统一重写这些头文件中已有的 Doxygen 注释，缺失的补齐。'
    } else {
        $mode = @'
- 模式：增量更新。这些头文件之前已整理过注释，之后头文件或对应实现的代码发生了变化。
  逐个 API 对照当前实现：与实现不符的注释改正，新增或缺失的补齐，仍然准确的注释保持原样不要改写。
'@
    }
    return @"
这是无人值守的批处理任务，不会有人回答问题：范围已确定，不要提问，直接开工。

请使用 doxygen-agent 子代理（定义见 .cursor/agents/doxygen-agent.md）为以下头文件编写 Doxygen 注释，只处理列出的文件：
$targets

要求：
$mode
- 严格遵守 doxygen-agent 与 .cursor/skills/doxygen-core-api/SKILL.md 的约束：先读实现再写、禁止臆造、只改注释。
- 不要修改任何非注释代码，不要执行 git commit / push，不要生成 HTML/CHM。
- 若当前环境无法调用子代理，则由你自己按 .cursor/agents/doxygen-agent.md 的全部规则完成同样的工作。
- 结束时按 doxygen-agent 规定的「## Doxygen 结果」格式输出回报。
"@
}

Write-Log "Repo     = $RepoRoot"
Write-Log "StateDir = $StateDir"
Write-Log "Deadline = $deadlineTime"

$succeeded = 0

if (-not $SkipComments) {
    Push-Location $RepoRoot
    try {
        $headers = Get-AllHeaders
        foreach ($h in $headers) { $h.Fingerprint = Get-Fingerprint $h.File $h.IncludeDir }

        $fingerprints = Read-Fingerprints
        Convert-LegacyProgress $headers $fingerprints

        $pending = New-Object System.Collections.Generic.List[object]
        foreach ($h in $headers) {
            $known = $fingerprints.ContainsKey($h.Rel)
            if (-not $Force -and $known -and $fingerprints[$h.Rel] -eq $h.Fingerprint) { continue }
            $h | Add-Member -NotePropertyName Mode -NotePropertyValue $(if ($known -and -not $Force) { 'update' } else { 'rewrite' }) -Force
            $pending.Add($h)
        }

        $batches = @(Get-Batches $pending)
        $rewriteCount = @($pending | Where-Object { $_.Mode -eq 'rewrite' }).Count
        Write-Log ("Headers: total {0}, pending {1} (rewrite {2}, update {3}), batches {4}" -f `
            $headers.Count, $pending.Count, $rewriteCount, ($pending.Count - $rewriteCount), $batches.Count)

        if ($batches.Count -gt 0) { $agent = Get-AgentCommand }

        foreach ($batch in $batches) {
            if ((Get-Date) -ge $deadlineTime) {
                Write-Log 'Deadline reached; remaining headers will be picked up next run.'
                break
            }
            Write-Log "==> Batch [$($batch.Mode)]: $($batch.Id) ($($batch.Headers.Count) headers)"
            if ($DryRun) { continue }

            $batchLog = Join-Path $logDir ("batch-$stamp-" + ($batch.Id -replace '[\\/:*?"<>|#]', '_') + '.log')
            $agentArgs = @('-p', '--force', '--trust', '--output-format', 'text', '--workspace', $RepoRoot)
            if ($Model) { $agentArgs += @('--model', $Model) }
            $agentArgs += (New-Prompt $batch)

            try {
                $code = Invoke-AgentBatch $agent $agentArgs $batchLog $BatchTimeoutMinutes
            } catch {
                $code = "exception: $($_.Exception.Message)"
            }
            if ($code -is [int] -and $code -eq 0) {
                foreach ($h in $batch.Headers) { $fingerprints[$h.Rel] = Get-Fingerprint $h.File $h.IncludeDir }
                Save-Fingerprints $fingerprints
                $succeeded++
                Write-Log "    OK  (log: $batchLog)"
            } else {
                Write-Log "    FAILED result=$code (log: $batchLog)"
                if ((Test-Path $batchLog) -and (Select-String -Path $batchLog -Pattern 'Not logged in|Authentication required' -Quiet)) {
                    Write-Log 'Cursor CLI is not logged in; run `agent login` once interactively. Aborting comments step.'
                    break
                }
            }
        }
    } catch {
        Write-Log "Comments step aborted: $($_.Exception.Message)"
    } finally {
        Pop-Location
    }
}

$docsIndex = Join-Path $RepoRoot 'doc\api\html\index.html'
if (-not $SkipDocs -and -not $DryRun -and ($ForceDocs -or $succeeded -gt 0 -or -not (Test-Path $docsIndex))) {
    Write-Log '==> Generating Doxygen HTML/CHM'
    $gen = Join-Path $RepoRoot '.cursor\skills\doxygen-generate-docs\scripts\generate-docs.ps1'
    $genLog = Join-Path $logDir "docs-$stamp.log"
    Push-Location $RepoRoot
    $ErrorActionPreference = 'Continue'
    try {
        & powershell -NoProfile -ExecutionPolicy Bypass -File $gen *>&1 | ForEach-Object { "$_" } | Out-File -FilePath $genLog -Encoding UTF8
        Write-Log "    generate-docs exit=$LASTEXITCODE (log: $genLog)"
    } catch {
        Write-Log "    generate-docs exception: $($_.Exception.Message) (log: $genLog)"
    } finally {
        $ErrorActionPreference = 'Stop'
        Pop-Location
    }
} elseif (-not $SkipDocs -and -not $DryRun) {
    Write-Log 'No header was processed; docs are up to date, skipping generation (use -ForceDocs to regenerate).'
}

Write-Log 'Done.'
