/* Trabalho 2 - Sistemas Distribuídos (UESC)
 * Aluno: João Pedro França Chaves Oliveira
 *
 * Algoritmo de Berkeley para sincronização de relógios com MPI.
 * O processo 0 é o mestre (daemon de tempo) e os demais são escravos.
 * Funciona para qualquer quantidade de processos, definida no mpirun.
 */
#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <math.h>

// Tags das mensagens trocadas entre o mestre e os escravos.
enum { PEDIDO = 1, RESPOSTA, AJUSTE };

// Relógios que se afastam da mediana por mais que isso (em segundos)
// são considerados defeituosos e ficam fora do cálculo da média.
#define LIMIAR 60.0

static double base, inicio, desvio;
static MPI_Status status;

/* Como todos os processos podem rodar na mesma máquina, cada um simula um
 * relógio próprio: hora física inicial + tempo decorrido + um desvio local. */
double relogio(void)
{
    return base + (MPI_Wtime() - inicio) + desvio;
}

// Mostra uma hora (em segundos) no formato HH:MM:SS.mmm.
void mostrar_hora(double t)
{
    time_t s = (time_t)t;
    struct tm *h = localtime(&s);
    printf("%02d:%02d:%02d.%03d", h->tm_hour, h->tm_min, h->tm_sec,
           (int)((t - (double)s) * 1000));
}

/* O mestre consulta a hora de cada escravo, um por vez, e mede o tempo de
 * ida e volta (RTT). Supondo ida e volta com a mesma duração, quando a
 * resposta chega o escravo marca aproximadamente hora + RTT/2. */
void consultar(int n, double *dif, double *rtt)
{
    dif[0] = rtt[0] = 0; // a diferença do mestre para ele mesmo é zero
    for (int i = 1; i < n; i++) {
        double hora;
        double t0 = MPI_Wtime();
        MPI_Send(NULL, 0, MPI_INT, i, PEDIDO, MPI_COMM_WORLD);
        MPI_Recv(&hora, 1, MPI_DOUBLE, i, RESPOSTA, MPI_COMM_WORLD, &status);
        rtt[i] = MPI_Wtime() - t0;
        dif[i] = hora + rtt[i] / 2 - relogio();
    }
}

// O escravo aguarda um pedido do mestre e responde com a sua hora.
void responder(void)
{
    MPI_Recv(NULL, 0, MPI_INT, 0, PEDIDO, MPI_COMM_WORLD, &status);
    double hora = relogio();
    MPI_Send(&hora, 1, MPI_DOUBLE, 0, RESPOSTA, MPI_COMM_WORLD);
}

