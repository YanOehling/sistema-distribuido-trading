// Grupo E — Yan Oehling, Raiden Igarashi, Enzo Custodio - INE5645 2026.1

// Bibliotecas padrao do C e do sistema POSIX para rede, threads e tempo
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

// Lista de ativos disponíveis para sorteio — deve estar em sincronia com cotacao.c
// 'static const' significa: local a este arquivo e imutavel em tempo de execucao
static const char *ativos[] = {
    "ETH/USDT", "USDT/ETH",
    "ETH/BRL",  "BRL/ETH",
    "BTC/USDT", "USDT/BTC",
    "BTC/BRL",  "BRL/BTC",
    "USD/BRL",  "BRL/USD",
    "USD/USDT", "USDT/USD"
};
static const int total_ativos = sizeof(ativos) / sizeof(ativos[0]);

// Mutex para serializar as impressoes no console (evita linhas misturadas)
pthread_mutex_t mutex_log;
// Mutex para garantir que cada ordem recebe um ID unico sem colisao
pthread_mutex_t mutex_id;
int proximo_id = 1;

// === CONECTAR ===
// Abre uma conexao TCP com um dos servicos (spoke) no localhost.
// Aplica timeout global de TIMEOUT_SISTEMA_MS para evitar deadlocks de rede.
int conectar(int porta) {
    int file_descriptor = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in endereco;
    endereco.sin_family = AF_INET;
    endereco.sin_addr.s_addr = inet_addr(IP_SERVIDOR);
    endereco.sin_port = htons(porta);
    int tamanho_endereco = sizeof(endereco);

    // Timeout de rede adaptativo. Como o Splitter-Aggregator pode realizar multiplas
    // tentativas internas (retry exponencial), a operacao precisa dar uma folga maior
    // de tempo para ele responder. Para outros servicos, usa o TIMEOUT_SISTEMA_MS padrao.
    struct timeval timeout;
    int timeout_ms = TIMEOUT_SISTEMA_MS;
    if (porta == PORTA_SPLITTER_AGGREGATOR) {
        timeout_ms = COTACAO_MAX_TENTATIVAS * TIMEOUT_SISTEMA_MS;
    }
    timeout.tv_sec = timeout_ms / 1000;
    timeout.tv_usec = (timeout_ms % 1000) * 1000;
    setsockopt(file_descriptor, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

    int resultado = connect(file_descriptor, (struct sockaddr *)&endereco, tamanho_endereco);
    if (resultado == -1) {
        perror("ORDEM connect");
        close(file_descriptor);
        return -1;
    }
    return file_descriptor;
}

// === MS DECORRIDOS ===
// Retorna quantos milissegundos se passaram desde 'inicio'
long ms_decorridos(struct timeval *inicio) {
    struct timeval agora;
    gettimeofday(&agora, NULL);
    return (agora.tv_sec - inicio->tv_sec) * 1000L
         + (agora.tv_usec - inicio->tv_usec) / 1000L;
}

// === TTL VALIDO ===
// Verifica se o TTL da cotacao ainda e valido. Retorna 1 (valido) ou 0 (expirado).
int ttl_valido(OrdemCompra *ordem, struct timeval *relogio_ttl) {
    long tempo = ms_decorridos(relogio_ttl);
    if (tempo >= ordem->ttl_ms) {
        printf("ORDEM #%d — TTL EXPIRADO (%ldms >= %dms)\n",
               ordem->id_ordem, tempo, ordem->ttl_ms);
        return 0;
    }
    return 1;
}

// === COTAR (via Splitter-Aggregator separado) ===
// O orquestrador nao sabe nada sobre threads ou cotacoes paralelas.
// Ele simplesmente envia a struct ao processo Splitter-Aggregator (via socket na PORTA_SPLITTER_AGGREGATOR)
// e recebe de volta a struct enriquecida com os dois precos e o TTL.
// Isso implementa o padrão de "Content Enricher" combinado com "Splitter-Aggregator" como processo externo.
int cotar(OrdemCompra *ordem) {
    int file_descriptor = conectar(PORTA_SPLITTER_AGGREGATOR);
    if (file_descriptor < 0) return -1;

    // Aumentamos dinamicamente o timeout deste socket especifico.
    // Como o Splitter-Aggregator faz multiplas tentativas internas (backoff),
    // a operacao precisa esperar mais tempo para evitar um timeout prematuro.
    struct timeval timeout;
    int timeout_ms = COTACAO_MAX_TENTATIVAS * TIMEOUT_SISTEMA_MS + 1000;
    timeout.tv_sec = timeout_ms / 1000;
    timeout.tv_usec = (timeout_ms % 1000) * 1000;
    setsockopt(file_descriptor, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

    // Envia a OrdemCompra incompleta (apenas ativos) para o Splitter-Aggregator
    write(file_descriptor, ordem, sizeof(OrdemCompra));
    // Recebe de volta a OrdemCompra enriquecida com precos, TTL e timestamp
    int bytes_lidos = read(file_descriptor, ordem, sizeof(OrdemCompra));
    close(file_descriptor);

    // Verifica se recebeu a struct completa e sem erros
    if (bytes_lidos != (int)sizeof(OrdemCompra) || ordem->status != STATUS_OK) {
        return -1;
    }
    return 0;
}

// === COMPRAR ATIVO ===
// Envia ao servico de Compras uma ordem para um unico ativo.
// Retorna STATUS_OK e salva o id_recibo se a compra foi efetuada.
StatusOperacao comprar_ativo(OrdemCompra *ordem, char *nome_ativo, double preco, int *recibo_saida) {
    int file_descriptor = conectar(PORTA_COMPRAS);
    if (file_descriptor < 0) return STATUS_FALHA;

    // Preenche apenas os campos que o servico de compras precisa (Content Enricher)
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

// Struct auxiliar para passar os dados de compra para as threads paralelas
typedef struct {
    OrdemCompra ordem_ref;    // Referencia da ordem original (para log)
    char nome_ativo[16];       // Ativo a ser comprado nesta thread
    double preco;              // Preco de compra deste ativo
    int id_recibo;             // Recibo retornado pelo servico (enriquecimento)
    StatusOperacao status_resultado; // STATUS_OK ou STATUS_FALHA
} ArgCompra;

// === THREAD COMPRAR ===
// Executa a compra de um unico ativo em paralelo com a compra do outro.
void *thread_comprar(void *arg) {
    ArgCompra *dados = (ArgCompra *)arg;
    dados->status_resultado = comprar_ativo(&dados->ordem_ref, dados->nome_ativo, dados->preco, &dados->id_recibo);
    return NULL;
}

// === IMPRIMIR LOG ===
// Imprime o estado final da ordem de forma sincronizada (mutex evita linhas misturadas).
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
// Esta e a funcao principal do Process Manager. Cada ordem de compra e processada
// em uma thread separada. Esta funcao orquestra todos os servicos externos (Splitter,
// Risco e Compras) e mantém o estado completo da transacao em memoria.
void *processar_ordem(void *arg) {
    int id = *((int *)arg);
    free(arg); // Libera o ponteiro alocado na main

    // Inicializa a struct da ordem com zeros — ela sera enriquecida ao longo do fluxo
    OrdemCompra ordem;
    memset(&ordem, 0, sizeof(OrdemCompra));
    ordem.id_ordem = id;

    // Sorteia dois ativos distintos para compor o par da ordem
    int idx1 = rand() % total_ativos;
    int idx2;
    do { idx2 = rand() % total_ativos; } while (idx2 == idx1);
    strncpy(ordem.ativo1, ativos[idx1], sizeof(ordem.ativo1) - 1);
    strncpy(ordem.ativo2, ativos[idx2], sizeof(ordem.ativo2) - 1);

    printf("ORDEM #%d — iniciada (%s e %s)\n", id, ordem.ativo1, ordem.ativo2);

    // --- ETAPA 1: COTACAO (via processo Splitter-Aggregator) ---
    // A operacao delega ao processo externo splitter.c a tarefa de cotar os dois
    // ativos em paralelo e nos retornar os precos e o TTL consolidados.
    int res_cotacao = cotar(&ordem);
    if (res_cotacao < 0) {
        ordem.status = STATUS_FALHA;
        printar_log(&ordem);
        return NULL;
    }
    printf("ORDEM #%d — cotacao: %s=%.2f | %s=%.2f | TTL=%dms\n",
           id, ordem.ativo1, ordem.preco1, ordem.ativo2, ordem.preco2, ordem.ttl_ms);

    // Inicia o relogio do TTL somente apos receber a cotacao
    struct timeval relogio_ttl;
    gettimeofday(&relogio_ttl, NULL);

    // Verifica TTL antes de enviar ao risco
    int valido = ttl_valido(&ordem, &relogio_ttl);
    if (!valido) {
        ordem.status = STATUS_TTL_EXPIRADO;
        printar_log(&ordem);
        return NULL;
    }

    // --- ETAPA 2: ANALISE DE RISCO ---
    printf("ORDEM #%d — enviando ao risco\n", id);
    int socket_risco = conectar(PORTA_RISCO);
    if (socket_risco < 0) {
        ordem.status = STATUS_FALHA;
        printar_log(&ordem);
        return NULL;
    }

    // Envia a ordem com precos para o servico de risco avaliar
    write(socket_risco, &ordem, sizeof(OrdemCompra));
    // Recebe a ordem enriquecida com score_risco e risco_aprovado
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

    // Verifica TTL novamente antes das compras (pode ter passado durante a analise de risco)
    valido = ttl_valido(&ordem, &relogio_ttl);
    if (!valido) {
        ordem.status = STATUS_TTL_EXPIRADO;
        printar_log(&ordem);
        return NULL;
    }

    // --- ETAPA 3: COMPRAS PARALELAS ---
    // Dispara as duas compras em threads separadas para execucao simultânea.
    // Esta é a atomicidade da transacao: as duas compras devem ocorrer juntas.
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

    // Aguarda ambas as compras terminarem (Wait-for-All)
    pthread_join(t_compra1, NULL);
    pthread_join(t_compra2, NULL);

    // --- COMPENSACAO (Saga Pattern) ---
    // Se uma compra falhar, precisamos reverter a que teve sucesso
    if (argC1.status_resultado != STATUS_OK && argC2.status_resultado != STATUS_OK) {
        printf("ORDEM #%d — falha nas duas compras\n", id);
        ordem.status = STATUS_FALHA;
        printar_log(&ordem);
        return NULL;
    }
    // Compra 1 OK, Compra 2 falhou: compensa vendendo o ativo 1
    if (argC1.status_resultado == STATUS_OK && argC2.status_resultado != STATUS_OK) {
        printf("ORDEM #%d — falha em %s -  %s\n VENDIDO COMO COMPENSAÇÃO.\n", id, ordem.ativo2, ordem.ativo1);
        ordem.status = argC2.status_resultado;
        printar_log(&ordem);
        return NULL;
    }
    // Compra 2 OK, Compra 1 falhou: compensa vendendo o ativo 2
    if (argC1.status_resultado != STATUS_OK && argC2.status_resultado == STATUS_OK) {
        printf("ORDEM #%d — falha em %s -  %s\n VENDIDO COMO COMPENSAÇÃO.\n", id, ordem.ativo1, ordem.ativo2);
        ordem.status = argC1.status_resultado;
        printar_log(&ordem);
        return NULL;
    }

    // Enriquece a ordem com os recibos das duas compras concluidas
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
    // Aloca um array de thread handles para podermos fazer join em todas
    pthread_t *threads = malloc(num_ordens * sizeof(pthread_t));

    for (i = 0; i < num_ordens; i++) {
        // Aloca o ID no heap para evitar race condition (cada thread recebe seu proprio ponteiro)
        int *id = malloc(sizeof(int));
        pthread_mutex_lock(&mutex_id);
        *id = proximo_id++;
        pthread_mutex_unlock(&mutex_id);
        pthread_create(&threads[i], NULL, processar_ordem, id);
    }

    // Aguarda todas as ordens terminarem antes de encerrar o programa
    for (i = 0; i < num_ordens; i++) {
        pthread_join(threads[i], NULL);
    }

    printf("Batch concluido.\n");

    free(threads);
    pthread_mutex_destroy(&mutex_log);
    pthread_mutex_destroy(&mutex_id);
    return 0;
}
