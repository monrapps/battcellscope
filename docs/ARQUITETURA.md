# Arquitetura

O BattCellScope é um executável Win32 único em C++20, sem dependências além do Windows.

```
bateria e processador ──IOCTL──> Monitor (thread) ──PostMessage──> App (thread de UI)
                                                                     ├─ CellInference
                                                                     ├─ History
                                                                     ├─ Consumption
                                                                     ├─ Tray  (ícone)
                                                                     └─ Panel (Direct2D)
```

| Arquivo | Responsabilidade |
|---|---|
| `src/battery.*` | Abre o battery class driver e lê dados fixos e estado |
| `src/energy.*` | Lê o medidor de energia do processador e o uso de CPU e GPU por processo |
| `src/monitor.*` | Thread de leitura, intervalo e pausa |
| `src/cells.*` | Inferência do número de células e da tensão nominal |
| `src/history.*` | Amostras, média móvel de potência e estimativas de tempo |
| `src/consumption.*` | Divisão da energia medida entre os programas |
| `src/metrics.*` | O que cada ícone da bandeja mostra |
| `src/power.*` | Plano e modo de energia do Windows |
| `src/segments.*` | Dígitos de sete segmentos e desenho do ícone |
| `src/tray.*` | Área de notificação |
| `src/panel.*` | Desenho do painel |
| `src/theme.h` | Cores dos temas e do ícone |
| `src/text.*` | Nome do app, textos nos dois idiomas e formato de números e durações |
| `src/settings.*` | Preferências no Registro do Windows |
| `src/startup.*` | Início com o Windows, dentro e fora do pacote da loja |
| `src/main.cpp` | Janela, mensagens, menu e ligação entre as partes |

`cells`, `history`, `consumption`, `metrics`, `segments` e `text` não dependem do Windows. São eles que `tests/tests.cpp` cobre.

## Decisões

### IOCTL em vez de WMI

O WMI passa por outro processo, e `Win32_Battery.DesignVoltage` devolveu a tensão instantânea no notebook de desenvolvimento, o que induziria a erro. Os IOCTLs `IOCTL_BATTERY_QUERY_*` vão direto ao driver e não exigem administrador.

### Leitura numa thread própria

Cada leitura de estado levou cerca de 100 ms no notebook de desenvolvimento, porque o método `_BST` do firmware contém um `Sleep(100)`. Na thread de UI, isso travaria o painel. A thread de leitura entrega cada `Snapshot` por `PostMessage`, e a UI passa a ser dona dele. Não há estado compartilhado além do controle da própria thread.

### Gastar pouco

Um monitor de bateria não pode gastar bateria:

- O intervalo é de 10 s com o painel fechado e de 2 s com ele aberto.
- A leitura para quando a tela apaga.
- Dados que mudam devagar, como ciclos e capacidade cheia, são relidos a cada minuto ou ao trocar de fonte.
- O ícone só é redesenhado quando muda.
- O Direct2D desenha por software. A dois quadros por segundo, a CPU gasta foi igual à do modo por GPU, com menos memória e sem acordar a GPU.
- O render target e a factory são liberados quando o painel fecha.

### Estimativas de tempo

A estimativa do Windows usa a potência instantânea e oscila muito. O BattCellScope usa uma média exponencial com constante de 3 minutos, que recomeça quando o fluxo inverte ou depois de uma suspensão. Até completar os 3 minutos ela é uma média simples, para a primeira leitura não dominar o resultado. O valor instantâneo aparece ao lado, como "No ritmo atual".

O gráfico não liga pontos separados por mais de 45 segundos: ali não houve medição.

### Consumo por programa

O Windows não informa quantos watts cada programa gasta. O BattCellScope estima em três passos:

1. **Mede a energia.** A Energy Meter Interface (EMI) do Windows expõe os contadores RAPL do processador, sem exigir administrador: pacote, núcleos, GPU integrada e memória.
2. **Divide a energia dos núcleos** pelos ciclos de CPU que cada processo usou no intervalo. Processos com o mesmo executável são somados.
3. **Divide a energia da GPU** pelo tempo de GPU de cada processo. Abrir esses contadores custa cerca de 0,5 s de CPU, então isso só acontece quando a GPU passa de 0,3 W. Antes disso, o gasto dela conta como chip. Só as instâncias da GPU integrada entram: o contador também lista a NPU, placas dedicadas e o renderizador por software, que o medidor não cobre ou já conta nos núcleos. O acumulado pode ser negativo, então só a diferença entre leituras é usada.

