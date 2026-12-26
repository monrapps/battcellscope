# Política de privacidade do battinfo

*[English version below](#battinfo-privacy-policy)*

Em vigor desde 26 de dezembro de 2026.

O battinfo **não coleta nem envia dados**. Ele não tem conta, anúncios nem telemetria, e não acessa a internet. Tudo o que ele lê fica no seu computador.

## O que o app lê e para quê

- **Bateria:** tensão, carga, potência, capacidade, ciclos, modelo, fabricante e número de série, para mostrar no ícone e no painel.
- **Programas em execução:** nome, uso de processador e uso de placa de vídeo de cada um, para estimar quanto cada programa consome. O app não lê o conteúdo de programas, janelas ou arquivos.
- **Medidor de energia do processador:** para saber quantos watts ele consome.
- **Preferências de tema do Windows:** para acompanhar o modo claro ou escuro.

Essas leituras ficam só na memória e somem quando o app fecha.

## O que o app guarda

- **Preferências**, no Registro do Windows do seu usuário (`HKCU\Software\battinfo`): tema, número de células escolhido, tensão nominal estimada e um identificador da bateria, que inclui o número de série dela.
- **Relatório de bateria do Windows**, só quando você o pede no menu. Quem o gera é o próprio Windows. Ele contém o nome do computador, o número de série da bateria e o histórico de uso, e fica na pasta de arquivos temporários do seu usuário.

## Compartilhamento

O app não envia nada ao autor nem a terceiros.

Se você instalou pela Microsoft Store, a Microsoft coleta dados de instalação, uso e falhas conforme a [política de privacidade dela](https://privacy.microsoft.com/privacystatement) e as configurações de diagnóstico do seu Windows. O autor pode ver um resumo desses dados no portal de desenvolvedores, sem saber quem é você, e só os usa para corrigir problemas.

## Como apagar

Ao desinstalar a versão da Microsoft Store, o Windows remove as preferências. Na versão portátil, apague a chave `HKCU\Software\battinfo`. O relatório, se você o gerou, é o arquivo `battinfo-battery-report.html` na pasta `%TEMP%`.

## Dúvidas

Abra uma questão em <https://github.com/monrapps/battinfo/issues>.

---

# battinfo privacy policy

Effective December 26, 2026.

battinfo **does not collect or send any data**. It has no accounts, ads or telemetry, and it does not access the internet. Everything it reads stays on your computer.

## What the app reads and why

- **Battery:** voltage, charge, power, capacity, cycle count, model, manufacturer and serial number, to show them on the icon and in the panel.
- **Running programs:** the name, processor usage and graphics usage of each one, to estimate how much power each program uses. The app does not read the contents of programs, windows or files.
- **Processor energy meter:** to know how many watts the processor uses.
- **Windows theme preferences:** to follow light or dark mode.

These readings are kept in memory only and are gone when the app closes.

## What the app stores

- **Preferences**, in your user's Windows Registry (`HKCU\Software\battinfo`): theme, chosen cell count, estimated nominal voltage, and a battery identifier that includes the battery's serial number.
- **Windows battery report**, only when you request it from the menu. Windows itself generates it. It contains the computer name, the battery serial number and usage history, and it is saved in your user's temporary files folder.

## Sharing

The app sends nothing to its author or to third parties.

If you installed the app from the Microsoft Store, Microsoft collects installation, usage and crash data under [its own privacy statement](https://privacy.microsoft.com/privacystatement) and your Windows diagnostic settings. The author can see a summary of that data in the developer portal, without knowing who you are, and uses it only to fix problems.

## How to delete your data

When you uninstall the Microsoft Store version, Windows removes the preferences. For the portable version, delete the `HKCU\Software\battinfo` key. If you generated a report, it is the file `battinfo-battery-report.html` in the `%TEMP%` folder.

## Questions

Open an issue at <https://github.com/monrapps/battinfo/issues>.
