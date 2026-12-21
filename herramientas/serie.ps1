# Arranca una imagen en Dolphin (modo Triforce) con una carpeta de usuario propia y saca capturas cada N segundos.
# Solo toca el Dolphin que abre él (no los de otras sesiones). Ej.:
#   serie.ps1 -bin mkdd-prueba.bin -nombre a -cada 10 -n 12 -dolphin C:\Dolphin\Dolphin.exe -usuario .\dolphin-user
# -keep: no borra la copia de la DIMM de la prueba anterior (para probar que la tarjeta se recupera)
# -abierto: deja Dolphin abierto al acabar
param([string]$bin, [string]$nombre, [int]$cada = 15, [int]$n = 8, [string]$dolphin, [string]$usuario,
      [string]$capturas = (Join-Path $PSScriptRoot 'cap'), [switch]$keep, [switch]$abierto)
$usuario = (Resolve-Path $usuario).Path
$pidf = Join-Path $usuario 'dolphin.pid'
if (Test-Path $pidf) { try { Stop-Process -Id (Get-Content $pidf) -Force -ErrorAction Stop; Start-Sleep 2 } catch {} }
if (-not $keep) { Remove-Item (Join-Path $usuario 'Triforce\*GEYJ6E*') -Force -ErrorAction SilentlyContinue }
New-Item -ItemType Directory -Force $capturas | Out-Null
$proc = Start-Process -PassThru $dolphin -ArgumentList '-u', "`"$usuario`"", '-b', '-e', "`"$bin`""
$proc.Id | Set-Content $pidf
for ($i = 1; $i -le $n; $i++) {
  Start-Sleep $cada
  & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot 'capwin.ps1') (Join-Path $capturas ("{0}_{1:d3}.png" -f $nombre, ($i * $cada))) $proc.Id
}
if (-not $abierto) { Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue }
