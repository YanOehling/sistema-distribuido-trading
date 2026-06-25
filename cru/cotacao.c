// Grupo E — Yan Oehling, Raiden Igarashi, Enzo Custodio - INE5645 2026.1

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <pthread.h>
#include "protocolo.h"

// === CONFIGURACOES (ajustaveis) ===
#define LATENCIA_MIN_US  800000 // latencia minima: 0.8s
#define LATENCIA_MAX_US  1500000 // latencia maxima: 1.5s
#define TTL_MIN_MS  5000 // ttl minimo da cotacao (5s)
#define TTL_MAX_MS  8000 // ttl maximo da cotacao (8s)

typedef struct { char nome[16]; double base; double variacao; } Ativo;
Ativo tabela_precos[] = {
    { "ETH/USDT", 1300.0, 150.0 },
    { "USD/BRL", 5.0, 0.5 },
    { "BTC/USDT", 42000.0, 2000.0 },
    { "BNB/USDT", 310.0, 30.0 },
};
int total_ativos = sizeof(tabela_precos) / sizeof(tabela_precos[0]);

// === ATENDER CLIENTE ===
void *atender_cliente(void *arg) {
    int cliente_fd = *((int *)arg);
    free(arg);
    
    Order ordem;
    int n = read(cliente_fd, &ordem, sizeof(Order));
    if (n > 0) {
        usleep(LATENCIA_MIN_US + rand() % (LATENCIA_MAX_US - LATENCIA_MIN_US));

        ordem.preco1 = 0.0;
        for (int i = 0; i < total_ativos; i++) {
            if (strcmp(tabela_precos[i].nome, ordem.ativo1) == 0) {
                double v = ((double)rand() / RAND_MAX) * tabela_precos[i].variacao;
                if (rand() % 2) v = -v;
                ordem.preco1 = tabela_precos[i].base + v;
                break;
            }
        }
        
        ordem.ttl_ms = TTL_MIN_MS + rand() % (TTL_MAX_MS - TTL_MIN_MS);
        clock_gettime(CLOCK_REALTIME, &ordem.ts_cotacao);
        ordem.status = STATUS_OK;

        printf("[COTACAO] ordem #%d: %s = %.2f (TTL: %dms)\n",
               ordem.order_id, ordem.ativo1, ordem.preco1, ordem.ttl_ms);

        write(cliente_fd, &ordem, sizeof(Order));
    }
    close(cliente_fd);
    return NULL;
}

// === MAIN ===
int main() {
    srand(time(NULL));

    int servidor_fd = socket(AF_INET, SOCK_STREAM, 0);
    int opt = 1;
    setsockopt(servidor_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in endereco;
    endereco.sin_family = AF_INET;
    endereco.sin_addr.s_addr = htonl(INADDR_ANY);
    endereco.sin_port = htons(PORTA_COTACAO);
    int tamanho = sizeof(endereco);
    bind(servidor_fd, (struct sockaddr *)&endereco, tamanho);
    listen(servidor_fd, 10);

    printf("[COTACAO] aguardando na porta %d...\n", PORTA_COTACAO);

    while (1) {
        struct sockaddr_in end_cliente;
        socklen_t tam = sizeof(end_cliente);
        int cliente_fd = accept(servidor_fd, (struct sockaddr *)&end_cliente, &tam);
        if (cliente_fd < 0) continue;

        int *fd_ptr = malloc(sizeof(int));
        *fd_ptr = cliente_fd;

        pthread_t thread;
        pthread_create(&thread, NULL, atender_cliente, fd_ptr);
        pthread_detach(thread);
    }

    close(servidor_fd);
    return 0;
}
