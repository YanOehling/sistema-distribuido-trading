// risco.c — servico de analise de risco (porta 8002)
// Padrao: Content Enricher — preenche score_risco e risco_aprovado na Order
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
#define LATENCIA_MIN_US   50000    // latencia minima: 50ms
#define LATENCIA_MAX_US   200000   // latencia maxima: 200ms
#define SCORE_MINIMO      40       // score >= 40 = aprovado

void limpar_zumbis(int sig) { (void)sig; while (waitpid(-1, NULL, WNOHANG) > 0); }

// atende um cliente — Content Enricher: preenche score e aprovacao
void atender_cliente(int cliente_fd) {
    Order ordem;
    read(cliente_fd, &ordem, sizeof(Order));

    printf("[RISCO] #%d recebida — %s=%.2f | %s=%.2f\n",
           ordem.order_id, ordem.ativo1, ordem.preco1,
           ordem.ativo2, ordem.preco2);

    // simula latencia de analise
    usleep(LATENCIA_MIN_US + rand() % (LATENCIA_MAX_US - LATENCIA_MIN_US));

    // Content Enricher: preenche campos de risco
    ordem.score_risco    = rand() % 101;
    ordem.risco_aprovado = (ordem.score_risco >= SCORE_MINIMO) ? 1 : 0;
    ordem.status         = ordem.risco_aprovado ? STATUS_OK : STATUS_FALHA;

    printf("[RISCO] #%d — score=%d — %s\n",
           ordem.order_id, ordem.score_risco,
           ordem.risco_aprovado ? "APROVADA" : "REPROVADA");

    write(cliente_fd, &ordem, sizeof(Order));
    close(cliente_fd);
}

int main() {
    srand(time(NULL));
    signal(SIGCHLD, limpar_zumbis);

    int servidor_fd = socket(AF_INET, SOCK_STREAM, 0);
    int opt = 1;
    setsockopt(servidor_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in endereco;
    endereco.sin_family      = AF_INET;
    endereco.sin_addr.s_addr = htonl(INADDR_ANY);
    endereco.sin_port        = htons(PORTA_RISCO);
    int tamanho = sizeof(endereco);
    bind(servidor_fd, (struct sockaddr *)&endereco, tamanho);
    listen(servidor_fd, 10);

    printf("[RISCO] aguardando na porta %d...\n", PORTA_RISCO);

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
