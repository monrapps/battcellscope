# Publicação na Microsoft Store

O BattCellScope vai para a loja como pacote MSIX. A Microsoft assina, hospeda e atualiza o pacote de graça. Um instalador comum (EXE ou MSI) exigiria certificado pago e hospedagem própria.

O app é **gratuito** e sai por uma conta **individual**, com o publicador **MonRa**. Vender exigiria reavaliar o tipo de conta: o contrato pede conta de empresa quando a venda tem relação com a profissão de quem publica.

As regras citadas aqui foram conferidas em dezembro de 2026. Se o portal mostrar algo diferente, vale o portal.

## Antes de começar

- Conta Microsoft **pessoal**. Conta de trabalho ou escola não serve.
- Documento oficial com foto e um celular, para a verificação de identidade.
- O nome do publicador, **MonRa**. Ele fica visível para todos e é difícil de corrigir depois.

A conta individual é gratuita e só vale para apps sem relação com negócio ou profissão. Ela não pode ser convertida em conta de empresa.

## 1. Criar a conta

1. Abra <https://storedeveloper.microsoft.com> e escolha a conta **individual**. Entrar por outro caminho pode levar ao cadastro antigo, que era pago.
2. Faça a verificação com o documento e a selfie.
3. Confira letra por letra o nome do publicador e o país antes de concluir. O país não muda depois.

## 2. Reservar o nome

