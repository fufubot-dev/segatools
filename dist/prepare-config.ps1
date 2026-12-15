param(
    [string] $ConfigPath = ".\segatools.ini",
    [switch] $Debug
)

$ErrorActionPreference = "Stop"
$script:ScriptRoot = if ($PSScriptRoot) { $PSScriptRoot } else { Split-Path -Parent $MyInvocation.MyCommand.Path }

function Get-ScriptPath {
    param([string] $ChildPath)

    return Join-Path $script:ScriptRoot $ChildPath
}

function Get-AbsoluteConfigPath {
    param([string] $Path)

    if ([string]::IsNullOrWhiteSpace($Path)) {
        return [System.IO.Path]::GetFullPath((Get-ScriptPath "segatools.ini"))
    }

    if ([System.IO.Path]::IsPathRooted($Path)) {
        return [System.IO.Path]::GetFullPath($Path)
    }

    return [System.IO.Path]::GetFullPath((Get-ScriptPath $Path))
}

function Parse-IniFile {
    param([string] $Path)

    $result = [ordered] @{}

    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) {
        return $result
    }

    $section = $null

    foreach ($rawLine in Get-Content -LiteralPath $Path) {
        $line = $rawLine.Trim()

        if ($line.Length -eq 0 -or $line.StartsWith(";") -or $line.StartsWith("#")) {
            continue
        }

        if ($line.StartsWith("[") -and $line.EndsWith("]")) {
            $section = $line.Substring(1, $line.Length - 2).Trim()

            if (-not $result.Contains($section)) {
                $result[$section] = [ordered] @{}
            }

            continue
        }

        if ($null -eq $section) {
            continue
        }

        $equals = $rawLine.IndexOf("=")

        if ($equals -lt 0) {
            continue
        }

        $key = $rawLine.Substring(0, $equals).Trim()

        if ([string]::IsNullOrWhiteSpace($key) -or $key.StartsWith(";") -or $key.StartsWith("#")) {
            continue
        }

        $value = $rawLine.Substring($equals + 1).Trim()

        if (-not $result.Contains($section)) {
            $result[$section] = [ordered] @{}
        }

        $result[$section][$key] = $value
    }

    return $result
}

function Show-ConfigQuestion {
    param([string] $Message)

    Add-Type -AssemblyName System.Windows.Forms | Out-Null
    return [System.Windows.Forms.MessageBox]::Show($Message, "Segatools", 4, 32)
}

function Test-IsChineseUi {
    $candidates = @()

    try {
        $candidates += [System.Globalization.CultureInfo]::CurrentUICulture.Name
    } catch {
    }

    try {
        $candidates += [System.Globalization.CultureInfo]::InstalledUICulture.Name
    } catch {
    }

    foreach ($cultureName in $candidates) {
        if (-not [string]::IsNullOrWhiteSpace($cultureName) -and $cultureName.ToLowerInvariant().Contains("zh")) {
            return $true
        }
    }

    return $false
}

function Get-LocalizedText {
    param(
        [string] $Chinese,
        [string] $English
    )

    if (Test-IsChineseUi) {
        return $Chinese
    }

    return $English
}

function Write-EffectiveConfig {
    param([System.Collections.IDictionary] $Data)

    Write-Host (Get-LocalizedText "当前实际生效的配置：" "Effective configuration:")

    foreach ($section in $Data.Keys) {
        Write-Host ("[{0}]" -f $section)

        foreach ($key in $Data[$section].Keys) {
            Write-Host ("{0}={1}" -f $key, $Data[$section][$key])
        }

        Write-Host ""
    }
}

function Merge-IniData {
    param(
        [System.Collections.IDictionary] $BaseData,
        [System.Collections.IDictionary] $OverrideData
    )

    $merged = [ordered] @{}

    if ($null -ne $BaseData) {
        foreach ($section in $BaseData.Keys) {
            $merged[$section] = [ordered] @{}

            foreach ($key in $BaseData[$section].Keys) {
                $merged[$section][$key] = $BaseData[$section][$key]
            }
        }
    }

    if ($null -ne $OverrideData) {
        foreach ($section in $OverrideData.Keys) {
            if (-not $merged.Contains($section)) {
                $merged[$section] = [ordered] @{}
            }

            foreach ($key in $OverrideData[$section].Keys) {
                $merged[$section][$key] = $OverrideData[$section][$key]
            }
        }
    }

    return $merged
}

function Write-IniOverrides {
    param(
        [System.Collections.IDictionary] $Data,
        [string] $Path
    )

    if ($null -eq $Data) {
        return
    }

    $signature = @"
using System;
using System.Runtime.InteropServices;

public static class IniNative {
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    public static extern bool WritePrivateProfileString(string section, string key, string value, string fileName);
}
"@

    if (-not ("IniNative" -as [type])) {
        Add-Type -TypeDefinition $signature | Out-Null
    }

    foreach ($section in $Data.Keys) {
        foreach ($key in $Data[$section].Keys) {
            [IniNative]::WritePrivateProfileString($section, $key, [string] $Data[$section][$key], $Path) | Out-Null
        }
    }

    [IniNative]::WritePrivateProfileString($null, $null, $null, $Path) | Out-Null
}

