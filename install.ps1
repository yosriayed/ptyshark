# SPDX-License-Identifier: GPL-2.0-or-later
# Installer for ptyshark on Windows (x86_64).
# NOTE: Prebuilt Windows release bundles are planned for a future release once
# verified on Windows CI. Until then, pass -FromFile with a locally built
# archive or build from source (see README.md).

param(
    [string]$Version = $(if ($env:PTYSHARK_VERSION) { $env:PTYSHARK_VERSION } else { "latest" }),
    [string]$InstallDir = $(if ($env:PTYSHARK_INSTALL_DIR) { $env:PTYSHARK_INSTALL_DIR } else { Join-Path $env:LOCALAPPDATA "Programs\ptyshark" }),
    [string]$FromFile = "",
    [switch]$Force,
    [switch]$InsecureSkipVerify,
    [switch]$Uninstall
)

$ErrorActionPreference = "Stop"
[System.Net.ServicePointManager]::SecurityProtocol = [System.Net.ServicePointManager]::SecurityProtocol -bor [System.Net.SecurityProtocolType]::Tls12
$Repo = if ($env:PTYSHARK_REPO) { $env:PTYSHARK_REPO } else { "yosriayed/ptyshark" }

if ($Repo -notmatch '^[0-9A-Za-z._-]+/[0-9A-Za-z._-]+$' -or $Repo.Contains('..')) {
    throw "Invalid repository slug '$Repo' (expected owner/repo)."
}

function Assert-ValidVersionTag([string]$Tag) {
    if ([string]::IsNullOrWhiteSpace($Tag) -or $Tag -notmatch '^[0-9A-Za-z._+-]+$' -or $Tag.Contains('..')) {
        throw "Invalid release version tag '$Tag'."
    }
}
Assert-ValidVersionTag $Version

