# SPDX-License-Identifier: GPL-2.0-or-later
# Installer for Wireshark TUI (wstui) on Windows (x86_64).
# Usage:
#   irm https://raw.githubusercontent.com/yosriayed/wireshark-tui/main/install.ps1 | iex

param(
    [string]$Version = $(if ($env:WIRESHARK_TUI_VERSION) { $env:WIRESHARK_TUI_VERSION } else { "latest" }),
    [string]$InstallDir = $(if ($env:WIRESHARK_TUI_INSTALL_DIR) { $env:WIRESHARK_TUI_INSTALL_DIR } else { Join-Path $env:LOCALAPPDATA "Programs\wstui" }),
    [switch]$Uninstall
)

$ErrorActionPreference = "Stop"
$Repo = if ($env:WIRESHARK_TUI_REPO) { $env:WIRESHARK_TUI_REPO } else { "yosriayed/wireshark-tui" }

if ($Uninstall) {
    Write-Host "Removing $InstallDir..."
    if (Test-Path $InstallDir) {
        Remove-Item -Recurse -Force $InstallDir
    }
    Write-Host "wstui uninstalled. You may remove '$InstallDir' from your user PATH if desired."
    exit 0
}

if ($Version -eq "latest") {
    Write-Host "Resolving latest release from github.com/$Repo..."
    $release = Invoke-RestMethod -Uri "https://api.github.com/repos/$Repo/releases/latest" -Headers @{ "User-Agent" = "wstui-installer" }
    $Version = $release.tag_name
}

$ArchiveName = "wstui-$Version-windows-x86_64.zip"
$BaseUrl = "https://github.com/$Repo/releases/download/$Version"
$TmpDir = Join-Path ([System.IO.Path]::GetTempPath()) ("wstui-install-" + [System.Guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Path $TmpDir | Out-Null

try {
    $ZipPath = Join-Path $TmpDir $ArchiveName
    Write-Host "Downloading $ArchiveName..."
    Invoke-WebRequest -Uri "$BaseUrl/$ArchiveName" -OutFile $ZipPath

    $SumsPath = Join-Path $TmpDir "SHA256SUMS.txt"
    try {
        Invoke-WebRequest -Uri "$BaseUrl/SHA256SUMS.txt" -OutFile $SumsPath
        $line = Select-String -Path $SumsPath -Pattern ([regex]::Escape($ArchiveName)) | Select-Object -First 1
        if ($line) {
            $expected = ($line.Line -split '\s+')[0].ToLowerInvariant()
            $actual = (Get-FileHash -Path $ZipPath -Algorithm SHA256).Hash.ToLowerInvariant()
            if ($actual -ne $expected) {
                throw "SHA-256 mismatch for $ArchiveName (expected $expected, got $actual)"
            }
            Write-Host "Verified SHA-256 checksum."
        }
    } catch {
        if ($_.Exception.Message -like "SHA-256 mismatch*") { throw }
    }

    $ExtractDir = Join-Path $TmpDir "extract"
    Expand-Archive -Path $ZipPath -DestinationPath $ExtractDir -Force

    $BundleRoot = $ExtractDir
    if (-not (Test-Path (Join-Path $BundleRoot "wstui.exe"))) {
        $sub = Get-ChildItem -Path $ExtractDir -Directory | Select-Object -First 1
        if ($sub -and (Test-Path (Join-Path $sub.FullName "wstui.exe"))) {
            $BundleRoot = $sub.FullName
        }
    }
    if (-not (Test-Path (Join-Path $BundleRoot "wstui.exe"))) {
        throw "Archive did not contain wstui.exe"
    }

    if (Test-Path $InstallDir) {
        Remove-Item -Recurse -Force $InstallDir
    }
    New-Item -ItemType Directory -Path (Split-Path -Parent $InstallDir) -Force | Out-Null
    Move-Item -Path $BundleRoot -Destination $InstallDir

    $userPath = [Environment]::GetEnvironmentVariable("Path", "User")
    if (-not $userPath) { $userPath = "" }
    $parts = $userPath -split ';' | Where-Object { $_ -ne "" }
    if ($parts -notcontains $InstallDir) {
        [Environment]::SetEnvironmentVariable("Path", ($parts + $InstallDir) -join ';', "User")
        Write-Host "Added $InstallDir to user PATH (restart your terminal to pick it up)."
    }

    Write-Host ""
    Write-Host "Installed wstui to $InstallDir"
    Write-Host "Run 'wstui --version' to verify. (Install Npcap for live packet capture.)"
} finally {
    if (Test-Path $TmpDir) {
        Remove-Item -Recurse -Force $TmpDir
    }
}
