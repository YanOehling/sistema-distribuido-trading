// cotacao.c — servico de cotacao (porta 8001)
// Padrao: Content Enricher — preenche preco, ttl e timestamp na Order
// Grupo E — Yan, Raiden, Enzo Custodio — INE5645 UFSC 2026/1

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/wait.h>
#include <signal.h>
#include "protocolo.h"

// === CONFIGURACOES (ajustaveis) ===
#define LATENCIA_MIN_US   20000   // latencia minima: 20ms
#define LATENCIA_MAX_US   80000   // latencia maxima: 80ms
#define TTL_MIN_MS        250     // TTL minimo gerado: 250ms
#define TTL_MAX_MS        600     // TTL maximo gerado: 600ms

// banco de dados simulado em memoria
typedef struct { char nome[16]; double base; double variacao; } Ativo;
Ativo tabela_precos[] = {
    { "ETH/USDT", 1300.0, 150.0 },
    { "USD/BRL",     5.0,   0.5 },
    { "BTC/USDT", 42000.0, 2000.0 },
    { "BNB/USDT",  310.0,  30.0 },
};
int total_ativos = sizeof(tabela_precos) / sizeof(tabela_precos[0]);

// limpar_zumbis: evita processos filhos zumbis ao usar fork()
// (nao esta nos exemplos — necessario quando usamos fork para concorrencia)
void limpar_zumbis(int sig) { (void)sig; while (waitpid(-1, NULL, WNOHANG) > 0); }

// busca o preco de um ativo na tabela com variacao aleatoria
double buscar_preco(char *nome) {
    int i;
    for (i = 0; i < total_ativos; i++) {
        if (strcmp(tabela_precos[i].nome, nome) == 0) {
            double v = ((double)rand() / RAND_MAX) * tabela_precos[i].variacao;
            if (rand() % 2) v = -v;
            return tabela_precos[i].base + v;
        }
    }
    return 0.0;
}

// atende um cliente — Content Enricher: preenche preco1, ttl e timestamp
void atender_cliente(int cliente_fd) {
    Order ordem;
    read(cliente_fd, &ordem, sizeof(Order));

    printf("[COTACAO] #%d recebida — ativo: %s\n", ordem.order_id, ordem.ativo1);

    // simula latencia de processamento
    usleep(LATENCIA_MIN_US + rand() % (LATENCIA_MAX_US - LATENCIA_MIN_US));

    // Content Enricher: preenche campos de cotacao
    ordem.preco1 = buscar_preco(ordem.ativo1);
    ordem.ttl_ms = TTL_MIN_MS + rand() % (TTL_MAX_MS - TTL_MIN_MS);
    clock_gettime(CLOCK_REALTIME, &ordem.ts_cotacao);
    ordem.status = STATUS_OK;

    printf("[COTACAO] #%d — %s = %.2f | TTL = %dms\n",
           ordem.order_id, ordem.ativo1, ordem.preco1, ordem.ttl_ms);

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
    endereco.sin_port        = htons(PORTA_COTACAO);
    int tamanho = sizeof(endereco);
    bind(servidor_fd, (struct sockaddr *)&endereco, tamanho);
    listen(servidor_fd, 10);

    printf("[COTACAO] aguardando na porta %d...\n", PORTA_COTACAO);

    // loop principal — fork() para atender conexoes do Scatter em paralelo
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
