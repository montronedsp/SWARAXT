# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
$ErrorActionPreference = 'Stop'
$root = Split-Path (Split-Path -Parent $PSScriptRoot) -Parent
$packager = Join-Path $root 'scripts/package-windows.ps1'
$tokens = $null
$parseErrors = $null
$ast = [System.Management.Automation.Language.Parser]::ParseFile($packager, [ref]$tokens, [ref]$parseErrors)
if ($parseErrors) { throw ($parseErrors | Out-String) }
$validator = $ast.Find({
    param($node)
    $node -is [System.Management.Automation.Language.FunctionDefinitionAst] -and
        $node.Name -eq 'Assert-PackageDocumentation'
}, $false)
if ($null -eq $validator) { throw 'Missing package documentation validator' }
. ([scriptblock]::Create($validator.Extent.Text))

$readme = Get-Content -Raw (Join-Path $root 'packaging/windows/README.txt')
$version = ([regex]::Match((Get-Content -Raw (Join-Path $root 'CMakeLists.txt')),
    '(?m)^project\(SwaraXT VERSION ([0-9]+\.[0-9]+\.[0-9]+) ')).Groups[1].Value
if (-not $version) { throw 'Missing CMake project version' }

$directory = Join-Path ([IO.Path]::GetTempPath()) ('swara-package-test-' + [guid]::NewGuid())
New-Item -ItemType Directory $directory | Out-Null
try {
    $file = Join-Path $directory 'README.txt'
    $lf = $readme.Replace("`r`n", "`n")
    foreach ($contents in @($lf, $lf.Replace("`n", "`r`n"))) {
        [IO.File]::WriteAllText($file, $contents)
        Assert-PackageDocumentation $directory $version
    }
    $firstNewline = $lf.IndexOf("`n")
    $body = $lf.Substring($firstNewline)
    foreach ($wrong in @('1.3.3', $version.Replace('.', 'x'), ($version + '0'))) {
        [IO.File]::WriteAllText($file, ('Swara XT ' + $wrong + $body))
        $rejected = $false
        try { Assert-PackageDocumentation $directory $version }
        catch {
            if ($_.Exception.Message -ne 'Package README version or source repository is incorrect') { throw }
            $rejected = $true
        }
        if (-not $rejected) { throw "Accepted incorrect README version $wrong" }
    }
    Write-Host 'Windows package README accepts the CMake version with LF and CRLF and rejects three incorrect versions.'
}
finally {
    Remove-Item -LiteralPath $directory -Recurse -Force
}
