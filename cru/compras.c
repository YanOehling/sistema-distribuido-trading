// Grupo E — Yan Oehling, Raiden Igarashi, Enzo Custodio - INE5645 2026.1

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <time.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <pthread.h>
#include "protocolo.h"

// === CONFIGURACOES (ajustaveis) ===
#define LATENCIA_MIN_US  800000 // latencia minima: 0.8s
#define LATENCIA_MAX_US  1500000 // latencia maxima: 1.5s

int proximo_recibo = 1000;
pthread_mutex_t mutex_recibo;

// === ATENDER CLIENTE ===
void *atender_cliente(void *arg) {
    int cliente_fd = *((int *)arg);
    free(arg);
    
    Order ordem;

    int n = read(cliente_fd, &ordem, sizeof(Order));
    if (n > 0) {
        printf("[COMPRAS] #%d — compra: %s @ %.2f\n", ordem.order_id, ordem.ativo1, ordem.preco1);

        usleep(LATENCIA_MIN_US + rand() % (LATENCIA_MAX_US - LATENCIA_MIN_US));

        pthread_mutex_lock(&mutex_recibo);
        ordem.id_recibo1 = proximo_recibo++;
        pthread_mutex_unlock(&mutex_recibo);

        clock_gettime(CLOCK_REALTIME, &ordem.ts_compra);

        ordem.status = STATUS_OK;
        printf("[COMPRAS] #%d — SUCESSO (recibo #%d)\n", ordem.order_id, ordem.id_recibo1);

        write(cliente_fd, &ordem, sizeof(Order));
    }

    close(cliente_fd);
    return NULL;
}

// === MAIN ===
int main() {
    srand(time(NULL));
    pthread_mutex_init(&mutex_recibo, NULL);

    int servidor_fd = socket(AF_INET, SOCK_STREAM, 0);
    int opt = 1;
    setsockopt(servidor_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in endereco;
    endereco.sin_family = AF_INET;
    endereco.sin_addr.s_addr = htonl(INADDR_ANY);
    endereco.sin_port = htons(PORTA_COMPRAS);
    int tamanho = sizeof(endereco);
    bind(servidor_fd, (struct sockaddr *)&endereco, tamanho);
    listen(servidor_fd, 10);

    printf("[COMPRAS] aguardando na porta %d...\n", PORTA_COMPRAS);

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

    pthread_mutex_destroy(&mutex_recibo);
    close(servidor_fd);
    return 0;
}
