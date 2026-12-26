# CLAUDE.md

Orientações para o Claude Code neste repositório.

## O projeto

App de bandeja para Windows 11 em C++20 com Win32 e Direct2D, sem dependências externas. Mostra a tensão média por célula da bateria no ícone e os detalhes num painel. Leia [docs/ARQUITETURA.md](docs/ARQUITETURA.md) antes de mudar a estrutura e [docs/INFERENCIA.md](docs/INFERENCIA.md) antes de mexer em `src/cells.cpp`.

## Comandos

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1                 # Release + testes
powershell -ExecutionPolicy Bypass -File .\build.ps1 -Config Debug
powershell -ExecutionPolicy Bypass -File .\build.ps1 -Install        # instala e abre
python tools\make_icon.py                                            # regenera res\battinfo.ico
```

- `cl`, `cmake` e `ninja` não estão no PATH. O `build.ps1` carrega o ambiente do MSVC.
- O link falha com o app aberto a partir de `build\`. Feche antes com `taskkill /IM battinfo.exe`, que encerra de forma limpa se o menu do ícone estiver fechado.
- Executar o app pela segunda vez abre o painel da instância que já está rodando.

## Regras do código

- Nunca leia a bateria na thread de UI: cada leitura pode bloquear por cerca de 100 ms.
- `cells`, `history`, `consumption` e `segments` não incluem `windows.h`. Lógica nova que dê para testar vai para lá, com teste em `tests/tests.cpp`.
- Nunca mostre um valor inventado. O que o firmware não informa é `n/d`, e a tensão por célula é sempre apresentada como média.
- Meça antes de adicionar trabalho periódico. Com o painel fechado, o app deve ficar em cerca de 0 % de CPU.
- Compile sem avisos em `/W4`.
- Textos de interface, comentários e documentação em português do Brasil. Mensagens de commit em inglês, no formato `feat:`, `fix:`, `docs:`.
- O visual segue o tema Matrix. As cores do painel e do ícone ficam em `src/theme.h`.

## Privacidade

O repositório é público. Não versione relatórios do `powercfg`, dumps de tabelas ACPI nem números de série: eles identificam a máquina.
