# Trabalho 2: Algoritmo de Berkeley com MPI

**Disciplina:** Sistemas Distribuídos (UESC)
**Aluno:** João Pedro França Chaves Oliveira

## Objetivo

Implementar o algoritmo de Berkeley para sincronizar os relógios de uma quantidade qualquer de processos usando MPI. Assim como no exemplo de multiplicação de matrizes, o processo 0 é o mestre (daemon de tempo) e os demais são os escravos.

## Compilação e execução

É necessário ter o Open MPI instalado (no Ubuntu: `openmpi-bin` e `libopenmpi-dev`).

```bash
make                                   # compila
mpirun -np 4 ./berkeley                # 4 processos
mpirun --oversubscribe -np 8 ./berkeley  # mais processos que núcleos
mpirun -np 4 ./berkeley 2              # processo 2 com o relógio adiantado 1 hora
make test                              # executa os testes
```

O número de processos é definido por `-np`. O argumento opcional é o ID de um processo cujo relógio começa adiantado em uma hora, para simular um relógio defeituoso.

## Funcionamento

**Relógios simulados.** Como os processos rodam na mesma máquina, todos leriam o mesmo relógio. Por isso cada processo simula o seu: hora física inicial + tempo decorrido (`MPI_Wtime`) + um desvio aleatório entre −30 s e +30 s.

**Passos do mestre:**

1. **Consulta:** pede a hora a cada escravo e mede o tempo de ida e volta (RTT). Supondo que a ida e a volta demoram o mesmo tempo, a diferença do escravo *i* em relação ao mestre é `d_i = hora_recebida + RTT/2 − hora_do_mestre`. A diferença do mestre é zero.
2. **Relógios defeituosos:** calcula a mediana das diferenças. Os relógios que se afastam dela por mais de 60 s ficam fora da média. A mediana é usada porque é resistente a valores discrepantes, embora não seja imune a eles.
3. **Média:** calcula a média das diferenças aceitas, incluindo a do mestre caso ele esteja dentro do limiar.
4. **Ajuste:** envia a cada escravo o valor `média − d_i`, que ele soma ao seu relógio. O mestre aplica o próprio ajuste. Os relógios descartados também são corrigidos.
5. **Verificação:** consulta os relógios de novo e mostra a dispersão (maior diferença − menor diferença) antes e depois.

O mestre envia o **ajuste**, e não a hora correta. Se enviasse a hora, ela já estaria atrasada quando a mensagem chegasse; somar um ajuste dá o mesmo resultado em qualquer momento.

Se não houver uma maioria de relógios próximos (por exemplo, apenas dois processos e um deles defeituoso), não há como saber qual relógio está certo. Nesse caso nenhum ajuste é aplicado.

## Exemplo

`mpirun -np 5 ./berkeley 2`:

```
Algoritmo de Berkeley com 5 processos
Hora do mestre na consulta: 22:23:55.257

No  Hora estimada  RTT(ms)  Diferenca(s)  Situacao    Ajuste(s)
 0  22:23:55.257    0.000        +0.000  aceito         -6.667
 1  22:24:25.580    0.184       +30.322  aceito        -36.989
 2  23:23:26.398    0.021     +3571.141  descartado  -3577.807
 3  22:23:26.667    0.019       -28.590  aceito        +21.924
 4  22:23:26.859    0.024       -28.399  aceito        +21.732

Mediana: +0.000 s | Media de 4 relogios aceitos: -6.667 s

No  Diferenca depois(s)
 0           +0.000000
 1           -0.000116
 2           -0.000017
 3           -0.000019
 4           +0.000001

Dispersao antes:  3599.731116 s
Dispersao depois: 0.000117 s
```

Conferência: média = (0 + 30,322 − 28,590 − 28,399) / 4 = −6,667 s. O ajuste do nó 1 é −6,667 − 30,322 = −36,989 s. O nó 2 ficou fora da média, mas também foi corrigido.

## Testes

O `testar.sh` executa o programa com 1, 2, 3, 4, 5, 8 e 12 processos, com um escravo defeituoso, com o mestre defeituoso, com dois relógios distantes (sem maioria) e com argumentos inválidos. Todos passaram com Open MPI 4.1.6.

## Limitações

- A estimativa `hora + RTT/2` supõe que os atrasos de ida e volta sejam iguais. A assimetria desses atrasos pode introduzir erros na sincronização.
- O ajuste negativo é aplicado de uma vez, então o relógio pode voltar no tempo. Em um sistema real isso é evitado desacelerando o relógio até absorver a correção.
- É feita uma única rodada. Na prática, o daemon repete a sincronização periodicamente, porque os relógios voltam a se afastar.

## Referência

TANENBAUM, A. S.; STEEN, M. van. *Sistemas Distribuídos: princípios e paradigmas*. 2. ed. Pearson, 2007.
