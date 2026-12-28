# CLAUDE.md

Orientações para o Claude Code neste repositório.

## O projeto

App de bandeja para Windows 11 em C++20 com Win32 e Direct2D, sem dependências externas. Mostra a tensão média por célula da bateria no ícone e os detalhes num painel. É distribuído pela Microsoft Store (MSIX) e em zip portátil. Leia [docs/ARQUITETURA.md](docs/ARQUITETURA.md) antes de mudar a estrutura e [docs/INFERENCIA.md](docs/INFERENCIA.md) antes de mexer em `src/cells.cpp`.

## Comandos

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1                 # Release + testes
powershell -ExecutionPolicy Bypass -File .\build.ps1 -Config Debug
powershell -ExecutionPolicy Bypass -File .\build.ps1 -Install        # instala e abre
powershell -ExecutionPolicy Bypass -File .\package.ps1               # gera dist\ (MSIX e zip portátil)
powershell -ExecutionPolicy Bypass -File .\package.ps1 -Register     # e instala o pacote para teste
python tools\make_icon.py                                            # regenera os ícones do app e do pacote
```

- `cl`, `cmake` e `ninja` não estão no PATH. O `build.ps1` carrega o ambiente do MSVC.
- O link falha com o app aberto a partir de `build\`. Feche antes com `taskkill /IM BattCellScope.exe`, que encerra de forma limpa se o menu do ícone estiver fechado.
- O alvo `battcellscope_shots` do CMake desenha o painel nos três temas e nos estados principais (o terminal, só descarregando), nos dois idiomas e com dados de demonstração. Use-o para conferir mudanças visuais.
- A versão fica só no `project()` do `CMakeLists.txt`. O `assemblyIdentity` de `res/battcellscope.manifest` é fixo e não precisa acompanhar. A loja exige que o primeiro número não seja 0.
- Executar o app pela segunda vez abre o painel da instância que já está rodando.

## Regras do código

- Nunca leia a bateria na thread de UI: cada leitura pode bloquear por cerca de 100 ms.
- `cells`, `history`, `consumption`, `metrics`, `segments` e `text` não incluem `windows.h`. Lógica nova que dê para testar vai para lá, com teste em `tests/tests.cpp`.
- Nunca mostre um valor inventado. O que o firmware não informa é `n/d`, e a tensão por célula é sempre apresentada como média.
- Meça antes de adicionar trabalho periódico. Com o painel fechado, o app deve ficar em cerca de 0 % de CPU.
- Compile sem avisos em `/W4`.
- Texto de interface nunca vai direto no código: entra em `src/text.h` e nos dois idiomas de `src/text.cpp`. O nome do app é só `kAppName`.
- Comentários e documentação em português do Brasil. Mensagens de commit em inglês, no formato `feat:`, `fix:`, `docs:`.
- Toda mudança visual precisa funcionar nos temas claro, escuro e terminal. As cores ficam em `src/theme.h`.
- O que depende do pacote (identidade, `StartupTask`) só pode ser testado com o pacote registrado. Fora dele esse código nem roda.
- Mudou o que o app lê, guarda ou envia? Atualize o `PRIVACY.md`, que é a política publicada na loja.

## Privacidade

O repositório é público. Não versione relatórios do `powercfg`, dumps de tabelas ACPI nem números de série: eles identificam a máquina.
