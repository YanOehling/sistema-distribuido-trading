// Grupo E — Yan Oehling, Raiden Igarashi, Enzo Custodio - INE5645 2026.1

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
#define TIMEOUT_SCATTER_MS  2000 // timeout do Aggregator: 2s

pthread_mutex_t mutex_log;
pthread_mutex_t mutex_id;
int proximo_id = 1;

int gerar_id() {
    pthread_mutex_lock(&mutex_id);
    int id = proximo_id++;
    pthread_mutex_unlock(&mutex_id);
    return id;
}

int conectar(int porta) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in endereco;
    endereco.sin_family = AF_INET;
    endereco.sin_addr.s_addr = inet_addr("127.0.0.1");
    endereco.sin_port = htons(porta);
    int tam = sizeof(endereco);
    int resultado = connect(fd, (struct sockaddr *)&endereco, tam);
    if (resultado == -1) {
        perror("[OPERACAO] connect");
        close(fd);
        return -1;
    }
    return fd;
}

int trocar(int fd, Order *ordem) {
    write(fd, ordem, sizeof(Order));
    int n = read(fd, ordem, sizeof(Order));
    return (n == (int)sizeof(Order)) ? 0 : -1;
}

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

typedef struct {
    Order requisicao;
    Order resposta;
    int sucesso;
} ArgScatter;

