param(
    [Parameter(Mandatory = $true)]
    [string] $RttLog,
    [string] $OutDir = ""
)

$ErrorActionPreference = "Stop"

$ProjectRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
if ([string]::IsNullOrWhiteSpace($OutDir)) {
    $OutDir = Join-Path $ProjectRoot "Debug\model_eval_report"
}
if (-not (Test-Path -LiteralPath $RttLog)) {
    throw "RTT log not found: $RttLog"
}

[System.IO.Directory]::CreateDirectory($OutDir) | Out-Null

$heads = @("tai", "zhi", "coating", "fissure", "toothmark")
$labelNames = @{
    tai = @("white", "light_yellow", "yellow")
    zhi = @("dark", "light", "regular")
    coating = @("greasy", "greasy_thick", "non_greasy")
    fissure = @("none", "light", "severe")
    toothmark = @("none", "light", "severe")
}

$rows = New-Object System.Collections.Generic.List[object]
foreach ($line in Get-Content -LiteralPath $RttLog) {
    if (-not $line.StartsWith("MODEL_EVAL_ROW,")) {
        continue
    }

    $p = $line.Split(",")
    if ($p.Count -lt 32) {
        continue
    }

    $rows.Add([pscustomobject]@{
        idx = [int]$p[1]
        id = $p[2]
        exp_tai = [int]$p[3]
        exp_zhi = [int]$p[4]
        exp_coating = [int]$p[5]
        exp_fissure = [int]$p[6]
        exp_toothmark = [int]$p[7]
        pred_tai = [int]$p[8]
        pred_zhi = [int]$p[9]
        pred_coating = [int]$p[10]
        pred_fissure = [int]$p[11]
        pred_toothmark = [int]$p[12]
        raw_tai_0 = [int]$p[13]
        raw_tai_1 = [int]$p[14]
        raw_tai_2 = [int]$p[15]
        raw_zhi_0 = [int]$p[16]
        raw_zhi_1 = [int]$p[17]
        raw_zhi_2 = [int]$p[18]
        raw_coating_0 = [int]$p[19]
        raw_coating_1 = [int]$p[20]
        raw_coating_2 = [int]$p[21]
        raw_fissure_0 = [int]$p[22]
        raw_fissure_1 = [int]$p[23]
        raw_fissure_2 = [int]$p[24]
        raw_toothmark_0 = [int]$p[25]
        raw_toothmark_1 = [int]$p[26]
        raw_toothmark_2 = [int]$p[27]
        ret = [int]$p[28]
        cycles = [uint32]$p[29]
        match_mask = [int]$p[30]
        exact_match = [int]$p[31]
    })
}

if ($rows.Count -eq 0) {
    throw "No MODEL_EVAL_ROW lines found in $RttLog"
}

$sampleCsv = Join-Path $OutDir "sample_results.csv"
$rows | Sort-Object idx | Export-Csv -LiteralPath $sampleCsv -NoTypeInformation -Encoding UTF8

$summary = [ordered]@{
    sample_count = $rows.Count
    exact_match_count = @($rows | Where-Object { $_.exact_match -eq 1 }).Count
    exact_match_accuracy = 0.0
    run_error_count = @($rows | Where-Object { $_.ret -ne 0 }).Count
    cycles_avg = 0
    cycles_p95 = 0
    cycles_max = 0
    heads = [ordered]@{}
}

$summary.exact_match_accuracy = [Math]::Round($summary.exact_match_count / [double]$rows.Count, 6)
$validCycles = @($rows | Where-Object { $_.ret -eq 0 } | ForEach-Object { [double]$_.cycles } | Sort-Object)
if ($validCycles.Count -gt 0) {
    $summary.cycles_avg = [Math]::Round(($validCycles | Measure-Object -Average).Average, 2)
    $p95Index = [Math]::Min($validCycles.Count - 1, [Math]::Ceiling($validCycles.Count * 0.95) - 1)
    $summary.cycles_p95 = [uint32]$validCycles[$p95Index]
    $summary.cycles_max = [uint32]($validCycles | Select-Object -Last 1)
}

$confusionRows = New-Object System.Collections.Generic.List[object]
foreach ($head in $heads) {
    $correct = 0
    $expProp = "exp_$head"
    $predProp = "pred_$head"
    foreach ($row in $rows) {
        if ($row.$expProp -eq $row.$predProp) {
            $correct++
        }
        $exp = $row.$expProp
        $pred = $row.$predProp
        $confusionRows.Add([pscustomobject]@{
            head = $head
            expected = $exp
            expected_label = $(if ($exp -ge 0 -and $exp -lt 3) { $labelNames[$head][$exp] } else { "invalid" })
            predicted = $pred
            predicted_label = $(if ($pred -ge 0 -and $pred -lt 3) { $labelNames[$head][$pred] } else { "invalid" })
            count = 1
        })
    }

    $summary.heads[$head] = [ordered]@{
        correct = $correct
        accuracy = [Math]::Round($correct / [double]$rows.Count, 6)
    }
}

$confusionPath = Join-Path $OutDir "confusion_matrices.csv"
$confusionRows |
    Group-Object head, expected, expected_label, predicted, predicted_label |
    ForEach-Object {
        $parts = $_.Name.Split(", ")
        [pscustomobject]@{
            head = $parts[0]
            expected = $parts[1]
            expected_label = $parts[2]
            predicted = $parts[3]
            predicted_label = $parts[4]
            count = $_.Count
        }
    } |
    Sort-Object head, expected, predicted |
    Export-Csv -LiteralPath $confusionPath -NoTypeInformation -Encoding UTF8

$failedPath = Join-Path $OutDir "failed_samples.csv"
$rows |
    Where-Object { ($_.ret -ne 0) -or ($_.exact_match -ne 1) } |
    Sort-Object idx |
    Export-Csv -LiteralPath $failedPath -NoTypeInformation -Encoding UTF8

$summaryPath = Join-Path $OutDir "eval_summary.json"
($summary | ConvertTo-Json -Depth 6) | Set-Content -LiteralPath $summaryPath -Encoding UTF8

$reportPath = Join-Path $OutDir "eval_report.md"
$lines = New-Object System.Collections.Generic.List[string]
$lines.Add("# Tongue MCU OSPI Model Evaluation")
$lines.Add("")
$lines.Add("- Samples: $($rows.Count)")
$lines.Add("- Exact match: $($summary.exact_match_count) / $($rows.Count) ($([Math]::Round($summary.exact_match_accuracy * 100, 2))%)")
$lines.Add("- Run errors: $($summary.run_error_count)")
$lines.Add("- Cycles avg/p95/max: $($summary.cycles_avg) / $($summary.cycles_p95) / $($summary.cycles_max)")
$lines.Add("")
$lines.Add("| Head | Correct | Accuracy |")
$lines.Add("|---|---:|---:|")
foreach ($head in $heads) {
    $acc = [Math]::Round($summary.heads[$head].accuracy * 100, 2)
    $lines.Add("| $head | $($summary.heads[$head].correct) / $($rows.Count) | $acc% |")
}
$lines.Add("")
$lines.Add("Generated files:")
$lines.Add("- sample_results.csv")
$lines.Add("- confusion_matrices.csv")
$lines.Add("- failed_samples.csv")
$lines.Add("- eval_summary.json")
$lines | Set-Content -LiteralPath $reportPath -Encoding UTF8

Write-Host "wrote: $reportPath"
Write-Host "wrote: $summaryPath"
Write-Host "wrote: $confusionPath"
Write-Host "wrote: $failedPath"
