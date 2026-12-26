<#
.SYNOPSIS
  Compila o battinfo com o MSVC, roda os testes e, opcionalmente, instala.
.EXAMPLE
  .\build.ps1            # Release + testes
  .\build.ps1 -Install   # também copia para %LOCALAPPDATA%\Programs\battinfo e abre
#>
param(
    [ValidateSet('Release', 'Debug')] [string]$Config = 'Release',
    [switch]$Install
)
$ErrorActionPreference = 'Stop'

$installer = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer"
$vs = & "$installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'MSVC não encontrado. Instale o "Desenvolvimento para desktop com C++" do Visual Studio Build Tools.' }

# Importa o ambiente do vcvars64 para esta sessão.
$env:PATH = "$installer;$env:PATH"
cmd /c "`"$vs\VC\Auxiliary\Build\vcvars64.bat`" >nul && set" | ForEach-Object {
    if ($_ -match '^([^=]+)=(.*)$') { Set-Item -Path "env:$($Matches[1])" -Value $Matches[2] }
}

$cmakeDir = "$vs\Common7\IDE\CommonExtensions\Microsoft\CMake"
$env:PATH = "$cmakeDir\CMake\bin;$cmakeDir\Ninja;$env:PATH"
$build = Join-Path $PSScriptRoot "build\$Config"

cmake -S $PSScriptRoot -B $build -G Ninja "-DCMAKE_BUILD_TYPE=$Config"
if ($LASTEXITCODE) { throw 'Falha na configuração do CMake.' }
cmake --build $build
if ($LASTEXITCODE) { throw 'Falha na compilação.' }
ctest --test-dir $build --output-on-failure
if ($LASTEXITCODE) { throw 'Testes falharam.' }

if ($Install) {
    $dest = Join-Path $env:LOCALAPPDATA 'Programs\battinfo'
    $exe = Join-Path $dest 'battinfo.exe'
    $running = Get-Process battinfo -ErrorAction SilentlyContinue | Where-Object Path -eq $exe
    if ($running) {
        # Pede para fechar, o que também remove o ícone; força só se não atender.
        taskkill /PID $running.Id | Out-Null
        if (-not $running.WaitForExit(3000)) { $running | Stop-Process -Force }
    }
    New-Item -ItemType Directory -Force $dest | Out-Null
    # O processo recém-encerrado pode segurar o arquivo por alguns instantes.
    for ($i = 0; ; $i++) {
        try { Copy-Item "$build\battinfo.exe" $exe -Force; break }
        catch { if ($i -ge 10) { throw }; Start-Sleep -Milliseconds 200 }
    }
    Start-Process $exe
    "Instalado em $exe"
}
