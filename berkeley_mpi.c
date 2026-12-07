/* Trabalho 2 - Sistemas Distribuídos (UESC)
 * Aluno: João Pedro França Chaves Oliveira
 * Berkeley com MPI: processo 0 mestre; demais processos escravos.
 */
#include <mpi.h> // Comunicação e cronômetro MPI.
#include <stdio.h> // Leitura do teclado e saída no terminal.
#include <stdlib.h> // Alocação de memória e qsort.
#include <string.h> // Cópia de vetores e validação de texto.
#include <math.h> // Valor absoluto, arredondamento e resto de divisão real.

enum { PEDIDO = 1, RESPOSTA, AJUSTE }; // Tags (tipos de mensagem): 1, 2 e 3.

// Limite de distância da mediana para participar da média (segundos).
// É digitado no início: use um valor maior que as diferenças esperadas.
static double limiar;

static double base, inicio, desvio; // Hora inicial, início da contagem e ajuste acumulado.

// Relógio simulado: hora inicial digitada + tempo decorrido + ajuste.
double relogio(void)
{
    return base + (MPI_Wtime() - inicio) + desvio; // MPI_Wtime mede duração local.
}

// Mostra uma hora (em segundos) no formato HH:MM:SS.mmm.
void mostrar_hora(double t)
{
    long long ms = llround(t * 1000) % 86400000; // Arredonda para milissegundos; exibe apenas a hora do dia.
    if (ms < 0) ms += 86400000; // Normaliza horários negativos.
    int s = (int)(ms / 1000); // Separa os segundos inteiros.
    printf("%02d:%02d:%02d.%03d", s / 3600, (s / 60) % 60, s % 60, // %02d: dois dígitos.
           (int)(ms % 1000)); // Fração de segundo em milissegundos.
}

// Consulta os n nós: dif guarda diferenças (s) e rtt, atrasos de ida e volta (s).
void consultar(int n, double *dif, double *rtt)
{
    // Send: buffer, quantidade, tipo, destino, tag e grupo (COMM_WORLD: todos).
    // Recv: buffer, quantidade, tipo, origem, tag, grupo e status (IGNORE dispensa metadados).
    dif[0] = rtt[0] = 0; // a diferença do mestre para ele mesmo é zero
    for (int i = 1; i < n; i++) { // Consulta somente os escravos.
        double hora; // Recebe a hora do escravo.
        double t0 = MPI_Wtime(); // Instante antes do envio.
        MPI_Send(NULL, 0, MPI_INT, i, PEDIDO, MPI_COMM_WORLD); // pedido sem dados
        MPI_Recv(&hora, 1, MPI_DOUBLE, i, RESPOSTA, MPI_COMM_WORLD, MPI_STATUS_IGNORE);
        rtt[i] = MPI_Wtime() - t0; // RTT: tempo total de ida e volta.
        dif[i] = hora + rtt[i] / 2 - relogio(); // Compensa metade do RTT e compara ao mestre.
        // Relógio de 24 h: usa a menor distância (23:59:58 e 00:00:02 diferem 4 s, não 86396 s).
        dif[i] = remainder(dif[i], 86400.0);
    }
}

// O escravo aguarda um pedido do mestre e responde com a sua hora.
void responder(void)
{
    MPI_Recv(NULL, 0, MPI_INT, 0, PEDIDO, MPI_COMM_WORLD, MPI_STATUS_IGNORE); // Espera o mestre.
    double hora = relogio(); // Lê a hora local ao receber o pedido.
    MPI_Send(&hora, 1, MPI_DOUBLE, 0, RESPOSTA, MPI_COMM_WORLD); // Devolve um double.
}

// Comparador chamado pelo qsort: a e b são endereços genéricos.
int comparar(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b; // Converte e lê os valores dos ponteiros.
    return (x > y) - (x < y); // -1, 0 ou 1; ordena em ordem crescente.
}

// Abre o círculo de 24 h no maior intervalo vazio, evitando cortar um grupo próximo.
void alinhar(int n, double *dif, double *ordenado)
{
    memcpy(ordenado, dif, (size_t)n * sizeof(double)); // Copia para não alterar a ordem dos nós.
    qsort(ordenado, (size_t)n, sizeof(double), comparar); // Ordena as diferenças em volta do círculo.
    // Começa pelo intervalo que dá a volta (do maior valor até o menor, passando pela meia-noite).
    double corte = ordenado[0], maior = corte + 86400.0 - ordenado[n - 1];
    for (int i = 1; i < n; i++) // Procura o maior intervalo entre vizinhos.
        if (ordenado[i] - ordenado[i - 1] > maior) {
            maior = ordenado[i] - ordenado[i - 1]; // Novo maior intervalo vazio.
            corte = ordenado[i]; // O círculo será aberto logo antes deste valor.
        }
    for (int i = 0; i < n; i++) // Valores antes do corte dão uma volta (+24 h).
        if (dif[i] < corte) dif[i] += 86400.0;
    double origem = dif[0]; // Mantém a diferença do mestre igual a zero.
    for (int i = 0; i < n; i++) dif[i] -= origem;
}

