param(
    [switch]$Bajar,
    [string]$Gpg = 'C:\Program Files\Git\usr\bin\gpg.exe',
    [string]$ClamavKeyFingerprint = '5badca2665ef59dcf8a23d8b707f0db480836771'
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version 2

function Ruta-Msys {
    param([string]$Ruta)
    $norm = $Ruta -replace '\\','/'
    if ($norm -match '^([A-Za-z]):/(.*)') {
        $drive = $matches[1].ToLower()
        $rest  = $matches[2]
        return "/$drive/$rest"
    }
    return $norm
}

$raiz     = Split-Path -Parent $PSScriptRoot
$externos = Join-Path $raiz 'build\externos'
$descargas = Join-Path $externos 'descargas'
@($externos,$descargas) | ForEach-Object { New-Item -ItemType Directory -Force -Path $_ | Out-Null }

$archivos = @(
    [pscustomobject]@{ Nombre = 'clamav-1.4.6.win.x64.zip'; Url = 'https://github.com/Cisco-Talos/clamav/releases/download/clamav-1.4.6/clamav-1.4.6.win.x64.zip'; Sha256 = '57b6fd1d60cd87bafe800f97407ecdef0576d36b3900b8b7abcfbbabe88295fd'; Pgp = $true },
    [pscustomobject]@{ Nombre = 'clamav-1.5.2-legacy-x86.7z'; Url = 'https://oss.netfarm.it/clamav/files/clamav-1.5.2-legacy-x86.7z'; Sha256 = '669a0cce7ad10ebc9c1e91f5151b426a49a7a777c8d2af2cbc58076a39bbedeb'; Pgp = $false },
    [pscustomobject]@{ Nombre = '7z2605-x64.exe'; Url = 'https://github.com/ip7z/7zip/releases/download/26.05/7z2605-x64.exe'; Sha256 = 'fd99e86f57d8f429ef5ed045bf98315af962e2309b0f1ba87a147a44c71647d0'; Pgp = $false },
    [pscustomobject]@{ Nombre = '7z2605.exe'; Url = 'https://github.com/ip7z/7zip/releases/download/26.05/7z2605.exe'; Sha256 = '6435a470fe7c4769962dbed8a60c641ee21401c833ced06077c80e33e7845a5e'; Pgp = $false },
    [pscustomobject]@{ Nombre = '7zr.exe'; Url = 'https://github.com/ip7z/7zip/releases/download/26.05/7zr.exe'; Sha256 = '9bf582b894dfa665f852d7e9112b02290a1c303c2d95a21fcdc41ffcb03143b7'; Pgp = $false }
)

function Invoke-Download {
    param([string]$Url, [string]$Destino)
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
    $ProgressPreference = 'SilentlyContinue'
    Invoke-WebRequest -Uri $Url -OutFile "$Destino.parte" -UseBasicParsing
    Move-Item -Force -LiteralPath "$Destino.parte" -Destination $Destino
}
function Get-FileHashString {
    param([string]$Path)
    (Get-FileHash -Algorithm SHA256 -LiteralPath $Path).Hash.ToLowerInvariant()
}
function Ensure-Gpg {
    if (-not (Test-Path -LiteralPath $Gpg)) {
        $cmd = Get-Command gpg.exe -ErrorAction SilentlyContinue
        if ($cmd) { $script:Gpg = $cmd.Path } else { Write-Host "No se encontró gpg.exe"; exit 3 }
    }
}
function Verify-GpgSignature {
    param([string]$Archivo, [string]$Firma, [string]$ClavePublica, [string]$RingDir)

    $old = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'

    try {
        $importResult = & $Gpg @('--homedir',$RingDir,'--batch','--quiet','--import',$ClavePublica) 2>$null
        $importCode = $LASTEXITCODE
    } catch {
        $ErrorActionPreference = $old
        return 'error'
    }
    if ($importCode -ne 0) {
        $ErrorActionPreference = $old
        return 'error'
    }

    try {
        $verifyResult = & $Gpg @('--homedir',$RingDir,'--batch','--status-fd','1','--verify',$Firma,$Archivo) 2>$null
        $verifyCode = $LASTEXITCODE
    } catch {
        $ErrorActionPreference = $old
        return 'error'
    }
    if ($verifyCode -ne 0) {
        $ErrorActionPreference = $old
        return $false
    }

    $linea = @($verifyResult | Where-Object { $_.StartsWith('[GNUPG:] VALIDSIG ') }) | Select-Object -First 1
    if (-not $linea) {
        $ErrorActionPreference = $old
        return $false
    }
    $campos = $linea -split ' '
    if ($campos.Count -ge 12) { $fp = $campos[11].ToLowerInvariant() } else { $fp = $campos[2].ToLowerInvariant() }

    if ($ClamavKeyFingerprint -eq 'PENDIENTE') {
        Write-Host "Huella de la clave de ClamAV: $fp (anotarla en externos.ps1)"
        $ErrorActionPreference = $old
        return 'pendiente'
    }
    if ($fp -ne $ClamavKeyFingerprint.ToLowerInvariant()) {
        Write-Host "La huella no coincide."
        $ErrorActionPreference = $old
        return $false
    }

    $ErrorActionPreference = $old
    return $true
}

Ensure-Gpg
$pendiente = $false
foreach ($fila in $archivos) {
    $destino = Join-Path $descargas $fila.Nombre
    if (-not (Test-Path -LiteralPath $destino) -and $Bajar) { Invoke-Download -Url $fila.Url -Destino $destino }
    if (-not (Test-Path -LiteralPath $destino)) { Write-Host "Falta $($fila.Nombre) (ejecutar con -Bajar)"; $pendiente = $true; continue }
    $hashActual = Get-FileHashString -Path $destino
    if ($fila.Sha256 -eq 'PENDIENTE') { Write-Host "Huella de $($fila.Nombre): $hashActual (anotarla en externos.ps1)"; $pendiente = $true }
    elseif ($hashActual -ne $fila.Sha256.ToLowerInvariant()) { Remove-Item -LiteralPath $destino -Force; Write-Host "La huella de $($fila.Nombre) no coincide; se borró."; exit 1 }
    if ($fila.Pgp) {
        $firma = "$destino.sig"
        $talos = Join-Path $descargas 'talos.asc'
        if (-not (Test-Path -LiteralPath $firma) -and $Bajar) { Invoke-Download -Url "$($fila.Url).sig" -Destino $firma }
        if (-not (Test-Path -LiteralPath $talos) -and $Bajar) { Invoke-Download -Url 'https://keys.openpgp.org/vks/v1/by-fingerprint/5BADCA2665EF59DCF8A23D8B707F0DB480836771' -Destino $talos }
        if (-not (Test-Path -LiteralPath $firma) -or -not (Test-Path -LiteralPath $talos)) { Write-Host "Falta la firma o la clave de $($fila.Nombre)"; $pendiente = $true; continue }
        $anillo = Join-Path $externos 'gpg'
        New-Item -ItemType Directory -Force -Path $anillo | Out-Null
        $resultado = Verify-GpgSignature `
            -Archivo       (Ruta-Msys $destino) `
            -Firma         (Ruta-Msys $firma) `
            -ClavePublica  (Ruta-Msys $talos) `
            -RingDir       (Ruta-Msys $anillo)

        if ('pendiente' -eq $resultado) { $pendiente = $true }
        elseif ('error' -eq $resultado) { Write-Host "No se pudo verificar la firma de $($fila.Nombre) (no se borró nada)"; exit 1 }
        elseif ($false -eq $resultado) { Remove-Item -LiteralPath $destino -Force; Remove-Item -LiteralPath $firma -Force; Write-Host "La firma de $($fila.Nombre) no es válida."; exit 1 }
    }
}
if (-not $pendiente) {
    . (Join-Path $PSScriptRoot 'xp.ps1')

    $abierto = Join-Path $externos 'abierto'
    $zip = Join-Path $descargas 'clamav-1.4.6.win.x64.zip'
    $destZip = Join-Path $abierto 'clamav-x64'
    if (-not (Test-Path $destZip)) {
        Add-Type -AssemblyName System.IO.Compression.FileSystem
        [IO.Compression.ZipFile]::ExtractToDirectory($zip, $destZip)
    }
    $archivos7z = @(
        @{ Nombre = 'clamav-1.5.2-legacy-x86.7z'; Destino = 'clamav-x86' }
        @{ Nombre = '7z2605-x64.exe';            Destino = '7zip-x64' }
        @{ Nombre = '7z2605.exe';                Destino = '7zip-x86' }
    )
    foreach ($info in $archivos7z) {
        $src = Join-Path $descargas $info.Nombre
        $dst = Join-Path $abierto $info.Destino
        if (-not (Test-Path $dst)) {
            & (Join-Path $descargas '7zr.exe') x $src "-o$dst" -y | Out-Null
            if ($LASTEXITCODE -ne 0) {
                Write-Host "No se pudo abrir $($info.Nombre)"
                exit 1
            }
        }
    }

    $preparar = @(
        [pscustomobject]@{
            Version   = 'moderna'
            Programa  = 'clamav'
            Origen    = Join-Path $abierto 'clamav-x64\clamav-1.4.6.win.x64'
            Archivos  = @(
                'clamscan.exe','freshclam.exe','json-c.dll','libbz2.dll','libclamav.dll',
                'libclammspack.dll','libclamunrar.dll','libclamunrar_iface.dll',
                'libcrypto-3-x64.dll','libcurl.dll','libfreshclam.dll','libssh2.dll',
                'libssl-3-x64.dll','libxml2.dll','nghttp2.dll','pcre2-8.dll',
                'pthreadVC3.dll','vcruntime140.dll'
            )
            Licencias = @('COPYING.txt','COPYING\*')
        },
        [pscustomobject]@{
            Version   = 'moderna'
            Programa  = '7zip'
            Origen    = Join-Path $abierto '7zip-x64'
            Archivos  = @('7z.exe','7z.dll')
            Licencias = @('License.txt')
        },
        [pscustomobject]@{
            Version   = 'clasica'
            Programa  = 'clamav'
            Origen    = Join-Path $abierto 'clamav-x86\clamav-1.5.2-legacy-x86'
            Archivos  = @(
                'clamscan.exe','freshclam.exe','libclamav.dll','libfreshclam.dll',
                'libclamunrar.dll','libclamunrar_iface.dll','curl-ca-bundle.crt',
                'certs\clamav.crt'
            )
            Licencias = @('copyright\*')
        },
        [pscustomobject]@{
            Version   = 'clasica'
            Programa  = '7zip'
            Origen    = Join-Path $abierto '7zip-x86'
            Archivos  = @('7z.exe','7z.dll')
            Licencias = @('License.txt')
        }
    )

    foreach ($fila in $preparar) {
        $destino   = Join-Path $externos "$($fila.Version)\$($fila.Programa)"
        $licencias = Join-Path $externos "$($fila.Version)\licencias\$($fila.Programa)"
        foreach ($path in $destino,$licencias) {
            if (Test-Path $path) {
                Remove-Item -LiteralPath $path -Recurse -Force
            }
            New-Item -Path $path -ItemType Directory -Force | Out-Null
        }
        foreach ($rel in $fila.Archivos) {
            $src = Join-Path $fila.Origen $rel
            $dst = Join-Path $destino $rel
            $dstDir = Split-Path -Parent $dst
            if (-not (Test-Path $src)) {
                Write-Host "Falta $rel en $($fila.Origen)"
                exit 1
            }
            if (-not (Test-Path $dstDir)) {
                New-Item -Path $dstDir -ItemType Directory -Force | Out-Null
            }
            Copy-Item -LiteralPath $src -Destination $dst
        }
        foreach ($pat in $fila.Licencias) {
            Copy-Item -Path (Join-Path $fila.Origen $pat) -Destination $licencias -Recurse -Force
        }
    }

    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $vsPath  = & $vswhere -products * -latest -property installationPath
    $msvcDir = Get-ChildItem (Join-Path $vsPath 'VC\Tools\MSVC') -Directory |
               Sort-Object Name -Descending | Select-Object -First 1
    $dumpbin = Join-Path $msvcDir.FullName 'bin\Hostx64\x64\dumpbin.exe'

    $clasicaRoot = Join-Path $externos 'clasica'
    foreach ($prog in 'clamav','7zip') {
        $folder = Join-Path $clasicaRoot $prog
        $binarios = Get-ChildItem -Path $folder -Include *.exe,*.dll -Recurse -File
        foreach ($bin in $binarios) {
            $full = $bin.FullName
            $hdr = & $dumpbin /nologo /headers $full
            $subLine = $hdr | Where-Object { $_ -match 'subsystem version' } | Select-Object -First 1
            if ($subLine -match '(\d+\.\d+) subsystem version') {
                $ver = [version]$Matches[1]
                if ($ver -gt [version]'5.01') {
                    Write-Host "$($bin.Name): versión de subsystem $ver > 5.01"
                    exit 1
                }
            }
            $deps = & $dumpbin /nologo /dependents $full
            foreach ($ln in $deps) {
                if ($ln -match '^\s+(\S+\.dll)\s*$') {
                    $dll = $Matches[1].ToLower()
                    $enXP = $dllDeXP -contains $dll
                    $esExcepcion = $dll -in @('msvcrt.dll','ntdll.dll','wintrust.dll')
                    $existeLocal = Test-Path (Join-Path $folder $dll)
                    if (-not ($enXP -or $esExcepcion -or $existeLocal)) {
                        Write-Host "$($bin.Name): dependencia no permitida $dll"
                        exit 1
                    }
                }
            }
            $imps = & $dumpbin /nologo /imports $full
            foreach ($ln in $imps) {
                if ($ln -match '^\s+[0-9A-F]+\s+(\w+)\s*$') {
                    $func = $Matches[1]
                    if ($soloDesdeVista -contains $func) {
                        Write-Host "$($bin.Name): función no compatible con XP $func"
                        exit 1
                    }
                }
            }
        }
    }
    Write-Host 'ClamAV y 7-Zip de la clásica: marcados para XP y sin funciones que XP no tiene'

    $rutaHuellas = Join-Path $raiz 'src\common\antivirus\huellas.cpp'
    function Get-HashBytes {
        param([string]$Path)
        $hash = Get-FileHash -Path $Path -Algorithm SHA256
        $hex  = $hash.Hash.ToLowerInvariant()
        $bytes = for ($i = 0; $i -lt $hex.Length; $i += 2) {
            '0x{0}' -f $hex.Substring($i,2)
        }
        return $bytes
    }
    function Arreglo-De {
        param(
            [string]$nombre,
            [object[]]$entradas
        )
        $sb = New-Object System.Text.StringBuilder
        $null = $sb.AppendLine("constexpr HuellaFija $nombre[] = {")
        foreach ($e in $entradas) {
            $null = $sb.Append('    {L"')
            $null = $sb.Append($e.Archivo)
            $null = $sb.Append('", {')
            for ($i = 0; $i -lt $e.Bytes.Count; $i++) {
                if ($i % 16 -eq 0 -and $i -gt 0) {
                    $null = $sb.AppendLine()
                    $null = $sb.Append('        ')
                }
                $sep = if ($i -eq $e.Bytes.Count - 1) { '' } else { ', ' }
                $null = $sb.Append($e.Bytes[$i] + $sep)
            }
            $null = $sb.AppendLine('}},')
        }
        $null = $sb.Append('};')
        return $sb.ToString()
    }
    $tabla = @{ moderna = @(); clasica = @() }
    foreach ($fila in $preparar) {
        foreach ($rel in $fila.Archivos) {
            $entry = [pscustomobject]@{
                Version   = $fila.Version
                Programa  = $fila.Programa
                Archivo   = $rel.Replace('\', '\\')
                Bytes     = Get-HashBytes -Path (Join-Path $fila.Origen $rel)
            }
            $tabla[$fila.Version] += $entry
        }
    }
    $sb = New-Object System.Text.StringBuilder
    $null = $sb.AppendLine('#include "common/antivirus/antivirus.h"')
    $null = $sb.AppendLine()
    $null = $sb.AppendLine('namespace ventrik::antivirus {')
    $null = $sb.AppendLine('namespace {')
    $null = $sb.AppendLine('#if defined(VENTRIK_MODERNA)')
    $null = $sb.AppendLine('constexpr std::string_view kVersionClamav = "1.4.6";')
    $null = $sb.AppendLine( (Arreglo-De 'kClamav' ($tabla['moderna'] | Where-Object { $_.Programa -eq 'clamav' })) )
    $null = $sb.AppendLine( (Arreglo-De 'k7zip'  ($tabla['moderna'] | Where-Object { $_.Programa -eq '7zip'  })) )
    $null = $sb.AppendLine('#else')
    $null = $sb.AppendLine('constexpr std::string_view kVersionClamav = "1.5.2";')
    $null = $sb.AppendLine( (Arreglo-De 'kClamav' ($tabla['clasica'] | Where-Object { $_.Programa -eq 'clamav' })) )
    $null = $sb.AppendLine( (Arreglo-De 'k7zip'  ($tabla['clasica'] | Where-Object { $_.Programa -eq '7zip'  })) )
    $null = $sb.AppendLine('#endif')
    $null = $sb.AppendLine('}')
    $null = $sb.AppendLine()
    $null = $sb.AppendLine('gsl::span<const HuellaFija> huellas_de_clamav() { return kClamav; }')
    $null = $sb.AppendLine()
    $null = $sb.AppendLine('gsl::span<const HuellaFija> huellas_de_7zip() { return k7zip; }')
    $null = $sb.AppendLine()
    $null = $sb.AppendLine('std::string_view version_de_clamav() { return kVersionClamav; }')
    $null = $sb.AppendLine()
    $null = $sb.AppendLine('}')
    $textoNuevo = $sb.ToString()
    $textoViejo = if (Test-Path $rutaHuellas) { [IO.File]::ReadAllText($rutaHuellas) } else { '' }
    if ($textoNuevo -ne $textoViejo) {
        [IO.File]::WriteAllText($rutaHuellas,$textoNuevo,[Text.UTF8Encoding]::new($false))
        Write-Host 'huellas.cpp actualizado'
    }
    else {
        Write-Host 'huellas.cpp sin cambios'
    }
}
if ($pendiente) { exit 2 } else { Write-Host 'Externos: todo verificado'; exit 0 }