int comparar(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

// Dispersão: maior diferença menos a menor, entre todos os relógios.
double dispersao(int n, const double *dif)
{
    double menor = dif[0], maior = dif[0];
    for (int i = 1; i < n; i++) {
        if (dif[i] < menor) menor = dif[i];
        if (dif[i] > maior) maior = dif[i];
    }
    return maior - menor;
}

void mestre(int n)
{
    double *dif = malloc(n * sizeof(double));
    double *rtt = malloc(n * sizeof(double));
    double *ordenado = malloc(n * sizeof(double));
    if (!dif || !rtt || !ordenado)
        MPI_Abort(MPI_COMM_WORLD, 1);

    // 1. Consulta os relógios de todos os nós.
    double agora = relogio();
    consultar(n, dif, rtt);
    double antes = dispersao(n, dif);

    // 2. A mediana é resistente a valores discrepantes e
    //    serve de referência para identificar os relógios defeituosos.
    for (int i = 0; i < n; i++)
        ordenado[i] = dif[i];
    qsort(ordenado, n, sizeof(double), comparar);
    double mediana = (n % 2) ? ordenado[n / 2]
                             : (ordenado[n / 2 - 1] + ordenado[n / 2]) / 2;

    // 3. Média das diferenças dos relógios aceitos,
    //    incluindo o mestre caso ele esteja dentro do limiar.
    double soma = 0;
    int aceitos = 0;
    for (int i = 0; i < n; i++)
        if (fabs(dif[i] - mediana) <= LIMIAR) {
            soma += dif[i];
            aceitos++;
        }

    // Sem uma maioria de relógios próximos não há referência confiável
    // (ex.: dois relógios distantes), então nenhum relógio é ajustado.
    int sincronizar = aceitos > n / 2;
    double media = sincronizar ? soma / aceitos : 0;

    printf("Algoritmo de Berkeley com %d processos\n", n);
    printf("Hora do mestre na consulta: ");
    mostrar_hora(agora);
    printf("\n\nNo  Hora estimada  RTT(ms)  Diferenca(s)  Situacao    Ajuste(s)\n");

    // 4. Cada nó recebe o AJUSTE relativo (média - sua diferença), e não a
    //    hora correta: assim o atraso desta mensagem não gera erro.
    //    Os relógios descartados também são corrigidos.
    for (int i = 0; i < n; i++) {
        double ajuste = sincronizar ? media - dif[i] : 0;
        printf("%2d  ", i);
        mostrar_hora(agora + dif[i]);
        printf(" %8.3f %+13.3f  %-10s %+10.3f\n", rtt[i] * 1000, dif[i],
               fabs(dif[i] - mediana) <= LIMIAR ? "aceito" : "descartado", ajuste);
        if (i == 0)
            desvio += ajuste; // o mestre também ajusta o próprio relógio
        else
            MPI_Send(&ajuste, 1, MPI_DOUBLE, i, AJUSTE, MPI_COMM_WORLD);
    }

    if (sincronizar)
        printf("\nMediana: %+.3f s | Media de %d relogios aceitos: %+.3f s\n",
               mediana, aceitos, media);
    else
        printf("\nSem maioria de relogios proximos: nenhum ajuste aplicado.\n");

    // 5. Nova consulta para comprovar o efeito da sincronização.
    consultar(n, dif, rtt);
    printf("\nNo  Diferenca depois(s)\n");
    for (int i = 0; i < n; i++)
        printf("%2d  %+18.6f\n", i, dif[i]);
    printf("\nDispersao antes:  %.6f s\n", antes);
    printf("Dispersao depois: %.6f s\n", dispersao(n, dif));

    free(dif);
    free(rtt);
    free(ordenado);
}

int main(int argc, char **argv)
{
    int id, n;
    MPI_Init(&argc, &argv);
    MPI_Comm_rank(MPI_COMM_WORLD, &id);
    MPI_Comm_size(MPI_COMM_WORLD, &n);

    // Argumento opcional: ID de um nó com o relógio adiantado em uma hora.
    long defeituoso = -1;
    if (argc == 2) {
        char *fim;
        defeituoso = strtol(argv[1], &fim, 10);
        if (fim == argv[1] || *fim != '\0' || defeituoso < 0 || defeituoso >= n)
            argc = 0; // marca o argumento como inválido
    }
    if (argc != 1 && argc != 2) {
        if (id == 0)
            fprintf(stderr, "Uso: mpirun -np N ./berkeley [id_defeituoso]\n");
        MPI_Finalize();
        return 1;
    }

    // Inicializa o relógio simulado com um desvio aleatório de -30 a +30 s.
    struct timespec ts;
    timespec_get(&ts, TIME_UTC);
    base = ts.tv_sec + ts.tv_nsec / 1e9;
    inicio = MPI_Wtime();
    srand((unsigned)time(NULL) + (unsigned)id * 7919u);
    desvio = 60.0 * rand() / RAND_MAX - 30.0;
    if (id == defeituoso)
        desvio += 3600.0;

    if (n == 1)
        printf("Apenas um processo: nao ha relogios a sincronizar.\n");
    else if (id == 0)
        mestre(n);
    else {
        // O escravo responde à consulta, aplica o ajuste recebido e
        // responde à segunda consulta, usada para verificar o resultado.
        double ajuste;
        responder();
        MPI_Recv(&ajuste, 1, MPI_DOUBLE, 0, AJUSTE, MPI_COMM_WORLD, &status);
        desvio += ajuste;
        responder();
    }

    MPI_Finalize();
    return 0;
}