1. No [Partner Center](https://partner.microsoft.com/dashboard), abra **Apps and games** > **New product** > **MSIX or PWA app**.
2. Digite **BattCellScope**, verifique a disponibilidade e reserve. A reserva cai se não for usada em três meses.

## 3. Colocar a identidade no pacote

1. No produto criado, abra **Product management** > **Product identity**.
2. Rode `.\package.ps1 -Unregister`, para remover o pacote com a identidade de teste.
3. Copie os três valores para `packaging/identity.json`, sem redigitar. Maiúsculas, espaços e pontuação precisam ser idênticos.

| Partner Center | `identity.json` |
|---|---|
| Package/Identity/Name | `name` |
| Package/Identity/Publisher | `publisher` |
| Package/Properties/PublisherDisplayName | `publisherDisplayName` |
| Nome reservado | `displayName` |

Esses valores não são segredo: vão dentro do pacote que todos baixam.

## 4. Gerar e testar o pacote

```powershell
powershell -ExecutionPolicy Bypass -File .\package.ps1 -Register
```

O pacote sai em `dist\BattCellScope-<versão>-x64.msix` e fica instalado nesta máquina. O `-Register` exige o modo desenvolvedor do Windows ligado. Abra o BattCellScope pelo menu Iniciar e confira o painel, o menu do ícone e o início com o Windows. Para remover o teste, use `.\package.ps1 -Unregister`.

O Windows App Certification Kit aponta parte dos problemas antes do envio. Ele precisa de um terminal **como administrador**:

```powershell
$kit = "${env:ProgramFiles(x86)}\Windows Kits\10\App Certification Kit\appcert.exe"
& $kit reset
& $kit test -appxpackagepath (Resolve-Path .\dist\BattCellScope-1.0.0-x64.msix) -reportoutputpath "$PWD\build\wack.xml"
```

## 5. Fazer as capturas de tela

A loja exige imagens do app instalado, em PNG, com pelo menos 1366 × 768. Uma é obrigatória e quatro são recomendadas. Imagens montadas ou desenhadas por fora do app podem reprovar o envio.

1. Deixe a área de trabalho limpa, com um fundo liso.
2. Abra o painel e tecle `Win + PrtScn`. A imagem vai para **Imagens > Capturas de Tela**.
3. Repita com os temas claro, escuro e terminal e, se possível, com o carregador ligado.

Antes de enviar, confira se não aparecem nome de usuário, programas que você não quer mostrar ou o número de série da bateria.

## 6. Preencher o envio

No produto, escolha **Start submission**.

**Pricing and availability:** todos os mercados, público geral e preço **Free**.

**Properties**
- Categoria: **Utilities + tools**, sem subcategoria.
- Informações pessoais: responda **Yes**. Ler o número de série da bateria e os programas em execução já conta como acesso, mesmo sem enviar nada.
- Política de privacidade: `https://github.com/monrapps/battcellscope/blob/main/PRIVACY.md`
- Site: `https://github.com/monrapps/battcellscope`
- Suporte: `https://github.com/monrapps/battcellscope/issues`
- Desmarque o backup de dados do app no OneDrive, que vem ligado: a política diz que os dados ficam no computador.
- Não marque a opção de acessibilidade: ela não foi testada.

**Age ratings:** escolha a categoria de utilitários e responda "não" a tudo. O app não tem violência, compras, interação entre usuários, conteúdo da internet nem compartilhamento de localização.

**Packages:** envie o `.msix` de `dist\`.

**Store listings:** use os textos abaixo, as capturas e `packaging\store\icone-300.png` como ícone 1:1. Em **Additional license terms**, nos dois idiomas, informe `https://github.com/monrapps/battcellscope/blob/main/LICENSE`. Em branco, valem os termos padrão da Microsoft.

**Submission options:** cole a justificativa e as notas abaixo. Para escolher o dia da estreia, marque a publicação manual.

Depois, **Submit for certification**. A análise costuma levar até três dias úteis. Se reprovar, o relatório cita a política; corrija e envie de novo.

## Textos da página

### Português (Brasil)

**Descrição curta**

> Veja a tensão média por célula da bateria direto no ícone da bandeja. Um clique mostra carga, potência, autonomia, saúde, ciclos e quais programas mais gastam energia.

**Descrição**

```
O BattCellScope mostra, no próprio ícone da bandeja, a tensão média por célula da bateria do seu notebook. O Windows não mostra esse valor em lugar nenhum.

O Windows também não informa quantas células a bateria tem. O BattCellScope descobre esse número cruzando até duas evidências independentes e diz o quanto confia no resultado. Se preferir, você define o número no menu.

Você também pode mostrar na bandeja a carga, o tempo restante e a potência, cada um no próprio ícone.

Clique no ícone para abrir o painel:
- Tensão por célula e do conjunto, com gráfico das últimas duas horas
- Potência, corrente e taxa de descarga ou de carga
- Autonomia ou tempo até a carga cheia, com média estável
- Consumo estimado por programa, em watts (processadores Intel)
- Plano e modo de energia do Windows
- Capacidade restante, cheia e de projeto, saúde e ciclos
- Modelo, fabricante, química e outros dados que o firmware informar

O visual pode ser claro, escuro, igual ao do Windows ou no estilo terminal.

O BattCellScope não acessa a internet, não tem anúncios e não envia dados. Com o painel fechado, quase não usa o processador.

É software livre sob a licença GNU GPL v3.0: você pode usar, copiar, modificar e redistribuir. O código-fonte está no site do app.

Bom saber:
- Precisa de um computador com bateria de íons de lítio.
- A tensão por célula é uma média: a tensão do conjunto dividida pelo número de células em série. O app não mede cada célula em separado.
- Em computadores com mais de uma bateria, só a primeira é mostrada.
- O consumo por programa é uma estimativa e, por enquanto, funciona só em processadores Intel que informam quanto consomem. O que o computador não informa aparece como n/d.
- O Windows 11 pode esconder o ícone novo no menu da bandeja. Arraste-o para a barra de tarefas para deixá-lo sempre visível.
```

**Recursos** (um por campo)

```
Tensão média por célula no ícone da bandeja
Carga, tempo restante e potência em ícones opcionais
Número de células descoberto automaticamente, com nível de confiança
Gráfico da tensão nas últimas duas horas
Autonomia e tempo de carga com média estável
Consumo estimado por programa, em watts
Saúde, ciclos e capacidade da bateria
Temas claro, escuro, do sistema e terminal
Sem internet, anúncios ou coleta de dados
```

**Termos de busca:** bateria, tensão, voltagem, célula, notebook, autonomia, consumo

### English

**Short description**

> See your battery's average cell voltage right on the tray icon. One click shows charge, power, time left, health, cycles and which programs use the most energy.

**Description**

```
BattCellScope shows your laptop battery's average cell voltage on the tray icon itself. Windows does not show this value anywhere.

Windows does not tell you how many cells the battery has either. BattCellScope works that number out from up to two independent pieces of evidence and tells you how confident it is. You can also set it yourself from the menu.

You can also show the charge, the time left and the power in the tray, each on its own icon.

Click the icon to open the panel:
- Cell and pack voltage, with a chart of the last two hours
- Power, current and charge or discharge rate
- Time left or time to full, based on a steady average
- Estimated power use per program, in watts (Intel processors)
- Windows power plan and power mode
- Remaining, full and design capacity, health and cycle count
- Model, manufacturer, chemistry and anything else the firmware reports

Choose a light, dark, system or terminal look.

BattCellScope does not access the internet, has no ads and sends no data. With the panel closed it barely uses the processor.

It is free software under the GNU GPL v3.0 license: you may use, copy, modify and redistribute it. The source code is on the app's website.

Good to know:
- You need a computer with a lithium-ion battery.
- The cell voltage is an average: pack voltage divided by the number of cells in series. The app does not measure each cell separately.
- On computers with more than one battery, only the first one is shown.
- Power use per program is an estimate and, for now, works only on Intel processors that report their own consumption. Anything your computer does not report is shown as n/a.
- Windows 11 may hide the new icon in the tray menu. Drag it to the taskbar to keep it visible.
```

**Features**

```
Average cell voltage on the tray icon
Charge, time left and power on optional icons
Cell count worked out automatically, with a confidence level
Voltage chart for the last two hours
Time left and time to full based on a steady average
Estimated power use per program, in watts
Battery health, cycle count and capacity
Light, dark, system and terminal looks
No internet access, ads or data collection
```

**Search terms:** battery, voltage, cell, laptop, power, time left, energy

## Textos para a equipe de certificação

Em inglês, porque é o idioma dos revisores.

**Justificativa de runFullTrust** (*Submission options > Restricted capabilities*)

```
BattCellScope is a classic Win32 desktop app written in C++ and packaged as MSIX, so it needs runFullTrust to run as a medium integrity process. It relies on Win32 APIs that sandboxed apps cannot use: battery class driver IOCTLs (IOCTL_BATTERY_QUERY_*) to read the battery voltage, the Energy Meter Interface (IOCTL_EMI_*) to read processor power, process enumeration to estimate power use per program, and Shell_NotifyIcon to draw the value on the tray icon. The app never requests elevation, installs no drivers or services, does not access the network and does not change system settings.
```

**Notas para certificação** (*Notes for certification*)

```
BattCellScope is a tray app. When you start it from the Start menu, its panel opens near the taskbar. The panel closes with its X button or when you click elsewhere; the app keeps running as a tray icon. Windows 11 may place the icon in the hidden icons area (the ^ button).

- Click the tray icon, or start the app again, to open the panel.
- Right-click the tray icon for the menu: what to show in the tray (one icon per item), theme, number of cells, Windows battery report, start with Windows, privacy policy and exit.
- The app needs a battery. On a device or virtual machine without one, the panel opens with a message saying that no battery was found.
- Power use per program needs an Intel processor that reports its energy use through the Windows Energy Meter Interface. Without it, that section says so.
- "Start with Windows" is off by default and uses a StartupTask.
- No account or network connection is needed.
```

## Publicar uma versão nova

1. Aumente a versão no `project()` do `CMakeLists.txt` e atualize o `CHANGELOG.md`.
2. Rode `.\package.ps1 -Register` e teste.
3. Crie uma tag no GitHub com o número da versão. A GPL exige que o código daquela versão continue disponível.
4. No Partner Center, crie uma atualização do envio, troque o pacote e preencha as novidades.
