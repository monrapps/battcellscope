<#
.SYNOPSIS
  Monta os arquivos de distribuição em dist\: o pacote da Microsoft Store e o zip portátil.
.EXAMPLE
  .\package.ps1             # compila, testa e gera dist\
  .\package.ps1 -Register   # também instala o pacote nesta máquina para teste (exige o modo desenvolvedor)
  .\package.ps1 -Unregister # remove o pacote de teste
#>
param([switch]$Register, [switch]$Unregister)
$ErrorActionPreference = 'Stop'

$identity = Get-Content "$PSScriptRoot\packaging\identity.json" -Raw -Encoding UTF8 | ConvertFrom-Json
$layout = "$PSScriptRoot\build\package"
# Pela pasta, e não pelo nome: acha o teste mesmo depois de trocar a identidade e nunca toca na
# versão instalada pela loja.
function Get-TestPackage { Get-AppxPackage | Where-Object InstallLocation -eq $layout }
if ($Unregister) {
    Get-TestPackage | Remove-AppxPackage
    return
}
if ((Get-Content "$PSScriptRoot\CMakeLists.txt" -Raw) -notmatch 'project\(battcellscope VERSION (\d+\.\d+\.\d+)') { throw 'Versão não encontrada no CMakeLists.txt.' }
$version = $Matches[1]

if ($Register) {
    # Só uma instância roda por vez: a que estiver aberta impediria testar a do pacote.
    foreach ($running in Get-Process BattCellScope -ErrorAction SilentlyContinue) {
        taskkill /PID $running.Id | Out-Null
        if (-not $running.WaitForExit(3000)) { $running | Stop-Process -Force }
    }
}
& "$PSScriptRoot\build.ps1"
$exe = "$PSScriptRoot\build\Release\BattCellScope.exe"

$kit = Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin\10.*\x64\makeappx.exe" | Sort-Object { [version]$_.Directory.Parent.Name } | Select-Object -Last 1
if (-not $kit) { throw 'makeappx.exe não encontrado. Instale o Windows SDK.' }
$tools = $kit.DirectoryName

# O pacote registrado para teste usa esta pasta: precisa sair antes de ela ser refeita.
Get-TestPackage | Remove-AppxPackage -PreserveApplicationData  # mantém as preferências de quem testa
if (Test-Path $layout) { Remove-Item $layout -Recurse -Force }
New-Item -ItemType Directory -Force $layout, "$PSScriptRoot\dist" | Out-Null
Copy-Item $exe, "$PSScriptRoot\LICENSE" $layout  # a GPL exige que a licença acompanhe o programa
Copy-Item "$PSScriptRoot\packaging\Assets", "$PSScriptRoot\packaging\Strings" $layout -Recurse

function Protect-Xml([string]$text) { [Security.SecurityElement]::Escape($text) }
$manifest = [IO.File]::ReadAllText("$PSScriptRoot\packaging\AppxManifest.xml")
$manifest = $manifest.Replace('@PUBLISHER_DISPLAY_NAME@', (Protect-Xml $identity.publisherDisplayName)).Replace('@DISPLAY_NAME@', (Protect-Xml $identity.displayName))
$manifest = $manifest.Replace('@NAME@', (Protect-Xml $identity.name)).Replace('@PUBLISHER@', (Protect-Xml $identity.publisher)).Replace('@VERSION@', $version)
[IO.File]::WriteAllText("$layout\AppxManifest.xml", $manifest)

# Índice dos textos por idioma e das variantes de imagem (escala, tamanho e fundo). O bloco <packaging> dividiria as
# escalas em arquivos separados, que só servem a pacotes divididos.
$config = "$PSScriptRoot\build\priconfig.xml"
& "$tools\makepri.exe" createconfig /cf $config /dq lang-en-US /pv 10.0.0 /o | Out-Null
if ($LASTEXITCODE) { throw 'makepri createconfig falhou.' }
$xml = [xml](Get-Content $config -Raw)
$packaging = $xml.SelectSingleNode('//packaging')
if ($packaging) { [void]$packaging.ParentNode.RemoveChild($packaging) }
$xml.Save($config)
& "$tools\makepri.exe" new /pr $layout /cf $config /mn "$layout\AppxManifest.xml" /of "$layout\resources.pri" /o | Out-Null
if ($LASTEXITCODE) { throw 'makepri new falhou.' }
Remove-Item "$layout\Strings" -Recurse  # os textos já estão no resources.pri

$base = "$PSScriptRoot\dist\BattCellScope-$version-x64"
$log = & "$tools\makeappx.exe" pack /o /h SHA256 /d $layout /p "$base.msix"
if ($LASTEXITCODE) { $log | Out-Host; throw 'makeappx falhou.' }

# Versão portátil: o mesmo executável, sem instalador.
$portable = "$PSScriptRoot\build\portable"
if (Test-Path $portable) { Remove-Item $portable -Recurse -Force }
New-Item -ItemType Directory $portable | Out-Null
Copy-Item $exe, "$PSScriptRoot\README.md", "$PSScriptRoot\PRIVACY.md", "$PSScriptRoot\LICENSE" $portable
Compress-Archive "$portable\*" "$base-portatil.zip" -Force
$hashes = Get-ChildItem "$base.msix", "$base-portatil.zip" | ForEach-Object { '{0}  {1}' -f (Get-FileHash $_).Hash.ToLower(), $_.Name }
[IO.File]::WriteAllText("$PSScriptRoot\dist\SHA256SUMS.txt", (($hashes -join "`n") + "`n"))
$hashes

if ($identity.publisher -notmatch '^CN=[0-9A-Fa-f]{8}-') {
    Write-Warning 'packaging\identity.json ainda tem a identidade de teste. A loja só aceita os valores de Product identity do Partner Center.'
}
if ($Register) {
    Add-AppxPackage -Register "$layout\AppxManifest.xml"
    Get-AppxPackage $identity.name | Select-Object Name, Version, PackageFamilyName, Status | Format-List
}
