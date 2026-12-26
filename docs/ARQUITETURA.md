# Arquitetura

O battinfo é um executável Win32 único em C++20, sem dependências além do Windows.

```
driver da bateria ──IOCTL──> Monitor (thread) ──PostMessage──> App (thread de UI)
                                                                 ├─ CellInference
                                                                 ├─ History
                                                                 ├─ Tray  (ícone)
                                                                 └─ Panel (Direct2D)
```

| Arquivo | Responsabilidade |
|---|---|
| `src/battery.*` | Abre o battery class driver e lê dados fixos e estado |
| `src/monitor.*` | Thread de leitura, intervalo e pausa |
| `src/cells.*` | Inferência do número de células e da tensão nominal |
| `src/history.*` | Amostras, média móvel de potência e estimativas de tempo |
| `src/segments.*` | Dígitos de sete segmentos e desenho do ícone |
| `src/tray.*` | Área de notificação |
| `src/panel.*` | Desenho do painel |
| `src/settings.*` | Registro do Windows |
| `src/main.cpp` | Janela, mensagens, menu e ligação entre as partes |

`cells`, `history` e `segments` não dependem do Windows. São eles que `tests/tests.cpp` cobre.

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

A estimativa do Windows usa a potência instantânea e oscila muito. O battinfo usa uma média exponencial com constante de 3 minutos, que recomeça quando o fluxo inverte ou depois de uma suspensão. Até completar os 3 minutos ela é uma média simples, para a primeira leitura não dominar o resultado. O valor instantâneo aparece ao lado, como "No ritmo atual".

O gráfico não liga pontos separados por mais de 45 segundos: ali não houve medição.

### Taxa C

Quando o firmware usa mAh, o driver converte a corrente em potência pela tensão medida, mas converte as capacidades pela tensão nominal. Dividir uma pela outra daria um erro igual à razão entre as duas tensões. Com a nominal conhecida, a taxa é calculada como corrente sobre capacidade em Ah.

### Dígitos de sete segmentos

Numa bandeja a 100 % de escala, o ícone tem 16 × 16 pixels. Fontes comuns borram nesse tamanho. Os segmentos são retângulos alinhados aos pixels, legíveis de 16 px para cima, e o painel usa os mesmos dígitos.

## Janela

Uma única janela oculta recebe os eventos da bandeja, de energia e as leituras, e também é o painel. Ela não é `HWND_MESSAGE`, porque janelas desse tipo não recebem o aviso `TaskbarCreated`, usado para recriar o ícone quando o Explorer reinicia.
