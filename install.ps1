# SPDX-License-Identifier: GPL-2.0-or-later
# Installer for Wireshark TUI (wstui) on Windows (x86_64).
# NOTE: Prebuilt Windows release bundles are planned for a future release once
# verified on Windows CI. Until then, pass -FromFile with a locally built
# archive or build from source (see README.md).

param(
    [string]$Version = $(if ($env:WIRESHARK_TUI_VERSION) { $env:WIRESHARK_TUI_VERSION } else { "latest" }),
    [string]$InstallDir = $(if ($env:WIRESHARK_TUI_INSTALL_DIR) { $env:WIRESHARK_TUI_INSTALL_DIR } else { Join-Path $env:LOCALAPPDATA "Programs\wstui" }),
    [string]$FromFile = "",
    [switch]$InsecureSkipVerify,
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

$TmpDir = Join-Path ([System.IO.Path]::GetTempPath()) ("wstui-install-" + [System.Guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Path $TmpDir | Out-Null

try {
    if ($FromFile) {
        if (-not (Test-Path $FromFile)) {
            throw "Local bundle not found: $FromFile"
        }
        $ZipPath = $FromFile
        Write-Host "Installing wstui from local bundle: $ZipPath"
    } else {
        if ($Version -eq "latest") {
            Write-Host "Resolving latest release from github.com/$Repo..."
            $release = Invoke-RestMethod -Uri "https://api.github.com/repos/$Repo/releases/latest" -Headers @{ "User-Agent" = "wstui-installer" }
            $Version = $release.tag_name
        }

        $ArchiveName = "wstui-$Version-windows-x86_64.zip"
        $BaseUrl = "https://github.com/$Repo/releases/download/$Version"
        $ZipPath = Join-Path $TmpDir $ArchiveName
        Write-Host "Downloading $ArchiveName..."
        try {
            Invoke-WebRequest -Uri "$BaseUrl/$ArchiveName" -OutFile $ZipPath
        } catch {
            throw "Prebuilt Windows release archive '$ArchiveName' is not available for $Version. Please build from source: https://github.com/$Repo#building-from-source-out-of-tree"
        }

        if (-not $InsecureSkipVerify) {
            Write-Host "Verifying SHA-256 checksum..."
            $SumsPath = Join-Path $TmpDir "SHA256SUMS.txt"
            Invoke-WebRequest -Uri "$BaseUrl/SHA256SUMS.txt" -OutFile $SumsPath
            $line = Select-String -Path $SumsPath -Pattern ("(?:\s|^)" + [regex]::Escape($ArchiveName) + "$") | Select-Object -First 1
            if (-not $line) {
                throw "No SHA-256 entry found for $ArchiveName in SHA256SUMS.txt (pass -InsecureSkipVerify to bypass)"
            }
            $expected = ($line.Line -split '\s+')[0].ToLowerInvariant()
            $actual = (Get-FileHash -Path $ZipPath -Algorithm SHA256).Hash.ToLowerInvariant()
            if ($actual -ne $expected) {
                throw "SHA-256 mismatch for $ArchiveName (expected $expected, got $actual)"
            }
            Write-Host "Verified SHA-256 checksum."
        } else {
            Write-Warning "Skipping SHA-256 checksum verification (-InsecureSkipVerify)."
        }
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

    $ParentDir = Split-Path -Parent $InstallDir
    New-Item -ItemType Directory -Path $ParentDir -Force | Out-Null
    $StageTarget = "$InstallDir.new.$PID"
    if (Test-Path $StageTarget) {
        Remove-Item -Recurse -Force $StageTarget
    }
    Move-Item -Path $BundleRoot -Destination $StageTarget
    if (Test-Path $InstallDir) {
        Remove-Item -Recurse -Force $InstallDir
    }
    Move-Item -Path $StageTarget -Destination $InstallDir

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
