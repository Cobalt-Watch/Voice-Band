# flash_otafix.ps1 - Flash bootloader OTAFIX sur Seeed XIAO nRF52840 Sense
# Usage : brancher le Xiao en mode NORMAL (pas UF2), puis lancer ce script.

$ErrorActionPreference = "Stop"

$NRFUTIL  = "$PSScriptRoot\adafruit-nrfutil.exe"
$ZIP      = "$PSScriptRoot\xiao_nrf52840_ble_sense_bootloader-0.9.2-OTAFIX2.2-BP1.3_s140_7.3.0.zip"
$BAUDRATE = 115200

if (-not (Test-Path $NRFUTIL)) {
    Write-Host ""
    Write-Host "ERREUR : adafruit-nrfutil.exe introuvable." -ForegroundColor Red
    Write-Host "         Placez-le dans le meme dossier que ce script." -ForegroundColor Red
    Write-Host ""
    Read-Host "Appuyez sur ENTREE pour quitter"
    exit 1
}

if (-not (Test-Path $ZIP)) {
    Write-Host ""
    Write-Host "ERREUR : fichier ZIP bootloader introuvable :" -ForegroundColor Red
    Write-Host "         $ZIP" -ForegroundColor Red
    Write-Host "         Placez-le dans le meme dossier que ce script." -ForegroundColor Red
    Write-Host ""
    Read-Host "Appuyez sur ENTREE pour quitter"
    exit 1
}

function Get-XiaoPort {
    $candidates = @()
    $devices = Get-PnpDevice -Class Ports -Status OK -ErrorAction SilentlyContinue |
               Where-Object { $_.FriendlyName -match "COM\d+" }
    foreach ($dev in $devices) {
        $name = $dev.FriendlyName
        if ($name -match "USB Serial|nRF52|Adafruit|XIAO|Seeed|USB|serie|serial") {
            $port = [regex]::Match($name, "COM\d+").Value
            if ($port) { $candidates += $port }
        }
    }
    return $candidates
}

Clear-Host
Write-Host "============================================================" -ForegroundColor Cyan
Write-Host "  Flash bootloader OTAFIX - Seeed XIAO nRF52840 Sense" -ForegroundColor Cyan
Write-Host "============================================================" -ForegroundColor Cyan
Write-Host ""
Write-Host "  Bootloader : OTAFIX 0.9.2 + S140 7.3.0"
Write-Host "  Fichier    : $(Split-Path $ZIP -Leaf)"
Write-Host ""
Write-Host "------------------------------------------------------------"
Write-Host ""

$continuer = $true
while ($continuer) {

    Write-Host "Branchez le Xiao en mode NORMAL (pas de double-reset)," -ForegroundColor Yellow
    Write-Host "puis appuyez sur ENTREE pour detecter le port..." -ForegroundColor Yellow
    Write-Host "(Q pour quitter)" -ForegroundColor DarkGray
    Write-Host ""

    $key = Read-Host ">"
    if ($key -match "^[qQ]$") { $continuer = $false; break }

    $ports = @(Get-XiaoPort)

    if ($ports.Count -eq 0) {
        Write-Host ""
        Write-Host "Aucun port detecte." -ForegroundColor Red
        Write-Host "Verifiez que le Xiao est branche en mode NORMAL (pas UF2)." -ForegroundColor Red
        Write-Host ""
        continue
    }

    if ($ports.Count -eq 1) {
        $selectedPort = $ports[0]
        Write-Host "  Port detecte : $selectedPort" -ForegroundColor Green
    } else {
        Write-Host "  Plusieurs ports detectes :" -ForegroundColor Yellow
        for ($i = 0; $i -lt $ports.Count; $i++) {
            Write-Host "    [$($i+1)] $($ports[$i])"
        }
        $choice = Read-Host "  Choisissez le numero"
        $idx = [int]$choice - 1
        if ($idx -lt 0 -or $idx -ge $ports.Count) {
            Write-Host "Choix invalide." -ForegroundColor Red
            continue
        }
        $selectedPort = $ports[$idx]
    }

    Write-Host ""
    Write-Host "------------------------------------------------------------"
    Write-Host "  Flash en cours sur $selectedPort..." -ForegroundColor Cyan
    Write-Host "  (ne debranchez pas le Xiao)" -ForegroundColor DarkGray
    Write-Host "------------------------------------------------------------"
    Write-Host ""

    try {
        & $NRFUTIL --verbose dfu serial --singlebank --touch 1200 --package $ZIP -p $selectedPort -b $BAUDRATE

        if ($LASTEXITCODE -eq 0) {
            Write-Host ""
            Write-Host "============================================================" -ForegroundColor Green
            Write-Host "  SUCCES - Bootloader OTAFIX installe." -ForegroundColor Green
            Write-Host "  Double-reset pour verifier INFO_UF2.TXT." -ForegroundColor Green
            Write-Host "============================================================" -ForegroundColor Green
        } else {
            Write-Host ""
            Write-Host "ECHEC (code $LASTEXITCODE) - verifiez la connexion." -ForegroundColor Red
        }
    } catch {
        Write-Host ""
        Write-Host "ERREUR : $_" -ForegroundColor Red
    }

    Write-Host ""
    Write-Host "------------------------------------------------------------"
    Write-Host "  Flasher une autre unite ? (ENTREE = oui, Q = quitter)"
    Write-Host ""
}

Write-Host ""
Write-Host "Termine." -ForegroundColor Cyan
Write-Host ""