Os ciclos ocupados que nenhum processo vivo explica aparecem como "já encerrados e interrupções". É o caso de compiladores, que abrem e fecham entre duas leituras.

O que o RAPL não cobre é a diferença entre a potência da bateria e a do processador com a memória: tela, disco, rádio, placa de vídeo dedicada e perdas. Na tomada, essa parte é desconhecida.

A divisão exige o canal dos núcleos (`PP0`), que existe nos processadores Intel. Sem ele a seção mostra `n/d`.

A estimativa trata todos os ciclos como iguais. Num processador híbrido, um ciclo num núcleo de desempenho gasta mais que num núcleo eficiente, então programas pesados podem estar subestimados. O aumento de consumo do resto do chip causado por um programa também fica em "chip e memória".

### Taxa C

Quando o firmware usa mAh, o driver converte a corrente em potência pela tensão medida, mas converte as capacidades pela tensão nominal. Dividir uma pela outra daria um erro igual à razão entre as duas tensões. Com a nominal conhecida, a taxa é calculada como corrente sobre capacidade em Ah.

### Dígitos de sete segmentos

Numa bandeja a 100 % de escala, o ícone tem 16 × 16 pixels. Fontes comuns borram nesse tamanho. Os segmentos são retângulos alinhados aos pixels, legíveis de 16 px para cima, e o painel usa os mesmos dígitos no tema terminal.

### Temas

Um `Theme` reúne as cores e diz se a aparência é de terminal. O painel é o mesmo em todos; só no terminal entram os dígitos de sete segmentos, a letra monoespaçada, o brilho e o cursor. Nos outros a cor marca estado e medida: azul no uso normal, verde carregando, âmbar e vermelho nos alertas.

Os ícones da bandeja usam as cores do mesmo tema. A barra de tarefas tem o próprio modo claro ou escuro, separado do modo dos aplicativos. Se o tema escolhido for o oposto dela, o ícone ganha um fundo da cor do tema, porque sem ele os algarismos sumiriam. Em "Igual ao do Windows", o ícone segue a barra e nunca precisa de fundo.

`Panel::render` desenha em qualquer destino do Direct2D. A ferramenta `battcellscope_shots` usa isso para gerar imagens dos três temas e dos estados principais, nos dois idiomas, com dados de demonstração.

### Vários ícones na bandeja

Cada informação escolhida tem o próprio ícone, em vez de um ícone que alterna entre elas: assim cada valor fica sempre no mesmo lugar. O número de cada `Metric` é o identificador do ícone para o Windows, que lembra a posição de cada um, e também o bit gravado nas preferências. Por isso ele não pode mudar.

O último ícone não pode ser desligado, porque sem ele não haveria como abrir o menu.

### Plano e modo de energia

São duas coisas no Windows 11. O plano é o esquema clássico, que o fabricante pode renomear. O modo é o que se escolhe nas Configurações, e a economia de energia ou um jogo podem mudá-lo sozinhos. O painel mostra os dois. O app não consulta: o Windows avisa quando algum muda.

### Idiomas

Todos os textos ficam numa tabela por idioma em `src/text.cpp`, escolhida uma vez na abertura: português se o Windows estiver em português, inglês nos demais casos. O separador decimal, a data e a hora seguem a região configurada, que pode ser diferente do idioma. Os testes conferem se nenhum texto falta e se os modelos com `{}` funcionam nos dois.

Os textos do pacote ficam em `packaging/Strings`.

### Um executável, duas formas de distribuir

O mesmo `BattCellScope.exe` vai no pacote da Microsoft Store e no zip portátil. Ele descobre em qual está com `GetCurrentPackageFullName`, e só o início automático muda:

- **No pacote**, usa a `StartupTask` declarada no manifesto. A chave `Run` do Registro ficaria isolada dentro do pacote. Se o usuário desativar a tarefa nas Configurações, só ele pode reativá-la, e o menu abre a página certa.
- **Fora dele**, usa a chave `Run`, com o argumento `--bandeja`.

Ao ser aberto pelo usuário, o app mostra o painel. Aberto pelo Windows, fica só no ícone.

Quando a loja atualiza o app, o Windows o fecha. `RegisterApplicationRestart` faz com que ele volte.

## Janela

Uma única janela oculta recebe os eventos da bandeja, de energia e as leituras, e também é o painel. Ela não é `HWND_MESSAGE`, porque janelas desse tipo não recebem o aviso `TaskbarCreated`, usado para recriar o ícone quando o Explorer reinicia.
