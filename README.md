# Trabalho 2: Algoritmo de Berkeley com MPI

**Disciplina:** Sistemas Distribuídos (UESC)  
**Aluno:** João Pedro França Chaves Oliveira

## Objetivo

Implementar o algoritmo de Berkeley para sincronizar relógios de uma quantidade variável de processos usando MPI. O processo 0 é o mestre (daemon de tempo) e os demais são os escravos.

## Compilação e execução

Requisitos: Linux ou WSL, compilador C, Make e Open MPI com cabeçalhos de desenvolvimento (no Ubuntu: `build-essential`, `openmpi-bin` e `libopenmpi-dev`).

```bash
make
mpirun -np 4 ./berkeley
mpirun --oversubscribe -np 8 ./berkeley
make run NP=4
make test
```

A opção `-np` define a quantidade de processos. O mestre solicita um horário inicial para cada nó, inclusive para si, no formato **HH:MM:SS** (24 horas). Não há geração aleatória. Horários inválidos ou entrada incompleta encerram o programa com uma mensagem de erro. Todos os horários representam o mesmo dia simulado.

## Exemplo de entrada

```text
Hora inicial do no 0 (HH:MM:SS): 12:00:00
Hora inicial do no 1 (HH:MM:SS): 12:00:10
Hora inicial do no 2 (HH:MM:SS): 11:59:50
Hora inicial do no 3 (HH:MM:SS): 13:00:00
```

Também é possível fornecer os horários pela entrada padrão:

```bash
printf '12:00:00\n12:00:10\n11:59:50\n13:00:00\n' | mpirun -np 4 ./berkeley
```

Para esse exemplo, desprezando o pequeno erro de medição do RTT, a média das diferenças aceitas é 0 segundo e a referência comum é 12:00:00.

| Nó | Diferença | Situação | Ajuste |
|---|---:|---|---:|
| 0 | 0 s | Aceito | 0 s |
| 1 | +10 s | Aceito | -10 s |
| 2 | -10 s | Aceito | +10 s |
| 3 | +3600 s | Descartado | -3600 s |

O nó 3 não participa da média, mas recebe um ajuste. O programa mostra os horários estimados, a dispersão antes e depois e os ajustes individuais. Os valores reais podem variar ligeiramente devido à comunicação e ao escalonamento.

## Funcionamento

1. **Inicialização:** o mestre lê todos os horários, converte-os em segundos e distribui um para cada processo com MPI_Scatter. MPI_Bcast informa se a entrada foi válida. MPI_Barrier aproxima os instantes de início da contagem; cada relógio simulado usa sua hora inicial, o tempo decorrido de MPI_Wtime e o desvio acumulado.
2. **Consulta:** o mestre pede a hora de cada escravo e mede o tempo de ida e volta (RTT) usando MPI_Send e MPI_Recv. A diferença estimada é `d_i = hora_recebida + RTT/2 - hora_do_mestre`; a diferença do próprio mestre é zero.
3. **Filtragem:** o mestre calcula a mediana das diferenças e exclui da média aquelas distantes mais de 60 segundos da mediana. A mediana é resistente a extremos. É necessária uma maioria de nós aceitos.
4. **Média e ajuste:** calcula a média das diferenças aceitas, incluindo a do mestre caso aceito. Cada nó recebe `média - d_i`, inclusive os descartados. O mestre aplica seu próprio ajuste. Sem maioria, cada ajuste é zero.
5. **Verificação:** consulta novamente os relógios e calcula a dispersão (maior diferença menos menor diferença), que deve se aproximar de zero após a sincronização.

O mestre envia o ajuste relativo, não uma hora absoluta que envelheceria durante a comunicação.

## Eficiência e limitações

- Memória O(n); consulta, ajustes e verificação utilizam O(n) mensagens ponto a ponto. A ordenação para calcular a mediana custa tipicamente O(n log n).
- O RTT supõe atrasos de ida e volta aproximadamente iguais. A assimetria e diferenças no início da contagem podem gerar erro residual.
- Os horários digitados representam o mesmo dia. Por exemplo, 23:59:59 e 00:00:01 são separados por quase 24 horas na escala utilizada, não por dois segundos de dias consecutivos. A exibição volta a zero após a passagem da meia-noite.
- O programa simula os relógios, sem alterar a hora do sistema operacional. O ajuste negativo é imediato e pode fazer o relógio voltar no tempo.
- Uma rodada é executada; em sistemas reais o daemon repete a sincronização periodicamente. Um processo que deixa de responder não é simulado.

## Testes

`make test` verifica vários números de processos, ajustes conhecidos, relógios discrepantes (mestre e escravo), ausência de maioria, limites dos horários e rejeição de entradas inválidas ou incompletas (inclusive sufixos e linhas longas). Os cenários de sincronização exigem dispersão final abaixo de 0,1 segundo.

## Referência

TANENBAUM, A. S.; STEEN, M. van. *Sistemas Distribuídos: princípios e paradigmas*. 2. ed. Pearson, 2007.
