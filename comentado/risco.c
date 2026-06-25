// risco.c — Serviço de Análise de Risco (porta 8002)
//
// PADRÃO: Content Enricher
// Ref: https://www.enterpriseintegrationpatterns.com/patterns/messaging/DataEnricher.html
//
// Este processo recebe uma Order já enriquecida com cotações e adiciona
// dois campos: score_risco (0-100) e risco_aprovado (sim/não).
//
// Por que é stateless?
//   O serviço não guarda estado entre requisições. Cada Order traz todos
//   os dados necessários para a decisão. Isso torna o serviço escalável
//   (qualquer instância pode atender qualquer requisição) e manutenível
//   (não há estado corrompido entre chamadas).
//
// Latência aleatória: simula o tempo real de modelos de risco que
// consultam bases de dados de mercado, histórico de crédito, etc.
//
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

// SCORE_MINIMO: limiar de aprovação da ordem.
// Score >= 40 => aprovado para compra.
// Score < 40  => operação rejeitada (risco muito alto).
// Em um sistema real, esse valor seria calibrado com dados históricos.
#define SCORE_MINIMO 40

void reap(int s) { (void)s; while (waitpid(-1, NULL, WNOHANG) > 0); }

// atender: processa uma Order recebida via TCP.
// Gera o score de risco e sinaliza aprovação ou reprovação.
void atender(int client_fd) {
    Order order;
    read(client_fd, &order, sizeof(Order));

    printf("[RISCO] order #%d recebida — %s=%.2f | %s=%.2f\n",
           order.order_id, order.ativo1, order.preco1,
           order.ativo2, order.preco2);

    // Simula tempo de análise de risco (pode ser lento em produção:
    // consultas a históricos, modelos de ML, APIs externas, etc.)
    usleep(50000 + rand() % 150000); // 50ms a 200ms

    // === CONTENT ENRICHER: preenche os dados de risco na struct ===
    // rand() % 101 gera um número de 0 a 100 inclusive.
    order.score_risco    = rand() % 101;
    order.risco_aprovado = (order.score_risco >= SCORE_MINIMO) ? 1 : 0;

    // Sinaliza o status de saída para o orquestrador:
    // STATUS_OK => orquestrador vai prosseguir para as compras.
    // STATUS_FALHA => orquestrador vai abortar a operação.
    order.status = order.risco_aprovado ? STATUS_OK : STATUS_FALHA;

    printf("[RISCO] order #%d — score=%d — %s\n",
           order.order_id, order.score_risco,
           order.risco_aprovado ? "APROVADA" : "REPROVADA");

    write(client_fd, &order, sizeof(Order));
    close(client_fd);
}

int main() {
    srand((unsigned)time(NULL));
    signal(SIGCHLD, reap); // evita zumbis

    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    int opt = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr;
    addr.sin_family      = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port        = htons(PORT_RISCO);
    bind(server_fd, (struct sockaddr *)&addr, sizeof(addr));
    listen(server_fd, 10);

    printf("[RISCO] aguardando na porta %d...\n", PORT_RISCO);

    while (1) {
        struct sockaddr_in client_addr;
        socklen_t len = sizeof(client_addr);
        int client_fd = accept(server_fd, (struct sockaddr *)&client_addr, &len);
        if (client_fd < 0) continue;

        // fork() para atender N ordens do batch concorrentemente.
        // O pai retorna ao accept() imediatamente; o filho processa a ordem.
        pid_t pid = fork();
        if (pid == 0) {
            close(server_fd);
            atender(client_fd);
            exit(0);
        }
        close(client_fd);
    }
    return 0;
}