// === THREAD COTAR ===
void *thread_cotar(void *arg) {
    ArgScatter *dados = (ArgScatter *)arg;
    dados->sucesso = 0;

    int fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in endereco;
    endereco.sin_family = AF_INET;
    endereco.sin_addr.s_addr = inet_addr("127.0.0.1");
    endereco.sin_port = htons(PORTA_COTACAO);
    int tam = sizeof(endereco);

    if (connect(fd, (struct sockaddr *)&endereco, tam) == -1) {
        close(fd);
        return 0;
    }

    struct timeval timeout;
    timeout.tv_sec = TIMEOUT_SCATTER_MS / 1000;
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

// === SCATTER GATHER ===
int scatter_gather(Order *ordem) {
    pthread_t t1, t2;
    ArgScatter arg1, arg2;

    arg1.requisicao = *ordem;

    arg2.requisicao = *ordem;
    strncpy(arg2.requisicao.ativo1, ordem->ativo2, sizeof(arg2.requisicao.ativo1) - 1);

    printf("[OPERACAO] #%d — SCATTER: cotando %s e %s em paralelo\n",
           ordem->order_id, ordem->ativo1, ordem->ativo2);

    pthread_create(&t1, NULL, thread_cotar, &arg1);
    pthread_create(&t2, NULL, thread_cotar, &arg2);

    pthread_join(t1, NULL);
    pthread_join(t2, NULL);

    if (!arg1.sucesso || !arg2.sucesso) {
        printf("[OPERACAO] #%d — GATHER falhou (timeout ou erro de rede)\n", ordem->order_id);
        return -1;
    }

    printf("[OPERACAO] #%d — GATHER: ambas cotacoes recebidas\n", ordem->order_id);

    ordem->preco1 = arg1.resposta.preco1;
    ordem->preco2 = arg2.resposta.preco1;
    if (arg1.resposta.ttl_ms < arg2.resposta.ttl_ms)
        ordem->ttl_ms = arg1.resposta.ttl_ms;
    else
        ordem->ttl_ms = arg2.resposta.ttl_ms;
    ordem->ts_cotacao = arg1.resposta.ts_cotacao;
    ordem->status = STATUS_OK;

    return 0;
}

// === COMPRAR ATIVO ===
StatusOp comprar_ativo(Order *ordem, char *nome_ativo, double preco, int *recibo_saida) {
    int fd = conectar(PORTA_COMPRAS);
    if (fd < 0) return STATUS_FALHA;

    Order requisicao = *ordem;
    strncpy(requisicao.ativo1, nome_ativo, sizeof(requisicao.ativo1) - 1);
    requisicao.preco1 = preco;

    printf("[OPERACAO] #%d — compra %s @ %.2f\n", ordem->order_id, nome_ativo, preco);

    if (trocar(fd, &requisicao) < 0) {
        close(fd);
        return STATUS_FALHA;
    }

    if (requisicao.status == STATUS_OK) {
        *recibo_saida = requisicao.id_recibo1;
        close(fd);
        return STATUS_OK;
    }

    close(fd);
    return STATUS_FALHA;
}

// === IMPRIMIR LOG ===
void imprimir_log(Order *ordem) {
    char *status_str;
    switch (ordem->status) {
        case STATUS_OK: status_str = "SUCESSO"; break;
        case STATUS_FALHA: status_str = "FALHA"; break;
        case STATUS_TTL_EXPIRADO: status_str = "TTL_EXPIRADO"; break;
        default: status_str = "DESCONHECIDO"; break;
    }
    pthread_mutex_lock(&mutex_log);
    printf("\n--- LOG #%d ---\n", ordem->order_id);
    printf("ativos   : %s | %s\n", ordem->ativo1, ordem->ativo2);
    printf("precos   : %.2f | %.2f\n", ordem->preco1, ordem->preco2);
    printf("ttl_ms   : %d\n", ordem->ttl_ms);
    printf("score    : %d (%s)\n", ordem->score_risco,
           ordem->risco_aprovado ? "APROVADO" : "REPROVADO");
    printf("recibos  : #%d | #%d\n", ordem->id_recibo1, ordem->id_recibo2);
    printf("status   : %s\n\n", status_str);
    pthread_mutex_unlock(&mutex_log);
}

// === PROCESSAR ORDEM ===
void *processar_ordem(void *arg) {
    int id = *((int *)arg);
    free(arg);

    Order ordem;
    memset(&ordem, 0, sizeof(Order));
    ordem.order_id = id;
    strncpy(ordem.ativo1, NOME_ATIVO1, sizeof(ordem.ativo1) - 1);
    strncpy(ordem.ativo2, NOME_ATIVO2, sizeof(ordem.ativo2) - 1);

    printf("[OPERACAO] #%d — ordem iniciada\n", id);

    if (scatter_gather(&ordem) < 0) {
        ordem.status = STATUS_FALHA;
        imprimir_log(&ordem);
        return 0;
    }
    printf("[OPERACAO] #%d — cotacao: %s=%.2f | %s=%.2f | TTL=%dms\n",
           id, ordem.ativo1, ordem.preco1, ordem.ativo2, ordem.preco2, ordem.ttl_ms);

    struct timeval relogio_ttl;
    gettimeofday(&relogio_ttl, NULL);

    if (!ttl_valido(&ordem, &relogio_ttl)) {
        ordem.status = STATUS_TTL_EXPIRADO;
        imprimir_log(&ordem);
        return 0;
    }

    printf("[OPERACAO] #%d — enviando ao risco\n", id);
    int fd_risco = conectar(PORTA_RISCO);
    if (fd_risco < 0 || trocar(fd_risco, &ordem) < 0) {
        if (fd_risco >= 0) close(fd_risco);
        ordem.status = STATUS_FALHA;
        imprimir_log(&ordem);
        return 0;
    }
    close(fd_risco);

    if (!ordem.risco_aprovado) {
        printf("[OPERACAO] #%d — reprovada pelo risco (score=%d)\n", id, ordem.score_risco);
        ordem.status = STATUS_FALHA;
        imprimir_log(&ordem);
        return 0;
    }

    if (!ttl_valido(&ordem, &relogio_ttl)) {
        ordem.status = STATUS_TTL_EXPIRADO;
        imprimir_log(&ordem);
        return 0;
    }

    int recibo1 = 0;
    StatusOp res1 = comprar_ativo(&ordem, ordem.ativo1, ordem.preco1, &recibo1);
    if (res1 != STATUS_OK) {
        printf("[OPERACAO] #%d — falha na compra de %s\n", id, ordem.ativo1);
        ordem.status = res1;
        imprimir_log(&ordem);
        return 0;
    }
    ordem.id_recibo1 = recibo1;

    if (!ttl_valido(&ordem, &relogio_ttl)) {
        printf("[OPERACAO] #%d — TTL venceu apos %s. Simulando venda.\n", id, ordem.ativo1);
        ordem.status = STATUS_TTL_EXPIRADO;
        imprimir_log(&ordem);
        return 0;
    }

    int recibo2 = 0;
    StatusOp res2 = comprar_ativo(&ordem, ordem.ativo2, ordem.preco2, &recibo2);
    if (res2 != STATUS_OK) {
        printf("[OPERACAO] #%d — falha em %s, simulando venda de %s\n", id, ordem.ativo2, ordem.ativo1);
        ordem.status = res2;
        imprimir_log(&ordem);
        return 0;
    }
    ordem.id_recibo2 = recibo2;

    ordem.status = STATUS_OK;
    printf("[OPERACAO] #%d — CONCLUIDA COM SUCESSO\n", id);
    imprimir_log(&ordem);
    return 0;
}

// === MAIN ===
int main() {
    srand(time(NULL));
    pthread_mutex_init(&mutex_log, NULL);
    pthread_mutex_init(&mutex_id, NULL);

    printf("=== Sistema de Trading Distribuido ===\n");
    printf("Grupo E — Yan, Raiden, Enzo Custodio\n");
    printf("Batch de %d ordens prontas para execucao.\n\n", TAMANHO_BATCH);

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