function Write-MergedConfig {
    param(
        [string] $ExamplePath,
        [string] $CustomPath,
        [string] $ConfigPath,
        [System.Collections.IDictionary] $CustomData
    )

    $parent = Split-Path -Parent $ConfigPath

    if (-not [string]::IsNullOrWhiteSpace($parent) -and -not (Test-Path -LiteralPath $parent -PathType Container)) {
        New-Item -ItemType Directory -Path $parent -Force | Out-Null
    }

    $tempPath = Join-Path $parent (".segatools.ini.tmp." + [System.Diagnostics.Process]::GetCurrentProcess().Id)

    Copy-Item -LiteralPath $ExamplePath -Destination $tempPath -Force
    Write-IniOverrides -Data $CustomData -Path $tempPath
    Move-Item -LiteralPath $tempPath -Destination $ConfigPath -Force
}

function Ensure-CustomFileExists {
    param([string] $Path)

    $parent = Split-Path -Parent $Path

    if (-not [string]::IsNullOrWhiteSpace($parent) -and -not (Test-Path -LiteralPath $parent -PathType Container)) {
        New-Item -ItemType Directory -Path $parent -Force | Out-Null
    }

    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) {
        New-Item -ItemType File -Path $Path -Force | Out-Null
    }
}

function Prompt-ConfigFix {
    param(
        [string] $Reason,
        [string] $CustomPath
    )

    $configToolPath = Get-ScriptPath "config.html"

    if (Test-Path -LiteralPath $configToolPath -PathType Leaf) {
        $message = Get-LocalizedText ($Reason + [Environment]::NewLine + [Environment]::NewLine + "是否打开配置工具？") ($Reason + [Environment]::NewLine + [Environment]::NewLine + "Open the configuration tool now?")

        if ((Show-ConfigQuestion $message) -eq [System.Windows.Forms.DialogResult]::Yes) {
            Start-Process $configToolPath | Out-Null
        }

        return
    }

    $message = Get-LocalizedText ($Reason + [Environment]::NewLine + [Environment]::NewLine + "是否创建并编辑 " + $CustomPath + "？") ($Reason + [Environment]::NewLine + [Environment]::NewLine + "Create and edit " + $CustomPath + " now?")

    if ((Show-ConfigQuestion $message) -eq [System.Windows.Forms.DialogResult]::Yes) {
        Ensure-CustomFileExists $CustomPath
        Start-Process notepad.exe -ArgumentList $CustomPath | Out-Null
    }
}

function Test-ConfigInvalid {
    param([System.Collections.IDictionary] $Config)

    $keychipId = $null
    $dnsDefault = $null

    if ($Config.Contains("keychip") -and $Config["keychip"].Contains("id")) {
        $keychipId = $Config["keychip"]["id"]
    }

    if ($Config.Contains("dns") -and $Config["dns"].Contains("default")) {
        $dnsDefault = $Config["dns"]["default"]
    }

    return [string]::IsNullOrWhiteSpace($keychipId) `
        -or $keychipId -eq "A69E-01A88888888" `
        -or [string]::IsNullOrWhiteSpace($dnsDefault) `
        -or $dnsDefault -eq "127.0.0.1"
}

$configPath = Get-AbsoluteConfigPath $ConfigPath
$configDir = Split-Path -Parent $configPath
$examplePath = Join-Path $configDir "segatools.example.ini"
$customPath = Join-Path $configDir "segatools_custom.ini"
$customExists = Test-Path -LiteralPath $customPath -PathType Leaf
$exampleExists = Test-Path -LiteralPath $examplePath -PathType Leaf
$effective = $null

if (-not $exampleExists) {
    $message = Get-LocalizedText (
        "未找到默认模板：" + $examplePath + "。"
    ) (
        "Default template not found: " + $examplePath + "."
    )
    Prompt-ConfigFix -Reason $message -CustomPath $customPath
    exit 1
}

$baseConfig = Parse-IniFile $examplePath
$customConfig = [ordered] @{}

if ($customExists) {
    $customConfig = Parse-IniFile $customPath
}

$effective = Merge-IniData $baseConfig $customConfig
Write-MergedConfig -ExamplePath $examplePath -CustomPath $customPath -ConfigPath $configPath -CustomData $customConfig


if ($Debug -and $null -ne $effective) {
    Write-EffectiveConfig $effective
}

if (Test-ConfigInvalid $effective) {
    $message = Get-LocalizedText ("检测到默认或无效配置！" + [Environment]::NewLine + "请修改 " + $configPath + " 中的 [keychip] id 和 [dns] default。") ("Default or invalid configuration detected!" + [Environment]::NewLine + "Please modify [keychip] id and [dns] default in " + $configPath + ".")
    Prompt-ConfigFix -Reason $message -CustomPath $customPath
    exit 1
}

exit 0
