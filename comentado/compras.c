// compras.c — Serviço de Execução de Compras (porta 8003)
//
// PADRÕES:
//   1. Content Enricher: adiciona id_recibo e ts_compra à Order.
//      Ref: https://www.enterpriseintegrationpatterns.com/patterns/messaging/DataEnricher.html
//   2. Suporte ao Retry Pattern: retorna STATUS_BUSY 30% das vezes.
//      Ref: https://learn.microsoft.com/en-us/azure/architecture/patterns/retry
//
// Por que STATUS_BUSY em vez de fechar o socket?
//   O Retry Pattern pressupõe que a falha é TRANSITÓRIA — o serviço está
//   momentaneamente sobrecarregado, mas voltará a funcionar em breve.
//   Se fechássemos o socket, o orquestrador teria que reconectar, pagando
//   o custo do TCP handshake novamente. Mantendo o socket aberto,
//   o orquestrador apenas reenvia a mesma struct pelo mesmo fd.
//   Isso modela fielmente o cenário de "service temporarily unavailable"
//   encontrado em sistemas de pagamento e corretoras reais.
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

// Probabilidade de retornar STATUS_BUSY (falha transitória simulada).
// 30 em 100 tentativas retornam busy — o orquestrador deve fazer retry.
#define PROB_BUSY 30

// proximo_recibo: gerador simples de IDs de recibo.
// Em um sistema real, seria um UUID ou número gerado pelo sistema de pagamento.
static int proximo_recibo = 1000;

void reap(int s) { (void)s; while (waitpid(-1, NULL, WNOHANG) > 0); }

// atender: gerencia uma conexão de compra, incluindo retries.
//
// Protocolo especial desta função:
//   - O socket é mantido aberto em um while(1).
//   - Se o sorteio der BUSY, envia STATUS_BUSY e aguarda novo recv().
//   - O orquestrador reenvia a mesma Order no mesmo fd (retry).
//   - Se o sorteio der OK, enriquece a struct e envia STATUS_OK.
//   - Se o orquestrador desistir (3 tentativas), ele fecha o fd.
//     read() retorna 0 (EOF), e saímos do loop.
void atender(int client_fd) {
    Order order;

    while (1) {
        // Aguarda a Order do orquestrador (bloqueante).
        // Retorna 0 se o orquestrador fechou a conexão (desistiu do retry).
        int n = read(client_fd, &order, sizeof(Order));
        if (n <= 0) break;

        printf("[COMPRAS] order #%d — tentativa de compra: %s @ %.2f\n",
               order.order_id, order.ativo1, order.preco1);

        usleep(30000 + rand() % 90000); // simula latência de clearing/liquidação

        // === RETRY PATTERN: simula falha transitória ===
        // rand() % 100 gera [0, 99]. Se < PROB_BUSY (30), é "busy".
        // Neste caso, respondemos STATUS_BUSY e voltamos ao topo do loop
        // SEM fechar o socket — o orquestrador vai reenviar no mesmo fd.
        if ((rand() % 100) < PROB_BUSY) {
            order.status = STATUS_BUSY;
            printf("[COMPRAS] order #%d — STATUS_BUSY (retry esperado)\n", order.order_id);
            write(client_fd, &order, sizeof(Order)); // avisa o orquestrador
            continue; // aguarda próxima tentativa no mesmo socket
        }

        // === CONTENT ENRICHER: preenche dados da compra bem-sucedida ===
        // id_recibo1 é usado pelo orquestrador para armazenar no campo correto.
        // O orquestrador faz duas chamadas a este serviço:
        //   1ª chamada → resultado vai para order.id_recibo1
        //   2ª chamada → resultado vai para order.id_recibo2
        order.id_recibo1 = proximo_recibo++;
        clock_gettime(CLOCK_REALTIME, &order.ts_compra); // timestamp da execução real
        order.status = STATUS_OK;

        printf("[COMPRAS] order #%d — SUCESSO — recibo #%d\n",
               order.order_id, order.id_recibo1);

        write(client_fd, &order, sizeof(Order));
        break; // compra concluída, encerra esta conexão
    }

    close(client_fd);
}

int main() {
    // XOR com getpid() para sementes diferentes quando múltiplos filhos
    // são criados no mesmo segundo (evita sequências rand() idênticas).
    srand((unsigned)time(NULL) ^ (unsigned)getpid());
    signal(SIGCHLD, reap);

    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    int opt = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr;
    addr.sin_family      = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port        = htons(PORT_COMPRAS);
    bind(server_fd, (struct sockaddr *)&addr, sizeof(addr));
    listen(server_fd, 10);

    printf("[COMPRAS] aguardando na porta %d...\n", PORT_COMPRAS);

    while (1) {
        struct sockaddr_in client_addr;
        socklen_t len = sizeof(client_addr);
        int client_fd = accept(server_fd, (struct sockaddr *)&client_addr, &len);
        if (client_fd < 0) continue;

        // fork() para processar compras em paralelo:
        // cada ordem do batch pode estar comprando ao mesmo tempo.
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
