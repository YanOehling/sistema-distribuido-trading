// compras.c — servico de execucao de compras (porta 8003)
// Padroes: Content Enricher (recibo + timestamp) + suporte ao Retry Pattern (STATUS_BUSY)
// Grupo E — Yan, Raiden, Enzo Custodio — INE5645 UFSC 2026/1

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <time.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <sys/wait.h>
#include <signal.h>
#include "protocolo.h"

// === CONFIGURACOES (ajustaveis) ===
#define LATENCIA_MIN_US   30000   // latencia minima: 30ms
#define LATENCIA_MAX_US   120000  // latencia maxima: 120ms
#define CHANCE_BUSY       30      // % de chance de retornar STATUS_BUSY

int proximo_recibo = 1000;

void limpar_zumbis(int sig) { (void)sig; while (waitpid(-1, NULL, WNOHANG) > 0); }

// atende um cliente — mantem socket aberto para suportar retry do orquestrador
void atender_cliente(int cliente_fd) {
    Order ordem;

    // loop de retry: fica recebendo reenvios do orquestrador
    while (1) {
        int n = read(cliente_fd, &ordem, sizeof(Order));
        if (n <= 0) break; // cliente fechou conexao (desistiu do retry)

        printf("[COMPRAS] #%d — tentativa compra: %s @ %.2f\n",
               ordem.order_id, ordem.ativo1, ordem.preco1);

        // simula latencia de processamento
        usleep(LATENCIA_MIN_US + rand() % (LATENCIA_MAX_US - LATENCIA_MIN_US));

        // Retry Pattern: simula falha transitoria (CHANCE_BUSY %)
        if ((rand() % 100) < CHANCE_BUSY) {
            ordem.status = STATUS_BUSY;
            printf("[COMPRAS] #%d — STATUS_BUSY\n", ordem.order_id);
            write(cliente_fd, &ordem, sizeof(Order));
            continue; // mantem conexao, aguarda retry
        }

        // Content Enricher: preenche recibo e timestamp
        ordem.id_recibo1 = proximo_recibo++;
        clock_gettime(CLOCK_REALTIME, &ordem.ts_compra);
        ordem.status = STATUS_OK;

        printf("[COMPRAS] #%d — SUCESSO — recibo #%d\n",
               ordem.order_id, ordem.id_recibo1);

        write(cliente_fd, &ordem, sizeof(Order));
        break; // compra ok, encerra conexao
    }

    close(cliente_fd);
}

int main() {
    srand(time(NULL) ^ getpid());
    signal(SIGCHLD, limpar_zumbis);

    int servidor_fd = socket(AF_INET, SOCK_STREAM, 0);
    int opt = 1;
    setsockopt(servidor_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in endereco;
    endereco.sin_family      = AF_INET;
    endereco.sin_addr.s_addr = htonl(INADDR_ANY);
    endereco.sin_port        = htons(PORTA_COMPRAS);
    int tamanho = sizeof(endereco);
    bind(servidor_fd, (struct sockaddr *)&endereco, tamanho);
    listen(servidor_fd, 10);

    printf("[COMPRAS] aguardando na porta %d...\n", PORTA_COMPRAS);

    while (1) {
        struct sockaddr_in end_cliente;
        socklen_t tam = sizeof(end_cliente);
        int cliente_fd = accept(servidor_fd, (struct sockaddr *)&end_cliente, &tam);
        if (cliente_fd < 0) continue;

        pid_t pid = fork();
        if (pid == 0) {
            close(servidor_fd);
            atender_cliente(cliente_fd);
            exit(0);
        }
        close(cliente_fd);
    }
    return 0;
}
