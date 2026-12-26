# battinfo

Ícone de bandeja para Windows que mostra a **tensão média por célula** da bateria, desenhada no próprio ícone. Um clique abre um painel com tudo o que o firmware informa e o que dá para derivar disso.

```
BATTINFO_                          DESCARREGANDO
4.255 V por célula        Pack          17,022 V
                          Células     4 em série
                          Confiança         alta
```

O Windows não informa quantas células a bateria tem. O battinfo infere esse número por dois caminhos independentes, explicados em [docs/INFERENCIA.md](docs/INFERENCIA.md).

## O que ele mostra

- **Ícone:** tensão média por célula com duas casas e uma barra com o nível de carga. Verde em uso normal, azul carregando, âmbar abaixo de 3,50 V e vermelho abaixo de 3,30 V por célula.
- **Tensão:** por célula e do pack, com gráfico das últimas 2 horas, mínimo e máximo da sessão. Passe o mouse no gráfico para ler cada ponto.
- **Fluxo:** potência instantânea e média, corrente e taxa C.
- **Tempo:** autonomia ou tempo até a carga cheia, horário previsto e há quanto tempo está na bateria ou na tomada.
- **Consumo por programa:** os cinco programas que mais gastam, em watts no último minuto e no total desde a última troca entre tomada e bateria (ou desde que o app abriu). Uma barra separa programas, chip e memória e, na bateria, tela e outros.
- **Capacidade:** restante, cheia e de projeto (Wh e, quando recuperável, mAh), saúde, ciclos e tensão nominal.
- **Bateria:** modelo, fabricante, química, série, data de fabricação, temperatura e nível de alerta.

O que o firmware não informa aparece como `n/d` ou é omitido.

## Limites

- A tensão por célula é uma **média**: tensão do pack dividida pelo número de células em série. O firmware não expõe a tensão de cada célula, então o battinfo não detecta desbalanceamento.
- São aceitos packs de íons de lítio (Li-ion ou Li-Po) de 1S a 6S. Se a inferência errar, defina o número no menu do ícone.
- O consumo por programa é uma **estimativa**: a energia medida nos núcleos e na GPU integrada é dividida pelo uso de cada programa. Tela, disco, rede e placa de vídeo dedicada não são atribuídos a ninguém. A medição depende do processador; sem ela, a seção mostra `n/d`.
- Com mais de uma bateria, só a primeira é mostrada.
- O tempo até a carga cheia não conhece limites de carga do fabricante (por exemplo, parar em 80 %) nem a desaceleração perto do fim.

## Compilar

Você precisa do Windows 11 e do Visual Studio 2022 Build Tools com "Desenvolvimento para desktop com C++", que já traz CMake e Ninja.

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1            # compila e roda os testes
powershell -ExecutionPolicy Bypass -File .\build.ps1 -Install   # também instala e abre
```

O executável sai em `build\Release\battinfo.exe`. A instalação copia esse arquivo para `%LOCALAPPDATA%\Programs\battinfo`. Não é preciso ser administrador.

## Usar

O Windows 11 esconde ícones novos no menu `^` da bandeja. Para deixar o valor sempre visível, arraste o ícone para a barra de tarefas. O item **Fixar o ícone na barra de tarefas…** do menu abre as configurações do Windows onde isso também pode ser ligado.

- **Clique:** abre ou fecha o painel. `Esc` ou um clique fora também fecham.
- **Roda do mouse:** rola o painel quando ele não cabe na tela.
- **Botão direito:** define o número de células, gera e abre o relatório completo do Windows (`powercfg /batteryreport`, salvo em `%TEMP%\battinfo-battery-report.html`), liga o início automático ou sai.

## Desinstalar

Desmarque **Iniciar com o Windows** e escolha **Sair**. Depois apague `%LOCALAPPDATA%\Programs\battinfo`, `%TEMP%\battinfo-battery-report.html` e a chave `HKCU\Software\battinfo` do Registro.

## Documentação

- [Como o número de células é inferido](docs/INFERENCIA.md)
- [Arquitetura e decisões](docs/ARQUITETURA.md)
- [Histórico de versões](CHANGELOG.md)
