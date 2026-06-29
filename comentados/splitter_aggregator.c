// Grupo E — Yan Oehling, Raiden Igarashi, Enzo Custodio - INE5645 2026.1

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <pthread.h>
#include "config.h"

// === STRUCT INTERNA DO SPLITTER ===
// Transporta apenas o pacote de cotacao em vez da ordem de compra inteira.
// O ID de correlacao mantem as chamadas alinhadas com a ordem original.
typedef struct {
    MensagemCotacao requisicao;
    MensagemCotacao resposta;
    int sucesso;
} ArgSplitter;

// === THREAD SPLITTER ===
// Executa a requisicao de uma MensagemCotacao individual junto ao servico
void *cotar(void *arg) {
    ArgSplitter *dados = (ArgSplitter *)arg;
    dados->sucesso = 0;

    int file_descriptor = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in endereco;
    endereco.sin_family = AF_INET;
    endereco.sin_addr.s_addr = inet_addr(IP_SERVIDOR);
    endereco.sin_port = htons(PORTA_COTACAO);
    int tamanho_endereco = sizeof(endereco);

    // Timeout local, aplicado de forma independente da operacao.
    struct timeval timeout;
    timeout.tv_sec = TIMEOUT_SISTEMA_MS / 1000;
    timeout.tv_usec = (TIMEOUT_SISTEMA_MS % 1000) * 1000;
    setsockopt(file_descriptor, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

    if (connect(file_descriptor, (struct sockaddr *)&endereco, tamanho_endereco) == -1) {
        close(file_descriptor);
        return NULL;
    }

    dados->resposta = dados->requisicao;
    write(file_descriptor, &dados->resposta, sizeof(MensagemCotacao));
    int bytes_lidos = read(file_descriptor, &dados->resposta, sizeof(MensagemCotacao));
    if (bytes_lidos == (int)sizeof(MensagemCotacao) && dados->resposta.status == STATUS_OK) {
        dados->sucesso = 1;
    }

    close(file_descriptor);
    return NULL;
}

// === ATENDER CLIENTE (SPLITTER/AGGREGATOR) ===
// Gerencia a divisao (Splitter) e agregacao (Wait-for-All Aggregator) da Ordem.
void *atender_cliente(void *arg) {
    int socket_cliente = *((int *)arg);
    free(arg);

    OrdemCompra ordem;
    // Recebe a ordem COMPLETA proveniente de operacao.c
    int bytes_lidos = read(socket_cliente, &ordem, sizeof(OrdemCompra));
    if (bytes_lidos <= 0) {
        close(socket_cliente);
        return NULL;
    }

    int tentativa;
    for (tentativa = 1; tentativa <= COTACAO_MAX_TENTATIVAS; tentativa++) {
        pthread_t t1, t2;
        ArgSplitter arg1, arg2;

        // -- FASE SPLITTER --
        // Extraimos os dados da ordem para popular a MensagemCotacao reduzida.
        memset(&arg1.requisicao, 0, sizeof(MensagemCotacao));
        arg1.requisicao.id_correlacao = ordem.id_ordem;
        strncpy(arg1.requisicao.ativo, ordem.ativo1, sizeof(arg1.requisicao.ativo) - 1);

        memset(&arg2.requisicao, 0, sizeof(MensagemCotacao));
        arg2.requisicao.id_correlacao = ordem.id_ordem;
        strncpy(arg2.requisicao.ativo, ordem.ativo2, sizeof(arg2.requisicao.ativo) - 1);

        if (tentativa == 1) {
            printf("ORDEM #%d — splitter: enviando %s e %s em paralelo\n",
                   ordem.id_ordem, ordem.ativo1, ordem.ativo2);
        }

        // Dispara o paralelismo para cada cotacao
        pthread_create(&t1, NULL, cotar, &arg1);
        pthread_create(&t2, NULL, cotar, &arg2);

        // -- FASE AGGREGATOR --
        // O join funciona como uma barreira que consolida o resultado do Fan-Out
        pthread_join(t1, NULL);
        pthread_join(t2, NULL);

        // Agrega os dados fragmentados de volta na OrdemCompra principal
        if (arg1.sucesso && arg2.sucesso) {
            printf("ORDEM #%d — aggregator: ambas cotacoes recebidas\n", ordem.id_ordem);
            ordem.preco1 = arg1.resposta.preco;
            ordem.preco2 = arg2.resposta.preco;
            if (arg1.resposta.ttl_ms < arg2.resposta.ttl_ms)
                ordem.ttl_ms = arg1.resposta.ttl_ms;
            else
                ordem.ttl_ms = arg2.resposta.ttl_ms;
            ordem.timestamp_cotacao = arg1.resposta.timestamp;
            ordem.status = STATUS_OK;
            
            // Devolve a ordem enriquecida
            write(socket_cliente, &ordem, sizeof(OrdemCompra));
            close(socket_cliente);
            return NULL;
        }

        // Em caso de falha, aplica retry com backoff exponencial
        if (tentativa < COTACAO_MAX_TENTATIVAS) {
            int backoff = COTACAO_BACKOFF_BASE_MS * (1 << (tentativa - 1));
            printf("ORDEM #%d — aggregator falhou (timeout). Tentativa %d/%d. Retrying em %dms (backoff exponencial)...\n",
                   ordem.id_ordem, tentativa, COTACAO_MAX_TENTATIVAS, backoff);
            usleep(backoff * 1000);
        }
    }

    printf("ORDEM #%d — aggregator falhou definitivamente apos %d tentativas\n",
           ordem.id_ordem, COTACAO_MAX_TENTATIVAS);
    ordem.status = STATUS_FALHA;
    write(socket_cliente, &ordem, sizeof(OrdemCompra));
    close(socket_cliente);
    return NULL;
}

// === MAIN ===
// Inicia o processo independente que atuara como Splitter-Aggregator na porta configurada.
int main() {
    srand(time(NULL));

    int socket_servidor = socket(AF_INET, SOCK_STREAM, 0);
    int opcao_reuso = 1;
    setsockopt(socket_servidor, SOL_SOCKET, SO_REUSEADDR, &opcao_reuso, sizeof(opcao_reuso));

    struct sockaddr_in endereco;
    endereco.sin_family = AF_INET;
    endereco.sin_addr.s_addr = htonl(INADDR_ANY);
    endereco.sin_port = htons(PORTA_SPLITTER_AGGREGATOR);
    int tamanho = sizeof(endereco);
    bind(socket_servidor, (struct sockaddr *)&endereco, tamanho);
    listen(socket_servidor, 10);

    printf("Splitter-Aggregator aguardando na porta %d...\n", PORTA_SPLITTER_AGGREGATOR);

    // Aceita requisicoes de operacao.c (Process Manager) e as trata como hubs isolados
    while (1) {
        struct sockaddr_in endereco_cliente;
        socklen_t tamanho_endereco = sizeof(endereco_cliente);
        int socket_cliente = accept(socket_servidor, (struct sockaddr *)&endereco_cliente, &tamanho_endereco);
        if (socket_cliente < 0) continue;

        int *ponteiro_socket = malloc(sizeof(int));
        *ponteiro_socket = socket_cliente;

        pthread_t thread;
        pthread_create(&thread, NULL, atender_cliente, ponteiro_socket);
        pthread_detach(thread);
    }

    return 0;
}
