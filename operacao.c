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

// === LISTA DE ATIVOS ===
static const char *ativos[] = {
    "ETH/USDT", "USDT/ETH",
    "ETH/BRL",  "BRL/ETH",
    "BTC/USDT", "USDT/BTC",
    "BTC/BRL",  "BRL/BTC",
    "USD/BRL",  "BRL/USD",
    "USD/USDT", "USDT/USD"
};
static const int total_ativos = sizeof(ativos) / sizeof(ativos[0]);

// === VARIAVEIS GLOBAIS DE CONTROLE ===
pthread_mutex_t mutex_log;
pthread_mutex_t mutex_id;
int proximo_id = 1;

// === REDE E CONEXAO ===
int conectar(int porta) {
    int file_descriptor = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in endereco;
    endereco.sin_family = AF_INET;
    endereco.sin_addr.s_addr = inet_addr(IP_SERVIDOR);
    endereco.sin_port = htons(porta);
    int tamanho_endereco = sizeof(endereco);

    // Configura timeout do socket dependendo do servico
    struct timeval timeout;
    int timeout_ms = TIMEOUT_SISTEMA_MS;
    if (porta == PORTA_SPLITTER_AGGREGATOR) {
        timeout_ms = COTACAO_MAX_TENTATIVAS * TIMEOUT_SISTEMA_MS;
    }
    timeout.tv_sec = timeout_ms / 1000;
    timeout.tv_usec = (timeout_ms % 1000) * 1000;
    setsockopt(file_descriptor, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

    // Realiza a conexao com o servidor
    int resultado = connect(file_descriptor, (struct sockaddr *)&endereco, tamanho_endereco);
    if (resultado == -1) {
        perror("ORDEM connect");
        close(file_descriptor);
        return -1;
    }
    return file_descriptor;
}

// === CONTROLE DE TEMPO E TTL ===
long ms_decorridos(struct timeval *inicio) {
    struct timeval agora;
    gettimeofday(&agora, NULL);
    return (agora.tv_sec - inicio->tv_sec) * 1000L
         + (agora.tv_usec - inicio->tv_usec) / 1000L;
}

int ttl_valido(OrdemCompra *ordem, struct timeval *relogio_ttl) {
    // Calcula tempo gasto e valida se o preco ainda esta valido
    long tempo = ms_decorridos(relogio_ttl);
    if (tempo >= ordem->ttl_ms) {
        printf("ORDEM #%d — TTL EXPIRADO (%ldms >= %dms)\n",
               ordem->id_ordem, tempo, ordem->ttl_ms);
        return 0;
    }
    return 1;
}

// === COTAÇÃO (SPLITTER-AGGREGATOR) ===
int cotar(OrdemCompra *ordem) {
    int file_descriptor = conectar(PORTA_SPLITTER_AGGREGATOR);
    if (file_descriptor < 0) return -1;

    // Ajusta o timeout para cotação, pois o splitter pode fazer retries
    struct timeval timeout;
    int timeout_ms = COTACAO_MAX_TENTATIVAS * TIMEOUT_SISTEMA_MS + 1000;
    timeout.tv_sec = timeout_ms / 1000;
    timeout.tv_usec = (timeout_ms % 1000) * 1000;
    setsockopt(file_descriptor, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

    // Envia a ordem incompleta e aguarda resposta com os precos
    write(file_descriptor, ordem, sizeof(OrdemCompra));
    int bytes_lidos = read(file_descriptor, ordem, sizeof(OrdemCompra));
    close(file_descriptor);

    if (bytes_lidos != (int)sizeof(OrdemCompra) || ordem->status != STATUS_OK) {
        return -1;
    }
    return 0;
}

// === COMPRAS ===
StatusOperacao comprar_ativo(OrdemCompra *ordem, char *nome_ativo, double preco, int *recibo_saida) {
    int file_descriptor = conectar(PORTA_COMPRAS);
    if (file_descriptor < 0) return STATUS_FALHA;

    // Prepara pacote da requisicao focado em apenas um ativo
    OrdemCompra requisicao = *ordem;
    strncpy(requisicao.ativo1, nome_ativo, sizeof(requisicao.ativo1) - 1);
    requisicao.preco1 = preco;

    printf("ORDEM #%d — enviando compra %s @ %.2f\n", ordem->id_ordem, nome_ativo, preco);

    // Envia mensagem com ativo para o processo de Compras
    write(file_descriptor, &requisicao, sizeof(OrdemCompra));
    int bytes_lidos = read(file_descriptor, &requisicao, sizeof(OrdemCompra));
    if (bytes_lidos != sizeof(OrdemCompra)) {
        close(file_descriptor);
        return STATUS_FALHA;
    }

    // Le a resposta do servico e pega o numero do recibo em caso de sucesso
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

void *thread_comprar(void *arg) {
    ArgCompra *dados = (ArgCompra *)arg;
    dados->status_resultado = comprar_ativo(&dados->ordem_ref, dados->nome_ativo, dados->preco, &dados->id_recibo);
    return NULL;
}

// === IMPRESSÃO DO LOG ===
void printar_log(OrdemCompra *ordem) {
    char *status_str;
    switch (ordem->status) {
        case STATUS_OK: status_str = "SUCESSO"; break;
        case STATUS_FALHA: status_str = "FALHA"; break;
        case STATUS_TTL_EXPIRADO: status_str = "TTL_EXPIRADO"; break;
        case STATUS_FALHA_COTACAO: status_str = "FALHA_COTACAO"; break;
        case STATUS_FALHA_RISCO: status_str = "FALHA_RISCO"; break;
        case STATUS_REPROVADO_RISCO: status_str = "REPROVADO_RISCO"; break;
        case STATUS_FALHA_COMPRAS: status_str = "FALHA_COMPRAS"; break;
        default: status_str = "DESCONHECIDO"; break;
    }
    
    // Mutex para evitar logs embaralhados
    pthread_mutex_lock(&mutex_log);
    printf("\n--- LOG #%d ---\n", ordem->id_ordem);
    printf("ativos   : %s | %s\n", ordem->ativo1, ordem->ativo2);

    if (ordem->preco1 < 0.0 || ordem->preco2 < 0.0) {
        printf("precos   : -- | --\n");
    } else {
        printf("precos   : %.2f | %.2f\n", ordem->preco1, ordem->preco2);
    }

    if (ordem->ttl_ms < 0) {
        printf("ttl_ms   : --\n");
    } else {
        printf("ttl_ms   : %d\n", ordem->ttl_ms);
    }

    if (ordem->score_risco < 0) {
        printf("score    : --\n");
    } else {
        printf("score    : %d (%s)\n", ordem->score_risco,
               ordem->risco_aprovado == 1 ? "APROVADO" : "REPROVADO");
    }

    if (ordem->id_recibo1 <= 0 && ordem->id_recibo2 <= 0) {
        printf("recibos  : --\n");
    } else {
        char recibo1_str[16];
        char recibo2_str[16];

        if (ordem->id_recibo1 <= 0) strcpy(recibo1_str, "--");
        else sprintf(recibo1_str, "#%d", ordem->id_recibo1);

        if (ordem->id_recibo2 <= 0) strcpy(recibo2_str, "--");
        else sprintf(recibo2_str, "#%d", ordem->id_recibo2);

        printf("recibos  : %s | %s\n", recibo1_str, recibo2_str);
    }

    printf("status   : %s\n\n", status_str);
    pthread_mutex_unlock(&mutex_log);
}

// === ORQUESTRADOR (PROCESS MANAGER) ===
void *processar_ordem(void *arg) {
    int id = *((int *)arg);
    free(arg);

    // Estrutura inicial da OrdemCompra
    OrdemCompra ordem;
    memset(&ordem, 0, sizeof(OrdemCompra));
    ordem.id_ordem = id;
    ordem.preco1 = -1.0;
    ordem.preco2 = -1.0;
    ordem.ttl_ms = -1;
    ordem.score_risco = -1;
    ordem.risco_aprovado = -1;
    ordem.id_recibo1 = -1;
    ordem.id_recibo2 = -1;

    // Sorteia dois ativos diferentes para a transacao
    int idx1 = rand() % total_ativos;
    int idx2;
    do { idx2 = rand() % total_ativos; } while (idx2 == idx1);
    strncpy(ordem.ativo1, ativos[idx1], sizeof(ordem.ativo1) - 1);
    strncpy(ordem.ativo2, ativos[idx2], sizeof(ordem.ativo2) - 1);

    printf("ORDEM #%d — iniciada (%s e %s)\n", id, ordem.ativo1, ordem.ativo2);

    // Etapa 1: Solicita cotacao da ordem
    int res_cotacao = cotar(&ordem);
    if (res_cotacao < 0) {
        ordem.status = STATUS_FALHA_COTACAO;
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

    // Etapa 2: Solicita analise de risco
    printf("ORDEM #%d — enviando ao risco\n", id);
    int socket_risco = conectar(PORTA_RISCO);
    if (socket_risco < 0) {
        ordem.status = STATUS_FALHA;
        printar_log(&ordem);
        return NULL;
    }

    // Envia ordem cotada para servico de risco
    write(socket_risco, &ordem, sizeof(OrdemCompra));
    int bytes_lidos = read(socket_risco, &ordem, sizeof(OrdemCompra));
    close(socket_risco);

    if (bytes_lidos != sizeof(OrdemCompra)) {
        ordem.status = STATUS_FALHA_RISCO;
        printar_log(&ordem);
        return NULL;
    }

    // Verifica a aprovacao baseada no score recebido
    if (!ordem.risco_aprovado) {
        printf("ORDEM #%d — reprovada pelo risco (score=%d)\n", id, ordem.score_risco);
        ordem.status = STATUS_REPROVADO_RISCO;
        printar_log(&ordem);
        return NULL;
    }

    valido = ttl_valido(&ordem, &relogio_ttl);
    if (!valido) {
        ordem.status = STATUS_TTL_EXPIRADO;
        printar_log(&ordem);
        return NULL;
    }

    // Etapa 3: Dispara as duas compras em paralelo (atomicidade)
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

    // Espera o resultado final de ambas as compras
    pthread_join(t_compra1, NULL);
    pthread_join(t_compra2, NULL);

    // Tratamento de compensacao para transacoes parciais
    if (argC1.status_resultado != STATUS_OK && argC2.status_resultado != STATUS_OK) {
        printf("ORDEM #%d — falha nas duas compras\n", id);
        ordem.status = STATUS_FALHA_COMPRAS;
        printar_log(&ordem);
        return NULL;
    }
    if (argC1.status_resultado == STATUS_OK && argC2.status_resultado != STATUS_OK) {
        printf("ORDEM #%d — falha em %s -  %s\n VENDIDO COMO COMPENSAÇÃO.\n", id, ordem.ativo2, ordem.ativo1);
        ordem.status = (argC2.status_resultado == STATUS_TTL_EXPIRADO) ? STATUS_TTL_EXPIRADO : STATUS_FALHA_COMPRAS;
        printar_log(&ordem);
        return NULL;
    }
    if (argC1.status_resultado != STATUS_OK && argC2.status_resultado == STATUS_OK) {
        printf("ORDEM #%d — falha em %s -  %s\n VENDIDO COMO COMPENSAÇÃO.\n", id, ordem.ativo1, ordem.ativo2);
        ordem.status = (argC1.status_resultado == STATUS_TTL_EXPIRADO) ? STATUS_TTL_EXPIRADO : STATUS_FALHA_COMPRAS;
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

    // Lança as ordens em threads independentes
    for (i = 0; i < num_ordens; i++) {
        int *id = malloc(sizeof(int));
        pthread_mutex_lock(&mutex_id);
        *id = proximo_id++;
        pthread_mutex_unlock(&mutex_id);
        pthread_create(&threads[i], NULL, processar_ordem, id);
    }

    // Aguarda finalizacao do lote
    for (i = 0; i < num_ordens; i++) {
        pthread_join(threads[i], NULL);
    }

    printf("Batch concluido.\n");

    free(threads);
    pthread_mutex_destroy(&mutex_log);
    pthread_mutex_destroy(&mutex_id);
    return 0;
}
