// Grupo E — Yan Oehling, Raiden Igarashi, Enzo Custodio - INE5645 2026.1

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <time.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <pthread.h>
#include "config.h"

int proximo_recibo = 1;
pthread_mutex_t mutex_recibo;

// === ATENDER CLIENTE (THREAD) ===
void *atender_cliente(void *arg) {
    int socket_cliente = *((int *)arg);
    free(arg);

    OrdemCompra ordem;
    // Le os dados da requisicao vindos do orquestrador
    int bytes_lidos = read(socket_cliente, &ordem, sizeof(OrdemCompra));
    if (bytes_lidos > 0) {
        printf("ORDEM #%d — compra recebida: %s @ %.2f\n", ordem.id_ordem, ordem.ativo1, ordem.preco1);

        // Simula o tempo de latencia do mercado de ativos
        usleep((COMPRAS_LATENCIA_MIN_MS + rand() % (COMPRAS_LATENCIA_MAX_MS - COMPRAS_LATENCIA_MIN_MS)) * 1000);

        // Simula problemas na execucao da compra
        if (rand() % 100 >= COMPRAS_TAXA_SUCESSO) {
            ordem.status = STATUS_FALHA;
            printf("ORDEM #%d — compra FALHOU em %s\n", ordem.id_ordem, ordem.ativo1);
            write(socket_cliente, &ordem, sizeof(OrdemCompra));
            close(socket_cliente);
            return NULL;
        }

        // Garante acesso exclusivo a verificacao de TTL e ao recibo global
        pthread_mutex_lock(&mutex_recibo);

        // Verifica o TTL no momento exato da compra final
        struct timespec agora;
        clock_gettime(CLOCK_REALTIME, &agora);
        long tempo_decorrido = (agora.tv_sec - ordem.timestamp_cotacao.tv_sec) * 1000L +
                               (agora.tv_nsec - ordem.timestamp_cotacao.tv_nsec) / 1000000L;

        if (tempo_decorrido >= ordem.ttl_ms) {
            pthread_mutex_unlock(&mutex_recibo);
            ordem.status = STATUS_TTL_EXPIRADO;
            printf("ORDEM #%d — compra RECUSADA (TTL expirado na corretora: %ldms >= %dms)\n", 
                   ordem.id_ordem, tempo_decorrido, ordem.ttl_ms);
            write(socket_cliente, &ordem, sizeof(OrdemCompra));
            close(socket_cliente);
            return NULL;
        }

        // Gera recibo unico para a operacao confirmada
        ordem.id_recibo1 = proximo_recibo++;
        pthread_mutex_unlock(&mutex_recibo);

        clock_gettime(CLOCK_REALTIME, &ordem.timestamp_compra);
        ordem.status = STATUS_OK;
        printf("ORDEM #%d — compra OK (recibo #%d)\n", ordem.id_ordem, ordem.id_recibo1);

        // Informa orquestrador sobre o resultado final da transacao
        write(socket_cliente, &ordem, sizeof(OrdemCompra));
    }

    close(socket_cliente);
    return NULL;
}

// === MAIN (SERVIDOR DE SOCKETS) ===
int main() {
    srand(time(NULL));
    // Inicializa o controle de acesso concorrente do sistema
    pthread_mutex_init(&mutex_recibo, NULL);

    int socket_servidor = socket(AF_INET, SOCK_STREAM, 0);
    int opcao_reuso = 1;
    setsockopt(socket_servidor, SOL_SOCKET, SO_REUSEADDR, &opcao_reuso, sizeof(opcao_reuso));

    struct sockaddr_in endereco;
    endereco.sin_family = AF_INET;
    endereco.sin_addr.s_addr = htonl(INADDR_ANY);
    endereco.sin_port = htons(PORTA_COMPRAS);
    int tamanho = sizeof(endereco);
    bind(socket_servidor, (struct sockaddr *)&endereco, tamanho);
    listen(socket_servidor, 10);

    printf("Compras aguardando na porta %d... (sucesso: %d%%)\n", PORTA_COMPRAS, COMPRAS_TAXA_SUCESSO);

    while (1) {
        struct sockaddr_in endereco_cliente;
        socklen_t tamanho_endereco = sizeof(endereco_cliente);
        int socket_cliente = accept(socket_servidor, (struct sockaddr *)&endereco_cliente, &tamanho_endereco);
        if (socket_cliente < 0) continue;

        // Aceita conexao e cria ponteiro dedicado a memoria local da nova thread
        int *ponteiro_socket = malloc(sizeof(int));
        *ponteiro_socket = socket_cliente;

        pthread_t thread;
        pthread_create(&thread, NULL, atender_cliente, ponteiro_socket);
        pthread_detach(thread);
    }

    pthread_mutex_destroy(&mutex_recibo);
    close(socket_servidor);
    return 0;
}