if ([string]::IsNullOrWhiteSpace($InstallDir)) {
    throw "InstallDir must not be empty."
}
$InstallDir = [System.IO.Path]::GetFullPath($InstallDir)
$RootPath = [System.IO.Path]::GetPathRoot($InstallDir)
if ($InstallDir.Length -gt $RootPath.Length) {
    $InstallDir = $InstallDir.TrimEnd('\', '/')
}
if ($InstallDir -ieq $RootPath.TrimEnd('\', '/') -or $InstallDir -ieq $RootPath) {
    throw "Refusing unsafe InstallDir '$InstallDir' (cannot be a drive or UNC root)."
}

$ForbiddenDirs = @(
    $env:SystemRoot,
    $env:ProgramFiles,
    ${env:ProgramFiles(x86)},
    $env:ProgramData,
    $env:USERPROFILE,
    $env:LOCALAPPDATA,
    $env:APPDATA,
    $(if ($env:LOCALAPPDATA) { Join-Path $env:LOCALAPPDATA "Programs" } else { $null })
) | Where-Object { -not [string]::IsNullOrWhiteSpace($_) } | ForEach-Object {
    [System.IO.Path]::GetFullPath($_).TrimEnd('\', '/')
}
if ($ForbiddenDirs -contains $InstallDir) {
    throw "Refusing unsafe shared directory '$InstallDir'. Pass a dedicated subdirectory such as '$env:LOCALAPPDATA\Programs\ptyshark'."
}

function Get-RawUserPath {
    $regKey = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey("Environment", $false)
    if (-not $regKey) { return "" }
    try {
        $val = $regKey.GetValue("Path", "", [Microsoft.Win32.RegistryValueOptions]::DoNotExpandEnvironmentNames)
        return $(if ($null -ne $val) { [string]$val } else { "" })
    } finally {
        $regKey.Dispose()
    }
}

function Set-RawUserPath([string]$NewPath) {
    $regKey = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey("Environment", $true)
    if (-not $regKey) {
        $regKey = [Microsoft.Win32.Registry]::CurrentUser.CreateSubKey("Environment")
    }
    try {
        $regKey.SetValue("Path", $NewPath, [Microsoft.Win32.RegistryValueKind]::ExpandString)
    } finally {
        $regKey.Dispose()
    }
}

if ($Uninstall) {
    if (Test-Path -LiteralPath $InstallDir) {
        $hasRootExe = Test-Path -LiteralPath (Join-Path $InstallDir "ptyshark.exe")
        $hasBinExe = Test-Path -LiteralPath (Join-Path $InstallDir "bin\ptyshark.exe")
        if (-not $hasRootExe -and -not $hasBinExe) {
            throw "Refusing to remove '$InstallDir': does not look like a ptyshark installation (missing ptyshark.exe)."
        }
        Write-Host "Removing $InstallDir..."
        Remove-Item -LiteralPath $InstallDir -Recurse -Force
    }
    $InstallBinDir = Join-Path $InstallDir "bin"
    $rawPath = Get-RawUserPath
    if ($rawPath) {
        $parts = @($rawPath -split ';' | Where-Object { $_ -ne "" })
        $filtered = @($parts | Where-Object {
            $norm = $_.Trim().TrimEnd('\', '/')
            ($norm -ine $InstallDir) -and ($norm -ine $InstallBinDir)
        })
        if ($filtered.Count -ne $parts.Count) {
            Set-RawUserPath ($filtered -join ';')
            Write-Host "Removed ptyshark from user PATH."
        }
    }
    Write-Host "ptyshark uninstalled."
    exit 0
}

if (Test-Path -LiteralPath $InstallDir) {
    $existingItems = @(Get-ChildItem -LiteralPath $InstallDir -Force -ErrorAction SilentlyContinue)
    $hasRootExe = Test-Path -LiteralPath (Join-Path $InstallDir "ptyshark.exe")
    $hasBinExe = Test-Path -LiteralPath (Join-Path $InstallDir "bin\ptyshark.exe")
    $hasQtConf = Test-Path -LiteralPath (Join-Path $InstallDir "bin\qt.conf")
    if ($existingItems.Count -gt 0 -and -not $hasRootExe -and -not $hasBinExe -and -not $hasQtConf -and -not $Force) {
        throw "Refusing to overwrite non-empty directory '$InstallDir' that does not look like an existing ptyshark installation (pass -Force to override)."
    }
}

function Expand-SafeZipArchive([string]$ArchivePath, [string]$DestinationDir) {
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $destFull = [System.IO.Path]::GetFullPath($DestinationDir)
    if (-not $destFull.EndsWith([System.IO.Path]::DirectorySeparatorChar)) {
        $destFull += [System.IO.Path]::DirectorySeparatorChar
    }
    New-Item -ItemType Directory -Path $DestinationDir -Force | Out-Null
    $zip = [System.IO.Compression.ZipFile]::OpenRead($ArchivePath)
    try {
        foreach ($entry in $zip.Entries) {
            $targetPath = [System.IO.Path]::GetFullPath((Join-Path $DestinationDir $entry.FullName))
            if (-not $targetPath.StartsWith($destFull, [System.StringComparison]::OrdinalIgnoreCase)) {
                throw "Refusing archive entry outside extraction directory (Zip-Slip): $($entry.FullName)"
            }
            if ([string]::IsNullOrEmpty($entry.Name)) {
                New-Item -ItemType Directory -Path $targetPath -Force | Out-Null
            } else {
                $targetParent = Split-Path -Parent $targetPath
                if (-not [string]::IsNullOrEmpty($targetParent)) {
                    New-Item -ItemType Directory -Path $targetParent -Force | Out-Null
                }
                [System.IO.Compression.ZipFileExtensions]::ExtractToFile($entry, $targetPath, $true)
            }
        }
    } finally {
        $zip.Dispose()
    }
}

$TmpDir = Join-Path ([System.IO.Path]::GetTempPath()) ("ptyshark-install-" + [System.Guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Path $TmpDir | Out-Null
$StageTarget = $null
$BackupDir = $null

try {
    if ($FromFile) {
        if (-not (Test-Path -LiteralPath $FromFile)) {
            throw "Local bundle not found: $FromFile"
        }
        $ZipPath = (Resolve-Path -LiteralPath $FromFile).Path
        Write-Host "Installing ptyshark from local bundle: $ZipPath"
    } else {
        if ($Version -eq "latest") {
            Write-Host "Resolving latest release from github.com/$Repo..."
            $req = [System.Net.HttpWebRequest]::Create("https://github.com/$Repo/releases/latest")
            $req.Method = "HEAD"
            $req.AllowAutoRedirect = $true
            $req.UserAgent = "ptyshark-installer"
            $resp = $req.GetResponse()
            try {
                $finalUri = $resp.ResponseUri.AbsoluteUri
            } finally {
                $resp.Close()
            }
            $Version = ($finalUri.TrimEnd('/') -split '/')[-1]
            if ([string]::IsNullOrWhiteSpace($Version) -or $Version -eq "latest" -or $Version -eq "releases") {
                throw "Could not resolve latest release tag for $Repo; pass -Version <tag>."
            }
            Assert-ValidVersionTag $Version
        }

        $BaseUrl = "https://github.com/$Repo/releases/download/$Version"
        $SumsPath = Join-Path $TmpDir "SHA256SUMS.txt"
        $ArchiveName = ""
        $expected = ""

        $sumsDownloaded = $false
        try {
            Invoke-WebRequest -UseBasicParsing -Uri "$BaseUrl/SHA256SUMS.txt" -OutFile $SumsPath
            $sumsDownloaded = $true
        } catch {
            if (-not $InsecureSkipVerify) {
                throw "Could not download SHA256SUMS.txt for $Version (pass -InsecureSkipVerify to bypass)."
            }
        }

        if ($sumsDownloaded) {
            $verEsc = [regex]::Escape($Version)
            $wsPattern = "^\s*([0-9a-fA-F]{64})\s+\*?(ptyshark-" + $verEsc + "-ws[0-9A-Za-z._-]+-windows-x86_64\.zip)\s*$"
            $legacyPattern = "^\s*([0-9a-fA-F]{64})\s+\*?(ptyshark-" + $verEsc + "-windows-x86_64\.zip)\s*$"
            $matchInfo = Select-String -Path $SumsPath -Pattern $wsPattern | Select-Object -First 1
            if (-not $matchInfo) {
                $matchInfo = Select-String -Path $SumsPath -Pattern $legacyPattern | Select-Object -First 1
            }
            if ($matchInfo) {
                $expected = $matchInfo.Matches[0].Groups[1].Value.ToLowerInvariant()
                $ArchiveName = $matchInfo.Matches[0].Groups[2].Value
            } elseif (-not $InsecureSkipVerify) {
                throw "No Windows release archive entry found for $Version in SHA256SUMS.txt (pass -InsecureSkipVerify to bypass)."
            }
        }

        if ([string]::IsNullOrWhiteSpace($ArchiveName)) {
            $ArchiveName = "ptyshark-$Version-windows-x86_64.zip"
        }

        $ZipPath = Join-Path $TmpDir $ArchiveName
        Write-Host "Downloading $ArchiveName..."
        try {
            Invoke-WebRequest -UseBasicParsing -Uri "$BaseUrl/$ArchiveName" -OutFile $ZipPath
        } catch {
            throw "Prebuilt Windows release archive '$ArchiveName' is not available for $Version. Please build from source: https://github.com/$Repo#building-from-source"
        }

        if (-not $InsecureSkipVerify) {
            Write-Host "Verifying SHA-256 checksum..."
            $actual = (Get-FileHash -LiteralPath $ZipPath -Algorithm SHA256).Hash.ToLowerInvariant()
            if ($actual -ne $expected) {
                throw "SHA-256 mismatch for $ArchiveName (expected $expected, got $actual)"
            }
            Write-Host "Verified SHA-256 checksum."
        } else {
            Write-Warning "Skipping SHA-256 checksum verification (-InsecureSkipVerify)."
        }
    }

    $ExtractDir = Join-Path $TmpDir "extract"
    Expand-SafeZipArchive -ArchivePath $ZipPath -DestinationDir $ExtractDir

    $BundleRoot = $null
    $UseBinSubdir = $false
    if (Test-Path -LiteralPath (Join-Path $ExtractDir "bin\ptyshark.exe")) {
        $BundleRoot = $ExtractDir
        $UseBinSubdir = $true
    } elseif (Test-Path -LiteralPath (Join-Path $ExtractDir "ptyshark.exe")) {
        $BundleRoot = $ExtractDir
    } else {
        foreach ($sub in (Get-ChildItem -LiteralPath $ExtractDir -Directory)) {
            if (Test-Path -LiteralPath (Join-Path $sub.FullName "bin\ptyshark.exe")) {
                $BundleRoot = $sub.FullName
                $UseBinSubdir = $true
                break
            }
            if (Test-Path -LiteralPath (Join-Path $sub.FullName "ptyshark.exe")) {
                $BundleRoot = $sub.FullName
                break
            }
        }
    }
    if (-not $BundleRoot) {
        throw "Archive did not contain ptyshark.exe (or bin\ptyshark.exe)"
    }

    $ParentDir = Split-Path -Parent $InstallDir
    $BaseName = Split-Path -Leaf $InstallDir
    New-Item -ItemType Directory -Path $ParentDir -Force | Out-Null
    $StageTarget = Join-Path $ParentDir (".$BaseName.new.$PID")
    $BackupDir = Join-Path $ParentDir (".$BaseName.old.$PID")
    if (Test-Path -LiteralPath $StageTarget) {
        Remove-Item -LiteralPath $StageTarget -Recurse -Force
    }
    if (Test-Path -LiteralPath $BackupDir) {
        Remove-Item -LiteralPath $BackupDir -Recurse -Force
    }
    Move-Item -LiteralPath $BundleRoot -Destination $StageTarget
    if (Test-Path -LiteralPath $InstallDir) {
        Move-Item -LiteralPath $InstallDir -Destination $BackupDir
    }
    Move-Item -LiteralPath $StageTarget -Destination $InstallDir
    $StageTarget = $null
    if (Test-Path -LiteralPath $BackupDir) {
        Remove-Item -LiteralPath $BackupDir -Recurse -Force
        $BackupDir = $null
    }

    $PathEntry = if ($UseBinSubdir) { Join-Path $InstallDir "bin" } else { $InstallDir }
    $rawPath = Get-RawUserPath
    $parts = @($rawPath -split ';' | Where-Object { $_ -ne "" })
    $normalizedParts = @($parts | ForEach-Object { $_.Trim().TrimEnd('\', '/') })
    if ($normalizedParts -notcontains $PathEntry) {
        Set-RawUserPath (($parts + $PathEntry) -join ';')
        Write-Host "Added $PathEntry to user PATH (restart your terminal to pick it up)."
    }

    Write-Host ""
    Write-Host "Installed ptyshark to $InstallDir"
    Write-Host "Run 'ptyshark --version' to verify. (Install Npcap for live packet capture.)"
} finally {
    if ($StageTarget -and (Test-Path -LiteralPath $StageTarget)) {
        Remove-Item -LiteralPath $StageTarget -Recurse -Force -ErrorAction SilentlyContinue
    }
    if ($BackupDir -and (Test-Path -LiteralPath $BackupDir)) {
        if (-not (Test-Path -LiteralPath $InstallDir)) {
            Move-Item -LiteralPath $BackupDir -Destination $InstallDir -ErrorAction SilentlyContinue
        } else {
            Remove-Item -LiteralPath $BackupDir -Recurse -Force -ErrorAction SilentlyContinue
        }
    }
    if (Test-Path -LiteralPath $TmpDir) {
        Remove-Item -LiteralPath $TmpDir -Recurse -Force
    }
}