// Dispersão: extensão do menor arco que contém todos os relógios.
double dispersao(int n, const double *dif)
{
    double menor = dif[0], maior = dif[0]; // Começa pelo mestre.
    for (int i = 1; i < n; i++) { // Busca os extremos no vetor.
        if (dif[i] < menor) menor = dif[i];
        if (dif[i] > maior) maior = dif[i];
    }
    return maior - menor; // Distância entre os relógios extremos.
}
// Executa a rodada de Berkeley no coordenador.
void mestre(int n)
{
    double *dif = malloc(3 * sizeof(double) * (size_t)n); // Reserva espaço para 3 vetores de n doubles.
    if (!dif) MPI_Abort(MPI_COMM_WORLD, 1); // Encerra todos se faltar memória.
    double *rtt = dif + n, *ordenado = rtt + n; // Divide a alocação em três vetores.

    // 1. Consulta os relógios de todos os nós.
    double agora = relogio(); // Instante de referência para mostrar as horas.
    consultar(n, dif, rtt); // Preenche os vetores por índice do nó.
    alinhar(n, dif, ordenado); // Evita separar relógios próximos na virada do dia.
    double antes = dispersao(n, dif); // Guarda a dispersão inicial.
    // 2. Ordena uma cópia das diferenças para calcular a mediana.
    memcpy(ordenado, dif, (size_t)n * sizeof(double)); // Preserva índices dos nós em dif.
    qsort(ordenado, (size_t)n, sizeof(double), comparar); // Ordena a cópia usando o comparador.
    // n % 2 testa se n é ímpar; ?: escolhe centro ou média dos dois centros.
    double mediana = (n % 2) ? ordenado[n / 2]
                             : (ordenado[n / 2 - 1] + ordenado[n / 2]) / 2;

    // 3. Média das diferenças aceitas, incluindo o mestre se estiver no limiar.
    double soma = 0; // Soma das diferenças aceitas.
    int aceitos = 0; // Quantidade de relógios aceitos.
    for (int i = 0; i < n; i++)
        if (fabs(dif[i] - mediana) <= limiar) { // fabs remove o sinal para medir distância.
            soma += dif[i]; // Soma a diferença com seu sinal.
            aceitos++; // Conta apenas quem participa da média.
        }

    // Sem maioria próxima da mediana, não aplica correções.
    int sincronizar = aceitos > n / 2; // Exige maioria estrita.
    double media = sincronizar ? soma / aceitos : 0; // Evita divisão por zero sem maioria.

    printf("\nAlgoritmo de Berkeley com %d processos (limiar: %g s)\n\n", n, limiar);
    printf("No  Hora estimada  RTT(ms)  Diferenca(s)  Situacao    Ajuste(s)\n");
    // 4. Envia a correção relativa (média - diferença), inclusive aos descartados.
    for (int i = 0; i < n; i++) {
        double ajuste = sincronizar ? remainder(media - dif[i], 86400.0) : 0; // Correção positiva adianta; negativa atrasa.
        printf("%2d  ", i);
        mostrar_hora(agora + dif[i]); // Hora estimada do nó na mesma referência.
        printf(" %8.3f %+13.3f  %-10s %+10.3f\n", rtt[i] * 1000, dif[i],
               fabs(dif[i] - mediana) <= limiar ? "aceito" : "descartado", ajuste);
        if (i == 0)
            desvio += ajuste; // O mestre corrige seu próprio relógio.
        else
            MPI_Send(&ajuste, 1, MPI_DOUBLE, i, AJUSTE, MPI_COMM_WORLD); // Envia o ajuste relativo.
    }

    if (sincronizar)
        printf("\nMediana: %+.3f s | Media de %d relogios aceitos: %+.3f s\n",
               mediana, aceitos, media);
    else
        printf("\nSem maioria de relogios proximos: nenhum ajuste aplicado.\n");

    // 5. Nova consulta para comprovar o efeito da sincronização.
    agora = relogio(); // Nova referência após corrigir o mestre.
    consultar(n, dif, rtt); // Preenche os vetores por índice do nó.
    alinhar(n, dif, ordenado); // Mesmo alinhamento da primeira consulta.
    printf("\nNo  Hora estimada  Diferenca depois(s)\n");
    for (int i = 0; i < n; i++) {
        printf("%2d  ", i);
        mostrar_hora(agora + dif[i]); // Hora estimada do nó na mesma referência.
        printf("  %+18.6f\n", dif[i]);
    }
    printf("\nDispersao antes:  %.6f s\nDispersao depois: %.6f s\n",
           antes, dispersao(n, dif));

    free(dif); // libera os três vetores
}

