# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Suborno IME Authors

$ErrorActionPreference = 'Stop'
$source = Join-Path $PWD 'scripts/windows/test_desktop_app_typing.ps1'
$tokens=$null; $errors=$null
$ast=[System.Management.Automation.Language.Parser]::ParseFile($source,[ref]$tokens,[ref]$errors)
if($errors.Count){throw "Source parsing failed"}
$functionAst=$ast.Find({param($node) $node -is [System.Management.Automation.Language.FunctionDefinitionAst] -and $node.Name -eq 'Set-LayoutRegistry'},$true)
if(!$functionAst){throw 'Set-LayoutRegistry missing'}
Invoke-Expression $functionAst.Extent.Text
Add-Type 'public static class SubornoPhysicalKeyboard { public static void BroadcastSettingsChanged() {} }'
$script:values=@{}
function New-Item { param($Path,[switch]$Force) }
function New-ItemProperty {
  param($LiteralPath,$Name,$PropertyType,$Value,[switch]$Force)
  $script:values[$Name]=$Value
}
function Get-ItemPropertyValue {
  param($LiteralPath,$Name,$ErrorAction)
  if(!$script:values.ContainsKey($Name)){throw "Property $Name does not exist"}
  $script:values[$Name]
}
function Get-ItemProperty {
  param($LiteralPath,$Name,$ErrorAction)
  [pscustomobject]$script:values
}
function Assert-LayoutRegistry($p) {
  if($script:values.CurrentLayout -ne $p.LayoutId -or $script:values.ImeEnabled -ne 1){throw 'layout/mode mismatch'}
}
$p=@{LayoutId=3}
Set-LayoutRegistry $p
if($script:values.SettingsRevision -ne 1){throw 'first revision must be 1'}
Set-LayoutRegistry $p
if($script:values.SettingsRevision -ne 2){throw 'next revision must be 2'}
$script:values.SettingsRevision=-1
Set-LayoutRegistry $p
if($script:values.SettingsRevision -ne 1){throw 'signed revision wrap must be 1'}
$script:values.SettingsRevision=[long]4294967295
Set-LayoutRegistry $p
if($script:values.SettingsRevision -ne 1){throw 'unsigned revision wrap must be 1'}
'PASS: missing, existing and wrapped revisions; layout and mode retained'
