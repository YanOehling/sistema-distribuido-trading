// Grupo E — Yan Oehling, Raiden Igarashi, Enzo Custodio - INE5645 2026.1

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <time.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <pthread.h>
#include "config.h"


// === ATENDER CLIENTE (THREAD) ===
void *atender_cliente(void *arg) {
    int socket_cliente = *((int *)arg);
    free(arg);

    OrdemCompra ordem;
    // Aguarda e le a ordem enviada pelo cliente
    int bytes_lidos = read(socket_cliente, &ordem, sizeof(OrdemCompra));
    if (bytes_lidos > 0) {
        // Aplica delay simulando o tempo de processamento
        usleep((RISCO_LATENCIA_MIN_MS + rand() % (RISCO_LATENCIA_MAX_MS - RISCO_LATENCIA_MIN_MS)) * 1000);

        // Dispara falha injetada para simular instabilidade
        if (rand() % 100 >= RISCO_TAXA_SUCESSO) {
            ordem.status = STATUS_FALHA;
            ordem.risco_aprovado = 0;
            printf("ORDEM #%d — risco FALHOU (erro no servico)\n", ordem.id_ordem);
            write(socket_cliente, &ordem, sizeof(OrdemCompra));
            close(socket_cliente);
            return NULL;
        }

        // Calcula score de risco e determina a aprovacao
        ordem.score_risco = rand() % 101;
        ordem.risco_aprovado = (ordem.score_risco >= RISCO_SCORE_MINIMO) ? 1 : 0;
        ordem.status = ordem.risco_aprovado ? STATUS_OK : STATUS_FALHA;

        printf("ORDEM #%d — risco score=%d — %s\n",
               ordem.id_ordem, ordem.score_risco,
               ordem.risco_aprovado ? "APROVADA" : "REPROVADA");

        // Envia de volta a resposta enriquecida
        write(socket_cliente, &ordem, sizeof(OrdemCompra));
    }
    close(socket_cliente);
    return NULL;
}

// === MAIN (SERVIDOR DE SOCKETS) ===
int main() {
    srand(time(NULL));

    int socket_servidor = socket(AF_INET, SOCK_STREAM, 0);
    int opcao_reuso = 1;
    setsockopt(socket_servidor, SOL_SOCKET, SO_REUSEADDR, &opcao_reuso, sizeof(opcao_reuso));

    struct sockaddr_in endereco;
    endereco.sin_family = AF_INET;
    endereco.sin_addr.s_addr = htonl(INADDR_ANY);
    endereco.sin_port = htons(PORTA_RISCO);
    int tamanho = sizeof(endereco);
    
    // Vincula configuracoes de porta e comeca a ouvir
    bind(socket_servidor, (struct sockaddr *)&endereco, tamanho);
    listen(socket_servidor, 10);

    printf("Risco aguardando na porta %d... (sucesso: %d%%)\n", PORTA_RISCO, RISCO_TAXA_SUCESSO);

    // Servidor opera em laco infinito, distribuindo conexoes
    while (1) {
        struct sockaddr_in endereco_cliente;
        socklen_t tamanho_endereco = sizeof(endereco_cliente);
        int socket_cliente = accept(socket_servidor, (struct sockaddr *)&endereco_cliente, &tamanho_endereco);
        if (socket_cliente < 0) continue;

        int *ponteiro_socket = malloc(sizeof(int));
        *ponteiro_socket = socket_cliente;

        // Repassa execucao ao contexto da thread local
        pthread_t thread;
        pthread_create(&thread, NULL, atender_cliente, ponteiro_socket);
        pthread_detach(thread);
    }

    close(socket_servidor);
    return 0;
}