// Somente o mestre lê o teclado (limiar e horários); distribui os horários com MPI.
int ler_horarios(int id, int n)
{
    double *horas = NULL; // Vetor de horários iniciais (só no mestre).
    int valido = 1; // 1 = entrada válida; 0 = inválida.
    if (id == 0) {
        horas = malloc((size_t)n * sizeof(double)); // Uma hora por processo.
        if (!horas) MPI_Abort(MPI_COMM_WORLD, 1);
        char linha[64], *resto; // Linha digitada e o que sobra após o número.
        printf("Limiar de descarte em segundos: ");
        fflush(stdout); // Mostra o pedido antes de aguardar a entrada.
        limiar = fgets(linha, sizeof(linha), stdin) && strchr(linha, '\n')
            ? strtod(linha, &resto) : 0; // Converte o texto em número.
        if (limiar <= 0 || !isfinite(limiar) || (strcmp(resto, "\n") && strcmp(resto, "\r\n"))) { // Só aceita número positivo.
            fprintf(stderr, "Limiar invalido. Use um numero de segundos maior que zero.\n");
            valido = 0;
        }
        for (int i = 0; valido && i < n; i++) { // Só lê os horários se o limiar for válido.
            char texto[32];
            int h, m, s, fim; // Hora, minuto, segundo e caracteres lidos.
            printf("Hora inicial do no %d (HH:MM:SS): ", i);
            fflush(stdout); // Mostra o pedido antes de aguardar a entrada.
            if (!fgets(texto, sizeof(texto), stdin) || // Lê uma linha; detecta fim da entrada.
                sscanf(texto, "%2d:%2d:%2d%n", &h, &m, &s, &fim) != 3 || // Lê 3 números; %n conta caracteres.
                fim != 8 || strspn(texto, "0123456789:") != 8 || // Exige 8 caracteres válidos.
                (texto[8] && strcmp(texto + 8, "\n") && strcmp(texto + 8, "\r\n")) || // Rejeita sufixos.
                h < 0 || h > 23 || m < 0 || m > 59 || s < 0 || s > 59) { // Valida os limites de cada campo.
                fprintf(stderr, "Horario invalido ou entrada incompleta. Use HH:MM:SS.\n");
                valido = 0;
                break;
            }
            horas[i] = h * 3600 + m * 60 + s; // Converte o horário em segundos.
        }
    }
    MPI_Bcast(&valido, 1, MPI_INT, 0, MPI_COMM_WORLD); // Informa a validade da entrada a todos.
    // Scatter entrega a hora de índice id ao rank id; &base indica onde gravar.
    if (valido) MPI_Scatter(horas, 1, MPI_DOUBLE, &base, 1, MPI_DOUBLE, 0, MPI_COMM_WORLD);
    free(horas); // Libera o vetor; free(NULL) é seguro.
    return valido; // Permite finalizar todos se a entrada falhar.
}

int main(int argc, char **argv)
{
    int id, n; // ID deste processo e total de processos.
    MPI_Init(&argc, &argv); // Inicializa o ambiente MPI.
    MPI_Comm_rank(MPI_COMM_WORLD, &id); // Obtém o ID (rank) do processo.
    MPI_Comm_size(MPI_COMM_WORLD, &n); // Obtém a quantidade definida no mpirun.

    if (argc != 1 || !ler_horarios(id, n)) { // Sem argumentos extras; lê os horários.
        if (argc != 1 && id == 0) fprintf(stderr, "Uso: mpirun -np N ./berkeley\n");
        MPI_Finalize(); // Encerra o ambiente MPI.
        return 1;
    }
    MPI_Barrier(MPI_COMM_WORLD); // Espera todos antes de iniciar a contagem.
    inicio = MPI_Wtime(); // Cada relógio começa a avançar a partir daqui.

    if (n == 1)
        printf("Apenas um processo: nao ha relogios a sincronizar.\n");
    else if (id == 0)
        mestre(n); // Somente o rank 0 coordena a sincronização.
    else { // Protocolo executado pelos escravos.
        double ajuste;
        responder(); // Primeira consulta.
        // Aguarda a correção enviada pelo mestre (rank 0).
        MPI_Recv(&ajuste, 1, MPI_DOUBLE, 0, AJUSTE, MPI_COMM_WORLD, MPI_STATUS_IGNORE);
        desvio += ajuste; // Aplica a correção ao relógio local.
        responder(); // Segunda consulta, após aplicar o ajuste.
    }

    MPI_Finalize(); // Encerra o ambiente MPI.
    return 0;
}
