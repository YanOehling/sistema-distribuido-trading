// operacao.c — orquestrador / Process Manager (Hub-and-Spoke)
// Padroes: Process Manager, Splitter-Aggregator (Scatter-Gather), Retry, Content Enricher
// Grupo E — Yan, Raiden, Enzo Custodio — INE5645 UFSC 2026/1

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <pthread.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/time.h>
#include "protocolo.h"

// === CONFIGURACOES (ajustaveis) ===
#define MAX_TENTATIVAS     3        // tentativas max do Retry Pattern
#define INTERVALO_RETRY_US 200000   // espera entre retries: 200ms
#define TIMEOUT_SCATTER_MS 2000     // timeout do Aggregator: 2s

// --- mutexes globais ---
pthread_mutex_t mutex_log;
pthread_mutex_t mutex_id;
int proximo_id = 1;

int gerar_id() {
    pthread_mutex_lock(&mutex_id);
    int id = proximo_id++;
    pthread_mutex_unlock(&mutex_id);
    return id;
}

// --- funcao auxiliar: abre conexao TCP com um servico ---
// estrutura baseada no cliente2.c dos exemplos, encapsulada para reuso
int conectar(int porta) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in endereco;
    endereco.sin_family      = AF_INET;
    endereco.sin_addr.s_addr = inet_addr("127.0.0.1");
    endereco.sin_port        = htons(porta);
    int tam = sizeof(endereco);
    int resultado = connect(fd, (struct sockaddr *)&endereco, tam);
    if (resultado == -1) {
        perror("[OPERACAO] connect");
        close(fd);
        return -1;
    }
    return fd;
}

// --- funcao auxiliar: envia Order e recebe resposta ---
// baseada em write/read dos exemplos (servidor3.c, cliente3.c)
int trocar(int fd, Order *ordem) {
    write(fd, ordem, sizeof(Order));
    int n = read(fd, ordem, sizeof(Order));
    return (n == (int)sizeof(Order)) ? 0 : -1;
}

// --- TTL: maquina de estado do orquestrador ---
// gettimeofday/struct timeval: nao esta nos exemplos — usado para medir TTL em ms
long ms_decorridos(struct timeval *inicio) {
    struct timeval agora;
    gettimeofday(&agora, NULL);
    return (agora.tv_sec - inicio->tv_sec) * 1000L
         + (agora.tv_usec - inicio->tv_usec) / 1000L;
}

int ttl_valido(Order *ordem, struct timeval *relogio_ttl) {
    long tempo = ms_decorridos(relogio_ttl);
    if (tempo >= ordem->ttl_ms) {
        printf("[OPERACAO] #%d — TTL EXPIRADO (%ldms >= %dms)\n",
               ordem->order_id, tempo, ordem->ttl_ms);
        return 0;
    }
    return 1;
}

// ============================================================
// SPLITTER-AGGREGATOR (Scatter-Gather)
// ============================================================

// argumento para cada sub-thread do Scatter
typedef struct {
    Order requisicao;
    Order resposta;
    int   sucesso;
} ArgScatter;

// thread do Scatter: conecta ao servico de cotacao para UM ativo
void *thread_cotar(void *arg) {
    ArgScatter *dados = (ArgScatter *)arg;
    dados->sucesso = 0;

    int fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in endereco;
    endereco.sin_family      = AF_INET;
    endereco.sin_addr.s_addr = inet_addr("127.0.0.1");
    endereco.sin_port        = htons(PORTA_COTACAO);
    int tam = sizeof(endereco);

    if (connect(fd, (struct sockaddr *)&endereco, tam) == -1) {
        close(fd);
        return 0;
    }

    // timeout no read — Aggregator com Timeout (padrao Wait for All + Timeout)
    // setsockopt(SO_RCVTIMEO): nao esta nos exemplos — necessario para evitar deadlock
    struct timeval timeout;
    timeout.tv_sec  = TIMEOUT_SCATTER_MS / 1000;
    timeout.tv_usec = (TIMEOUT_SCATTER_MS % 1000) * 1000;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

    dados->resposta = dados->requisicao;
    write(fd, &dados->resposta, sizeof(Order));
    int n = read(fd, &dados->resposta, sizeof(Order));
    if (n == (int)sizeof(Order)) {
        dados->sucesso = 1;
    }

    close(fd);
    return 0;
}

