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
#include "config.h"

static const char *ativos[] = {
    "ETH/USDT", "USDT/ETH",
    "ETH/BRL",  "BRL/ETH",
    "BTC/USDT", "USDT/BTC",
    "BTC/BRL",  "BRL/BTC",
    "USD/BRL",  "BRL/USD",
    "USD/USDT", "USDT/USD"
};
static const int total_ativos = sizeof(ativos) / sizeof(ativos[0]);

pthread_mutex_t mutex_log;
pthread_mutex_t mutex_id;
int proximo_id = 1;

int conectar(int porta) {
    int file_descriptor = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in endereco;
    endereco.sin_family = AF_INET;
    endereco.sin_addr.s_addr = inet_addr(IP_SERVIDOR);
    endereco.sin_port = htons(porta);
    int tamanho_endereco = sizeof(endereco);
    int resultado = connect(file_descriptor, (struct sockaddr *)&endereco, tam);
    if (resultado == -1) {
        perror("ORDEM connect");
        close(file_descriptor);
        return -1;
    }
    return fd;
}

long ms_decorridos(struct timeval *inicio) {
    struct timeval agora;
    gettimeofday(&agora, NULL);
    return (agora.tv_sec - inicio->tv_sec) * 1000L
         + (agora.tv_usec - inicio->tv_usec) / 1000L;
}

int ttl_valido(OrdemCompra *ordem, struct timeval *relogio_ttl) {
    long tempo = ms_decorridos(relogio_ttl);
    if (tempo >= ordem->ttl_ms) {
        printf("ORDEM #%d — TTL EXPIRADO (%ldms >= %dms)\n",
               ordem->id_ordem, tempo, ordem->ttl_ms);
        return 0;
    }
    return 1;
}

typedef struct {
    OrdemCompra requisicao;
    OrdemCompra resposta;
    int sucesso;
} ArgSplitter;


