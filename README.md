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

A opção `-np` define a quantidade de processos. O mestre solicita primeiro o **limiar de descarte**, em segundos, e depois um horário inicial para cada nó, inclusive para si, no formato **HH:MM:SS** (24 horas). Relógios que se afastam da mediana por mais que o limiar ficam fora da média; para não descartar ninguém, use um limiar maior que as diferenças digitadas. Não há geração aleatória. Valores inválidos ou entrada incompleta encerram o programa com uma mensagem de erro.

## Exemplo de entrada

```text
Limiar de descarte em segundos: 60
Hora inicial do no 0 (HH:MM:SS): 12:00:00
Hora inicial do no 1 (HH:MM:SS): 12:00:10
Hora inicial do no 2 (HH:MM:SS): 11:59:50
Hora inicial do no 3 (HH:MM:SS): 13:00:00
```

Também é possível fornecer o limiar e os horários pela entrada padrão:

```bash
printf '60\n12:00:00\n12:00:10\n11:59:50\n13:00:00\n' | mpirun -np 4 ./berkeley
```

Para esse exemplo, desprezando o pequeno erro de medição do RTT, a média das diferenças aceitas é 0 segundo e a referência comum é 12:00:00.

| Nó | Diferença | Situação | Ajuste |
|---|---:|---|---:|
| 0 | 0 s | Aceito | 0 s |
| 1 | +10 s | Aceito | -10 s |
| 2 | -10 s | Aceito | +10 s |
| 3 | +3600 s | Descartado | -3600 s |

O nó 3 não participa da média, mas recebe um ajuste. O programa mostra os horários estimados, a dispersão antes e depois e os ajustes individuais. Os valores reais podem variar ligeiramente devido à comunicação e ao escalonamento.

### Exercício do Arquivo 9

Daemon às 18:00 e relógios atrasado X, adiantado X + 20 e atrasado X + 40 minutos. Com X = 10 e limiar de 3600 s (maior que todas as diferenças):

```bash
printf '3600\n18:00:00\n17:50:00\n18:30:00\n17:10:00\n' | mpirun -np 4 ./berkeley
```

Média = (0 − 600 + 1800 − 3000) / 4 = −450 s (−7,5 min), e todos os relógios passam a marcar **17:52:30**. Com o exemplo do livro (3:00, 2:50 e 3:25), todos passam a marcar 3:05.

Com um limiar pequeno, como 60 s, não haveria maioria de relógios dentro do limiar e nenhum ajuste seria feito; por isso o limiar deve ser escolhido de acordo com as diferenças esperadas.

## Funcionamento

1. **Inicialização:** o mestre lê o limiar e todos os horários, converte os horários em segundos e distribui um para cada processo com MPI_Scatter. MPI_Bcast informa se a entrada foi válida. MPI_Barrier aproxima os instantes de início da contagem; cada relógio simulado usa sua hora inicial, o tempo decorrido de MPI_Wtime e o desvio acumulado.
2. **Consulta:** o mestre pede a hora de cada escravo e mede o tempo de ida e volta (RTT) usando MPI_Send e MPI_Recv. A diferença estimada é `d_i = hora_recebida + RTT/2 - hora_do_mestre`; a diferença do próprio mestre é zero. As diferenças são normalizadas em um círculo de 24 h e o maior intervalo vazio define o corte para ordenar as horas sem separar relógios próximos.
3. **Filtragem:** o mestre calcula a mediana das diferenças e exclui da média aquelas distantes da mediana mais que o limiar digitado. A mediana é resistente a extremos. É necessária uma maioria de nós aceitos.
4. **Média e ajuste:** calcula a média das diferenças aceitas, incluindo a do mestre caso aceito. Cada nó recebe `média - d_i` normalizado para a menor correção circular, inclusive os descartados. O mestre aplica seu próprio ajuste. Sem maioria, cada ajuste é zero.
5. **Verificação:** consulta novamente os relógios e calcula a dispersão (extensão do menor arco contendo todos os relógios), que deve se aproximar de zero após a sincronização.

O mestre envia o ajuste relativo, não uma hora absoluta que envelheceria durante a comunicação.

## Eficiência e limitações

- Memória O(n); consulta, ajustes e verificação utilizam O(n) mensagens ponto a ponto. A ordenação para calcular a mediana custa tipicamente O(n log n).
- O RTT supõe atrasos de ida e volta aproximadamente iguais. A assimetria e diferenças no início da contagem podem gerar erro residual.
- Os horários representam um ciclo de 24 horas. A dispersão é o menor arco contendo todos os relógios. O corte pelo maior intervalo vazio evita separar grupos próximos, inclusive quando o mestre está a 12 horas deles. Se os relógios estiverem distribuídos por todo o dia sem um grupo claro, a referência pode ser ambígua; o limiar e a maioria determinam se haverá ajuste.
- O programa simula os relógios, sem alterar a hora do sistema operacional. O ajuste negativo é imediato e pode fazer o relógio voltar no tempo.
- Uma rodada é executada; em sistemas reais o daemon repete a sincronização periodicamente. Um processo que deixa de responder não é simulado.

## Testes

`make test` verifica vários números de processos, o exercício do Arquivo 9 e o exemplo do livro, ajustes conhecidos, relógios discrepantes (mestre e escravo), ausência de maioria, horários próximos da meia-noite e rejeição de limiares e horários inválidos ou de entradas incompletas (inclusive sufixos e linhas longas). Os cenários de sincronização exigem dispersão final abaixo de 0,1 segundo.

## Referência

TANENBAUM, A. S.; STEEN, M. van. *Sistemas Distribuídos: princípios e paradigmas*. 2. ed. Pearson, 2007.