// scatter_gather: dispara 2 threads (Scatter) e aguarda ambas (Gather/Aggregator)
int scatter_gather(Order *ordem) {
    pthread_t t1, t2;
    ArgScatter arg1, arg2;

    // SPLITTER: divide a ordem em 2 requisicoes independentes, uma por ativo
    arg1.requisicao = *ordem;
    // thread 1 ja tem ativo1 correto

    arg2.requisicao = *ordem;
    strncpy(arg2.requisicao.ativo1, ordem->ativo2, sizeof(arg2.requisicao.ativo1) - 1);
    // thread 2 cota ativo2 usando o campo ativo1

    printf("[OPERACAO] #%d — SCATTER: cotando %s e %s em paralelo\n",
           ordem->order_id, ordem->ativo1, ordem->ativo2);

    // SCATTER: dispara 2 threads simultaneas ao servico de cotacao
    pthread_create(&t1, NULL, thread_cotar, &arg1);
    pthread_create(&t2, NULL, thread_cotar, &arg2);

    // AGGREGATOR (Wait for All): aguarda ambas as respostas
    pthread_join(t1, NULL);
    pthread_join(t2, NULL);

    // verifica se ambas retornaram (timeout pode ter estourado)
    if (!arg1.sucesso || !arg2.sucesso) {
        printf("[OPERACAO] #%d — GATHER falhou (timeout ou erro de rede)\n",
               ordem->order_id);
        return -1;
    }

    printf("[OPERACAO] #%d — GATHER: ambas cotacoes recebidas\n", ordem->order_id);

    // consolida os resultados na Order principal
    ordem->preco1     = arg1.resposta.preco1;
    ordem->preco2     = arg2.resposta.preco1;
    // usa o menor TTL das duas respostas (mais conservador)
    if (arg1.resposta.ttl_ms < arg2.resposta.ttl_ms)
        ordem->ttl_ms = arg1.resposta.ttl_ms;
    else
        ordem->ttl_ms = arg2.resposta.ttl_ms;
    ordem->ts_cotacao = arg1.resposta.ts_cotacao;
    ordem->status     = STATUS_OK;

    return 0;
}

// ============================================================
// RETRY PATTERN — compra com resiliencia
// ============================================================

// tenta comprar um ativo ate MAX_TENTATIVAS vezes se receber STATUS_BUSY
StatusOp comprar_ativo(Order *ordem, char *nome_ativo, double preco,
                       struct timeval *relogio_ttl, int *recibo_saida)
{
    int fd = conectar(PORTA_COMPRAS);
    if (fd < 0) return STATUS_FALHA;

    Order requisicao = *ordem;
    strncpy(requisicao.ativo1, nome_ativo, sizeof(requisicao.ativo1) - 1);
    requisicao.preco1 = preco;

    StatusOp resultado = STATUS_FALHA;
    int tentativa;

    for (tentativa = 1; tentativa <= MAX_TENTATIVAS; tentativa++) {
        // valida TTL antes de cada tentativa
        if (!ttl_valido(ordem, relogio_ttl)) {
            resultado = STATUS_TTL_EXPIRADO;
            break;
        }

        printf("[OPERACAO] #%d — tentativa %d/%d compra %s @ %.2f\n",
               ordem->order_id, tentativa, MAX_TENTATIVAS, nome_ativo, preco);

        if (trocar(fd, &requisicao) < 0) break;

        if (requisicao.status == STATUS_OK) {
            *recibo_saida = requisicao.id_recibo1;
            resultado = STATUS_OK;
            break;
        } else if (requisicao.status == STATUS_BUSY) {
            printf("[OPERACAO] #%d — BUSY, retry em %dms...\n",
                   ordem->order_id, INTERVALO_RETRY_US / 1000);
            usleep(INTERVALO_RETRY_US);
            // reenvia no mesmo socket (conexao mantida pelo compras.c)
        } else {
            break;
        }
    }

    close(fd);
    return resultado;
}

// ============================================================
// LOG FINAL — Content Enricher completo
// ============================================================

void imprimir_log(Order *ordem) {
    char *status_str;
    switch (ordem->status) {
        case STATUS_OK:           status_str = "SUCESSO";      break;
        case STATUS_FALHA:        status_str = "FALHA";        break;
        case STATUS_TTL_EXPIRADO: status_str = "TTL_EXPIRADO"; break;
        default:                  status_str = "BUSY";         break;
    }
    pthread_mutex_lock(&mutex_log);
    printf("\n--- LOG #%d ---\n", ordem->order_id);
    printf("ativos   : %s | %s\n",     ordem->ativo1, ordem->ativo2);
    printf("precos   : %.2f | %.2f\n", ordem->preco1, ordem->preco2);
    printf("ttl_ms   : %d\n",          ordem->ttl_ms);
    printf("score    : %d (%s)\n",     ordem->score_risco,
           ordem->risco_aprovado ? "APROVADO" : "REPROVADO");
    printf("recibos  : #%d | #%d\n",  ordem->id_recibo1, ordem->id_recibo2);
    printf("status   : %s\n\n",        status_str);
    pthread_mutex_unlock(&mutex_log);
}

// ============================================================
// PROCESS MANAGER — thread principal de cada ordem
// ============================================================