// === THREAD SPLITTER ===
void *thread_splitter(void *arg) {
    ArgSplitter *dados = (ArgSplitter *)arg;
    dados->sucesso = 0;

    int file_descriptor = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in endereco;
    endereco.sin_family = AF_INET;
    endereco.sin_addr.s_addr = inet_addr(IP_SERVIDOR);
    endereco.sin_port = htons(PORTA_COTACAO);
    int tamanho_endereco = sizeof(endereco);

    if (connect(file_descriptor, (struct sockaddr *)&endereco, tam) == -1) {
        close(file_descriptor);
        return NULL;
    }

    struct timeval timeout;
    timeout.tv_sec = OPERACAO_TIMEOUT_AGGREGATOR_MS / 1000;
    timeout.tv_usec = (OPERACAO_TIMEOUT_AGGREGATOR_MS % 1000) * 1000;
    setsockopt(file_descriptor, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

    dados->resposta = dados->requisicao;
    write(file_descriptor, &dados->resposta, sizeof(OrdemCompra));
    int bytes_lidos = read(file_descriptor, &dados->resposta, sizeof(OrdemCompra));
    if (bytes_lidos == (int)sizeof(OrdemCompra) && dados->resposta.status == STATUS_OK) {
        dados->sucesso = 1;
    }

    close(file_descriptor);
    return NULL;
}


// === SPLITTER AGGREGATOR ===
int splitter_aggregator(OrdemCompra *ordem) {
    pthread_t t1, t2;
    ArgSplitter arg1, arg2;

    arg1.requisicao = *ordem;

    arg2.requisicao = *ordem;
    strncpy(arg2.requisicao.ativo1, ordem->ativo2, sizeof(arg2.requisicao.ativo1) - 1);

    printf("ORDEM #%d — splitter: cotando %s e %s em paralelo\n",
           ordem->id_ordem, ordem->ativo1, ordem->ativo2);

    pthread_create(&t1, NULL, thread_splitter, &arg1);
    pthread_create(&t2, NULL, thread_splitter, &arg2);

    pthread_join(t1, NULL);
    pthread_join(t2, NULL);

    if (!arg1.sucesso || !arg2.sucesso) {
        printf("ORDEM #%d — aggregator falhou (timeout ou falha na cotacao)\n", ordem->id_ordem);
        return -1;
    }

    printf("ORDEM #%d — aggregator: ambas cotacoes recebidas\n", ordem->id_ordem);

    ordem->preco1 = arg1.resposta.preco1;
    ordem->preco2 = arg2.resposta.preco1;
    if (arg1.resposta.ttl_ms < arg2.resposta.ttl_ms)
        ordem->ttl_ms = arg1.resposta.ttl_ms;
    else
        ordem->ttl_ms = arg2.resposta.ttl_ms;
    ordem->timestamp_cotacao = arg1.resposta.timestamp_cotacao;
    ordem->status = STATUS_OK;

    return 0;
}


// === COMPRAR ATIVO ===
StatusOperacao comprar_ativo(OrdemCompra *ordem, char *nome_ativo, double preco, int *recibo_saida) {
    int file_descriptor = conectar(PORTA_COMPRAS);
    if (fd < 0) return STATUS_FALHA;

    OrdemCompra requisicao = *ordem;
    strncpy(requisicao.ativo1, nome_ativo, sizeof(requisicao.ativo1) - 1);
    requisicao.preco1 = preco;

    printf("ORDEM #%d — enviando compra %s @ %.2f\n", ordem->id_ordem, nome_ativo, preco);

    write(file_descriptor, &requisicao, sizeof(OrdemCompra));
    int bytes_lidos = read(file_descriptor, &requisicao, sizeof(OrdemCompra));
    if (bytes_lidos != sizeof(OrdemCompra)) {
        close(file_descriptor);
        return STATUS_FALHA;
    }

    if (requisicao.status == STATUS_OK) {
        *recibo_saida = requisicao.id_recibo1;
        close(file_descriptor);
        return STATUS_OK;
    }

    close(file_descriptor);
    return STATUS_FALHA;
}

typedef struct {
    OrdemCompra ordem_ref;
    char nome_ativo[16];
    double preco;
    int id_recibo;
    StatusOperacao status_resultado;
} ArgCompra;

// === THREAD COMPRAR ===
void *thread_comprar(void *arg) {
    ArgCompra *dados = (ArgCompra *)arg;
    dados->status_resultado = comprar_ativo(&dados->ordem_ref, dados->nome_ativo, dados->preco, &dados->id_recibo);
    return NULL;
}

// === IMPRIMIR LOG ===
void printar_log(OrdemCompra *ordem) {
    char *status_str;
    switch (ordem->status) {
        case STATUS_OK: status_str = "SUCESSO"; break;
        case STATUS_FALHA: status_str = "FALHA"; break;
        case STATUS_TTL_EXPIRADO: status_str = "TTL_EXPIRADO"; break;
        default: status_str = "DESCONHECIDO"; break;
    }
    pthread_mutex_lock(&mutex_log);
    printf("\n--- LOG #%d ---\n", ordem->id_ordem);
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

    OrdemCompra ordem;
    memset(&ordem, 0, sizeof(OrdemCompra));
    ordem.id_ordem = id;

    int idx1 = rand() % total_ativos;
    int idx2;
    do { idx2 = rand() % total_ativos; } while (idx2 == idx1);
    strncpy(ordem.ativo1, ativos[idx1], sizeof(ordem.ativo1) - 1);
    strncpy(ordem.ativo2, ativos[idx2], sizeof(ordem.ativo2) - 1);

    printf("ORDEM #%d — iniciada (%s e %s)\n", id, ordem.ativo1, ordem.ativo2);

    int res_splitter = splitter_aggregator(&ordem);
    if (res_splitter < 0) {
        ordem.status = STATUS_FALHA;
        printar_log(&ordem);
        return NULL;
    }
    printf("ORDEM #%d — cotacao: %s=%.2f | %s=%.2f | TTL=%dms\n",
           id, ordem.ativo1, ordem.preco1, ordem.ativo2, ordem.preco2, ordem.ttl_ms);

    struct timeval relogio_ttl;
    gettimeofday(&relogio_ttl, NULL);

    int valido = ttl_valido(&ordem, &relogio_ttl);
    if (!valido) {
        ordem.status = STATUS_TTL_EXPIRADO;
        printar_log(&ordem);
        return NULL;
    }

    printf("ORDEM #%d — enviando ao risco\n", id);
    int socket_risco = conectar(PORTA_RISCO);
    if (socket_risco < 0) {
        ordem.status = STATUS_FALHA;
        printar_log(&ordem);
        return NULL;
    }

    write(socket_risco, &ordem, sizeof(OrdemCompra));
    int bytes_lidos = read(socket_risco, &ordem, sizeof(OrdemCompra));
    close(socket_risco);

    if (bytes_lidos != sizeof(OrdemCompra)) {
        ordem.status = STATUS_FALHA;
        printar_log(&ordem);
        return NULL;
    }

    if (!ordem.risco_aprovado) {
        printf("ORDEM #%d — reprovada pelo risco (score=%d)\n", id, ordem.score_risco);
        ordem.status = STATUS_FALHA;
        printar_log(&ordem);
        return NULL;
    }

    valido = ttl_valido(&ordem, &relogio_ttl);
    if (!valido) {
        ordem.status = STATUS_TTL_EXPIRADO;
        printar_log(&ordem);
        return NULL;
    }

    pthread_t t_compra1, t_compra2;
    ArgCompra argC1, argC2;

    argC1.ordem_ref = ordem;
    strncpy(argC1.nome_ativo, ordem.ativo1, sizeof(argC1.nome_ativo) - 1);
    argC1.preco = ordem.preco1;

    argC2.ordem_ref = ordem;
    strncpy(argC2.nome_ativo, ordem.ativo2, sizeof(argC2.nome_ativo) - 1);
    argC2.preco = ordem.preco2;

    pthread_create(&t_compra1, NULL, thread_comprar, &argC1);
    pthread_create(&t_compra2, NULL, thread_comprar, &argC2);

    pthread_join(t_compra1, NULL);
    pthread_join(t_compra2, NULL);

    if (argC1.status_resultado != STATUS_OK && argC2.status_resultado != STATUS_OK) {
        printf("ORDEM #%d — falha nas duas compras\n", id);
        ordem.status = STATUS_FALHA;
        printar_log(&ordem);
        return NULL;
    }
    if (argC1.status_resultado == STATUS_OK && argC2.status_resultado != STATUS_OK) {
        printf("ORDEM #%d — falha em %s -  %s\n VENDIDO COMO COMPENSAÇÃO.\n", id, ordem.ativo2, ordem.ativo1);
        ordem.status = argC2.status_resultado;
        printar_log(&ordem);
        return NULL;
    }
    if (argC1.status_resultado != STATUS_OK && argC2.status_resultado == STATUS_OK) {
        printf("ORDEM #%d — falha em %s -  %s\n VENDIDO COMO COMPENSAÇÃO.\n", id, ordem.ativo1, ordem.ativo2);
        ordem.status = argC1.status_resultado;
        printar_log(&ordem);
        return NULL;
    }

    ordem.id_recibo1 = argC1.id_recibo;
    ordem.id_recibo2 = argC2.id_recibo;

    ordem.status = STATUS_OK;
    printf("ORDEM #%d — CONCLUIDA COM SUCESSO\n", id);
    printar_log(&ordem);
    return NULL;
}

// === MAIN ===
int main() {
    srand(time(NULL));
    pthread_mutex_init(&mutex_log, NULL);
    pthread_mutex_init(&mutex_id, NULL);

    int num_ordens;
    printf("=== Sistema de Trading Distribuido ===\n");
    printf("Quantas ordens de compra deseja disparar? ");
    scanf("%d", &num_ordens);
    if (num_ordens <= 0) {
        printf("Numero invalido. Encerrando.\n");
        return 1;
    }

    printf("Disparando %d ordens em paralelo...\n\n", num_ordens);

    int i;
    pthread_t *threads = malloc(num_ordens * sizeof(pthread_t));

    for (i = 0; i < num_ordens; i++) {
        int *id = malloc(sizeof(int));
        pthread_mutex_lock(&mutex_id);
        *id = proximo_id++;
        pthread_mutex_unlock(&mutex_id);
        pthread_create(&threads[i], NULL, processar_ordem, id);
    }

    for (i = 0; i < num_ordens; i++) {
        pthread_join(threads[i], NULL);
    }

    printf("Batch concluido.\n");

    free(threads);
    pthread_mutex_destroy(&mutex_log);
    pthread_mutex_destroy(&mutex_id);
    return 0;
}
