<#
.SYNOPSIS
  Compila o BattCellScope com o MSVC, roda os testes e, opcionalmente, instala.
.EXAMPLE
  .\build.ps1            # Release + testes
  .\build.ps1 -Install   # também copia para %LOCALAPPDATA%\Programs\BattCellScope e abre
#>
param(
    [ValidateSet('Release', 'Debug')] [string]$Config = 'Release',
    [switch]$Install
)
$ErrorActionPreference = 'Stop'

$installer = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer"
$vswhere = "$installer\vswhere.exe"
$vs = if (Test-Path $vswhere) { & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath }
if (-not $vs) { throw 'MSVC não encontrado. Instale o "Desenvolvimento para desktop com C++" do Visual Studio Build Tools.' }

# Importa do vcvars64 só o que o build usa, e uma única vez por sessão: repetir faria o
# PATH crescer até estourar a linha de comando.
if ($env:VSCMD_ARG_TGT_ARCH -ne 'x64') {
    $env:PATH = "$installer;$env:PATH"
    cmd /c "`"$vs\VC\Auxiliary\Build\vcvars64.bat`" >nul && set" | ForEach-Object {
        if ($_ -match '^(PATH|INCLUDE|LIB|LIBPATH|VSCMD_ARG_TGT_ARCH)=(.*)$') { Set-Item -Path "env:$($Matches[1])" -Value $Matches[2] }
    }
    $cmakeDir = "$vs\Common7\IDE\CommonExtensions\Microsoft\CMake"
    $env:PATH = "$cmakeDir\CMake\bin;$cmakeDir\Ninja;$env:PATH"
}
$build = Join-Path $PSScriptRoot "build\$Config"

cmake -S $PSScriptRoot -B $build -G Ninja "-DCMAKE_BUILD_TYPE=$Config"
if ($LASTEXITCODE) {
    # O cache aponta para um compilador que uma atualização do Visual Studio removeu.
    cmake --fresh -S $PSScriptRoot -B $build -G Ninja "-DCMAKE_BUILD_TYPE=$Config"
}
if ($LASTEXITCODE) { throw 'Falha na configuração do CMake.' }
cmake --build $build
if ($LASTEXITCODE) { throw 'Falha na compilação.' }
ctest --test-dir $build --output-on-failure
if ($LASTEXITCODE) { throw 'Testes falharam.' }

if ($Install) {
    $dest = Join-Path $env:LOCALAPPDATA 'Programs\BattCellScope'
    $exe = Join-Path $dest 'BattCellScope.exe'
    # Só uma instância roda por vez, então a que estiver aberta precisa sair, venha de onde vier.
    foreach ($running in Get-Process BattCellScope -ErrorAction SilentlyContinue) {
        # Pede para fechar, o que também remove o ícone; força só se não atender.
        taskkill /PID $running.Id | Out-Null
        if (-not $running.WaitForExit(3000)) { $running | Stop-Process -Force }
    }
    New-Item -ItemType Directory -Force $dest | Out-Null
    # O processo recém-encerrado pode segurar o arquivo por alguns instantes.
    for ($i = 0; ; $i++) {
        try { Copy-Item "$build\BattCellScope.exe" $exe -Force; break }
        catch { if ($i -ge 10) { throw }; Start-Sleep -Milliseconds 200 }
    }
    Start-Process $exe
    "Instalado em $exe"
}
