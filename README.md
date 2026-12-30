# BattCellScope

Ícone de bandeja para Windows que mostra a **tensão média por célula** da bateria, desenhada no próprio ícone. Um clique abre um painel com tudo o que o firmware informa e o que dá para derivar disso.

*In English: a Windows 11 tray app that shows your laptop battery's average cell voltage on the icon itself, with charge, power, time left, health and power use by program one click away. The interface follows your Windows language, in Portuguese or English.*

O Windows não informa quantas células a bateria tem. O BattCellScope infere esse número por dois caminhos independentes, explicados em [docs/INFERENCIA.md](https://github.com/monrapps/battcellscope/blob/main/docs/INFERENCIA.md).

## O que ele mostra

- **Ícone:** tensão média por célula com duas casas e uma barra com o nível de carga. No menu, em **Mostrar na bandeja**, você pode trocar ou acrescentar ícones com a carga (`86`), o tempo restante ou até a carga cheia (`2:45`, `12h`) e a potência em watts (`7.4`). A cor muda quando está carregando, abaixo de 3,50 V (âmbar) e abaixo de 3,30 V por célula (vermelho).
- **Tensão:** por célula e do pack, com gráfico das últimas 2 horas, mínimo e máximo da sessão. Passe o mouse no gráfico para ler cada ponto.
- **Fluxo:** potência instantânea e média, corrente e taxa C.
- **Tempo:** autonomia ou tempo até a carga cheia, horário previsto e há quanto tempo está na bateria ou na tomada.
- **Plano de energia:** o plano selecionado e o modo de energia em vigor, como "melhor eficiência de energia".
- **Consumo por programa:** os cinco programas que mais gastam, em watts no último minuto e no total desde a última troca entre tomada e bateria (ou desde que o app abriu). Uma barra separa programas, chip e memória e, na bateria, tela e outros.
- **Capacidade:** restante, cheia e de projeto (Wh e, quando recuperável, mAh), saúde, ciclos e tensão nominal.
- **Bateria:** modelo, fabricante, química, série, data de fabricação, temperatura e nível de alerta.

O que o firmware não informa aparece como `n/d` ou é omitido.

O visual pode ser claro, escuro, igual ao do Windows ou terminal, com letras verdes sobre fundo preto. A escolha vale para o painel e para os ícones da bandeja. A interface acompanha o idioma do Windows: português ou, para os demais idiomas, inglês.

## Limites

- A tensão por célula é uma **média**: tensão do pack dividida pelo número de células em série. O firmware não expõe a tensão de cada célula, então o BattCellScope não detecta desbalanceamento.
- São aceitos packs de íons de lítio (Li-ion ou Li-Po) de 1S a 6S. Se a inferência errar, defina o número no menu do ícone.
- O consumo por programa é uma **estimativa**: a energia medida nos núcleos e na GPU integrada é dividida pelo uso de cada programa. Tela, disco, rede e placa de vídeo dedicada não são atribuídos a ninguém. Por enquanto funciona só em processadores Intel que informam quanto consomem; nos demais, a seção mostra `n/d`.
- Com mais de uma bateria, só a primeira é mostrada.
- O tempo até a carga cheia não conhece limites de carga do fabricante (por exemplo, parar em 80 %) nem a desaceleração perto do fim.

## Instalar

Você precisa do Windows 11 e de um computador com bateria. Há duas formas, com o mesmo aplicativo:

- **Microsoft Store** (em breve): recomendada. Instala, atualiza e desinstala sozinha.
- **Portátil** (em breve): baixe o `.zip` em [Releases](https://github.com/monrapps/battcellscope/releases), extraia e abra o `BattCellScope.exe`. O arquivo não tem assinatura digital, então o Windows pode mostrar um aviso na primeira abertura.

## Compilar

Você precisa do Visual Studio 2022 Build Tools com "Desenvolvimento para desktop com C++", que já traz CMake e Ninja.

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1            # compila e roda os testes
powershell -ExecutionPolicy Bypass -File .\build.ps1 -Install   # também instala e abre
```

O executável sai em `build\Release\BattCellScope.exe`. A instalação copia esse arquivo para `%LOCALAPPDATA%\Programs\BattCellScope`. Não é preciso ser administrador.

## Usar

O Windows 11 esconde ícones novos no menu `^` da bandeja. Para deixar o valor sempre visível, arraste o ícone para a barra de tarefas. O item **Fixar o ícone na barra de tarefas…** do menu abre as configurações do Windows onde isso também pode ser ligado.

- **Abrir o app:** mostra o painel. No início automático com o Windows, só o ícone aparece.
- **Clique:** abre ou fecha o painel. O **X** do painel, `Esc` ou um clique fora também o fecham. O app continua na bandeja; para encerrá-lo, use **Sair** no menu.
- **Roda do mouse:** rola o painel quando ele não cabe na tela.
- **Botão direito:** escolhe o que aparece na bandeja e o tema, define o número de células, gera e abre o relatório completo do Windows (`powercfg /batteryreport`, salvo em `%TEMP%\BattCellScope-battery-report.html`), liga o início automático ou sai.

## Desinstalar

Na versão da Microsoft Store, desinstale pelo menu Iniciar. Na portátil ou instalada pelo `build.ps1`, desmarque **Iniciar com o Windows** e escolha **Sair**. Depois apague a pasta do programa (`%LOCALAPPDATA%\Programs\BattCellScope`, se usou o `build.ps1`) e a chave `HKCU\Software\BattCellScope` do Registro. Nas duas, apague também `%TEMP%\BattCellScope-battery-report.html`, se gerou o relatório.

## Documentação

- [Como o número de células é inferido](https://github.com/monrapps/battcellscope/blob/main/docs/INFERENCIA.md)
- [Arquitetura e decisões](https://github.com/monrapps/battcellscope/blob/main/docs/ARQUITETURA.md)
- [Política de privacidade](PRIVACY.md)
- [Histórico de versões](https://github.com/monrapps/battcellscope/blob/main/CHANGELOG.md)

## Licença

Copyright (C) 2026 MonRa. O BattCellScope é software livre sob a [GNU General Public License v3.0](LICENSE): você pode usar, estudar, modificar e redistribuir, desde que mantenha a mesma licença e forneça o código-fonte. Não há garantia.
