# Como o número de células é inferido

O driver de bateria do Windows entrega a tensão do pack, a capacidade e a potência. Ele não entrega o número de células em série nem a tensão nominal. O BattCellScope chega ao número por duas evidências independentes e só declara confiança alta quando elas concordam.

## Evidência 1: tensão medida e estado de carga

Uma célula de íons de lítio tem uma tensão esperada para cada nível de carga. O BattCellScope divide a tensão do pack por 1 a 6 e escolhe a contagem cujo resultado mais se aproxima dessa curva.

A curva fica no meio do caminho entre células de 4,20 V e de alta tensão (até 4,50 V). Ela não precisa ser precisa: a 86 % de carga, um pack de 17,0 V dá 4,25 V por célula em 4S, contra 5,67 V em 3S e 3,40 V em 5S. Só uma contagem é plausível.

Cada leitura vale um voto, e a contagem mais votada vence. Um pico de carga isolado não muda o resultado.

## Evidência 2: a tensão nominal escondida no arredondamento

O padrão ACPI permite que o firmware informe a capacidade em mWh ou em mAh. Quando ele usa mAh, o driver do Windows converte:

```
mWh = round(mAh × Vnominal / 1000)
```

O valor em mAh é inteiro, então toda capacidade em mWh cai num reticulado cujo passo é a tensão nominal. Com 15,6 V, as leituras andam em passos de 15 ou 16 mWh.

O BattCellScope faz o caminho inverso. Ele junta pelo menos doze capacidades distintas (projeto, cheia, alerta e as restantes que for lendo) e testa cada tensão, de 1 em 1 mV, até achar a que explica todas.

Exemplo real, de um notebook 4S:

| Grandeza | Lida (mWh) | Recuperada |
|---|---|---|
| Projeto | 65848 | 4221 mAh |
| Cheia | 67813 | 4347 mAh |
| Alerta | 671 | 43 mAh |
| Tensão nominal | não informada | 15,600 V |

Com 15,6 V nominais, 4 células dão 3,90 V cada, típico de células de alta tensão.

### Falsas soluções descartadas

- **Submúltiplos:** 7,8 V e 5,2 V também explicam as leituras acima. A busca se limita a 78 % a 125 % da tensão medida, o que os elimina.
- **Firmware em mWh:** passos de 10 mWh imitam um pack de 10,000 V. Só são aceitas tensões que deem de 3,55 V a 3,95 V por célula em alguma contagem, e 10,0 V não dá.
- **Coincidência:** em packs de 1S e 2S o passo é pequeno, e poucas leituras em mWh cairiam no reticulado por acaso. Por isso o mínimo de doze.
- **Evidência insuficiente:** se mais de um grupo de tensões explica as leituras, o BattCellScope não escolhe nenhum.

Quando o firmware usa mWh, esta evidência não existe. A tensão nominal fica como `n/d`, os valores em mAh são omitidos e a confiança para em média.

## Confiança

| Situação | Confiança |
|---|---|
| As duas evidências concordam | Alta |
| Só a tensão medida está disponível | Média |
| As evidências discordam | Baixa |
| Só a tensão nominal está disponível | Baixa |

Na discordância vale a contagem da tensão nominal, desde que ela dê entre 2,5 V e 4,6 V por célula. A curva da evidência 1 é de repouso: uma bateria quase vazia recebendo carga tem a tensão elevada e parece ter uma célula a mais.

A tensão nominal recuperada fica salva em `HKCU\Software\BattCellScope`, associada à bateria. Assim, a confiança alta volta logo na próxima abertura.

## O que não dá para saber

- **Tensão de cada célula:** quem mede é o circuito de proteção dentro do pack. No notebook usado no desenvolvimento, as tabelas ACPI não expõem esse dado.
- **Células em paralelo:** 4S1P e 4S2P têm a mesma tensão. Os dados disponíveis não os distinguem.