// fluxo hub-and-spoke: Scatter-Gather → TTL → Risco → TTL → Compra1 → TTL → Compra2
void *processar_ordem(void *arg) {
    int id = *((int *)arg);
    free(arg);

    // Content Enricher: inicia apenas com order_id e nomes dos ativos
    Order ordem;
    memset(&ordem, 0, sizeof(Order));
    ordem.order_id = id;
    strncpy(ordem.ativo1, NOME_ATIVO1, sizeof(ordem.ativo1) - 1);
    strncpy(ordem.ativo2, NOME_ATIVO2, sizeof(ordem.ativo2) - 1);

    printf("[OPERACAO] #%d — ordem iniciada\n", id);

    // [ETAPA 1] Splitter + Scatter-Gather: cotacao paralela dos 2 ativos
    if (scatter_gather(&ordem) < 0) {
        ordem.status = STATUS_FALHA;
        imprimir_log(&ordem);
        return 0;
    }
    printf("[OPERACAO] #%d — cotacao: %s=%.2f | %s=%.2f | TTL=%dms\n",
           id, ordem.ativo1, ordem.preco1, ordem.ativo2, ordem.preco2, ordem.ttl_ms);

    // inicia relogio do TTL (somente o orquestrador controla o TTL)
    struct timeval relogio_ttl;
    gettimeofday(&relogio_ttl, NULL);

    // [ETAPA 2] valida TTL antes do risco
    if (!ttl_valido(&ordem, &relogio_ttl)) {
        ordem.status = STATUS_TTL_EXPIRADO;
        imprimir_log(&ordem);
        return 0;
    }

    // [ETAPA 3] envia ao servico de risco (hub → spoke → hub)
    printf("[OPERACAO] #%d — enviando ao risco\n", id);
    int fd_risco = conectar(PORTA_RISCO);
    if (fd_risco < 0 || trocar(fd_risco, &ordem) < 0) {
        if (fd_risco >= 0) close(fd_risco);
        ordem.status = STATUS_FALHA;
        imprimir_log(&ordem);
        return 0;
    }
    close(fd_risco);

    // verifica aprovacao de risco
    if (!ordem.risco_aprovado) {
        printf("[OPERACAO] #%d — reprovada pelo risco (score=%d)\n",
               id, ordem.score_risco);
        ordem.status = STATUS_FALHA;
        imprimir_log(&ordem);
        return 0;
    }

    // [ETAPA 4] valida TTL apos analise de risco
    if (!ttl_valido(&ordem, &relogio_ttl)) {
        ordem.status = STATUS_TTL_EXPIRADO;
        imprimir_log(&ordem);
        return 0;
    }

    // [ETAPA 5] compra ativo1 com Retry Pattern (hub → spoke → hub)
    int recibo1 = 0;
    StatusOp res1 = comprar_ativo(&ordem, ordem.ativo1, ordem.preco1,
                                   &relogio_ttl, &recibo1);
    if (res1 != STATUS_OK) {
        printf("[OPERACAO] #%d — falha na compra de %s\n", id, ordem.ativo1);
        ordem.status = res1;
        imprimir_log(&ordem);
        return 0;
    }
    ordem.id_recibo1 = recibo1;

    // [ETAPA 6] valida TTL antes da segunda compra
    if (!ttl_valido(&ordem, &relogio_ttl)) {
        printf("[OPERACAO] #%d — TTL venceu apos %s. Simulando venda.\n",
               id, ordem.ativo1);
        ordem.status = STATUS_TTL_EXPIRADO;
        imprimir_log(&ordem);
        return 0;
    }

    // [ETAPA 7] compra ativo2 com Retry Pattern (hub → spoke → hub)
    int recibo2 = 0;
    StatusOp res2 = comprar_ativo(&ordem, ordem.ativo2, ordem.preco2,
                                   &relogio_ttl, &recibo2);
    if (res2 != STATUS_OK) {
        printf("[OPERACAO] #%d — falha em %s, simulando venda de %s\n",
               id, ordem.ativo2, ordem.ativo1);
        ordem.status = res2;
        imprimir_log(&ordem);
        return 0;
    }
    ordem.id_recibo2 = recibo2;

    // [ETAPA 8] sucesso completo
    ordem.status = STATUS_OK;
    printf("[OPERACAO] #%d — CONCLUIDA COM SUCESSO\n", id);
    imprimir_log(&ordem);
    return 0;
}

// ============================================================
// MAIN — trigger message do Process Manager + lancamento do batch
// ============================================================

int main() {
    srand(time(NULL));
    pthread_mutex_init(&mutex_log, NULL);
    pthread_mutex_init(&mutex_id, NULL);

    printf("=== Sistema de Trading Distribuido ===\n");
    printf("Grupo E — Yan, Raiden, Enzo Custodio\n");
    printf("Batch de %d ordens prontas para execucao.\n\n", TAMANHO_BATCH);

    // trigger message do Process Manager (padrao-1): interacao com usuario
    printf("Pressione ENTER para disparar o batch...\n");
    getchar();

    printf("[OPERACAO] disparando %d ordens em paralelo...\n\n", TAMANHO_BATCH);

    int i;
    pthread_t threads[TAMANHO_BATCH];
    int ids[TAMANHO_BATCH];

    for (i = 0; i < TAMANHO_BATCH; i++) {
        int *id = malloc(sizeof(int));
        *id = gerar_id();
        ids[i] = *id;
        pthread_create(&threads[i], NULL, processar_ordem, id);
    }
    for (i = 0; i < TAMANHO_BATCH; i++) {
        pthread_join(threads[i], NULL);
    }

    printf("[OPERACAO] batch concluido.\n");

    pthread_mutex_destroy(&mutex_log);
    pthread_mutex_destroy(&mutex_id);
    return 0;
}
