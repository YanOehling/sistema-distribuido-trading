// compras.c — servico de execucao de compras (porta 8003)
//
// PADROES:
//   1. Content Enricher (EIP): adiciona id_recibo e ts_compra à Order.
//      Ref: https://www.enterpriseintegrationpatterns.com/patterns/messaging/DataEnricher.html
//   2. Suporte ao Retry Pattern: retorna STATUS_BUSY com CHANCE_BUSY% de probabilidade.
//      Ref: https://learn.microsoft.com/en-us/azure/architecture/patterns/retry
//
// POR QUE STATUS_BUSY EM VEZ DE FECHAR O SOCKET?
//   O Retry Pattern pressupõe que a falha é TRANSITORIA — o servico esta
//   momentaneamente sobrecarregado, mas voltará a funcionar em breve.
//   Se fechássemos o socket, o orquestrador teria que reconectar (pagar
//   o custo do TCP handshake novamente). Mantendo o socket ABERTO,
//   o orquestrador apenas reenvia a mesma struct pelo mesmo fd.
//   Isso modela fielmente o cenario de "service temporarily unavailable"
//   encontrado em sistemas de pagamento e corretoras reais.
//
// PROTOCOLO ESPECIAL DESTA CONEXAO:
//   1. Orquestrador conecta (1 connect TCP).
//   2. Envia Order. Servico processa.
//   3. Se BUSY: servico envia STATUS_BUSY e fica em read() esperando retry.
//      Orquestrador faz usleep(), depois reenvia no mesmo fd.
//   4. Se OK: servico envia STATUS_OK com recibo. Ambos fecham o socket.
//   5. Se orquestrador desiste (apos MAX_TENTATIVAS): fecha o fd.
//      Servico recebe n<=0 em read() e sai do loop.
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

// === CONFIGURACOES (ajustaveis) ===
#define LATENCIA_MIN_US   30000   // latencia minima: 30ms
#define LATENCIA_MAX_US   120000  // latencia maxima: 120ms
// CHANCE_BUSY: probabilidade de retornar falha transitória.
// 30 em 100 tentativas retornam BUSY. O orquestrador deve retentar.
// Para testar sem falhas, setar para 0. Para estresse, setar para 80+.
#define CHANCE_BUSY       30      // % de chance de retornar STATUS_BUSY

// proximo_recibo: gerador simples de IDs de recibo.
// Em um sistema real, seria um UUID ou numero do sistema de pagamento.
// Nota: como usamos fork(), cada processo filho herda uma copia deste valor,
// então recibos de processos diferentes podem colidir. Isso é aceitável
// neste prototipo acadêmico — em producao usaríamos um gerador centralizado.
int proximo_recibo = 1000;

void limpar_zumbis(int sig) { (void)sig; while (waitpid(-1, NULL, WNOHANG) > 0); }

// atender_cliente: gerencia uma conexao de compra, incluindo retries.
// O while(1) mantem o socket aberto enquanto o orquestrador retentar.
void atender_cliente(int cliente_fd) {
    Order ordem;

    // Loop de retry do lado do SERVIDOR:
    // Fica recebendo re-envios do orquestrador enquanto retornar BUSY.
    while (1) {
        // read() aguarda a Order do orquestrador (bloqueante).
        // Retorna n<=0 se o orquestrador fechou a conexao (desistiu).
        int n = read(cliente_fd, &ordem, sizeof(Order));
        if (n <= 0) break; // cliente fechou conexao (desistiu do retry)

        printf("[COMPRAS] #%d — tentativa compra: %s @ %.2f\n",
               ordem.order_id, ordem.ativo1, ordem.preco1);

        // Simula latencia de processamento (clearing, liquidação, etc.)
        usleep(LATENCIA_MIN_US + rand() % (LATENCIA_MAX_US - LATENCIA_MIN_US));

        // === RETRY PATTERN: simula falha transitória ===
        // rand() % 100 gera [0, 99]. Se < CHANCE_BUSY, retorna BUSY.
        // O socket NÃO é fechado — o orquestrador pode reenviar.
        if ((rand() % 100) < CHANCE_BUSY) {
            ordem.status = STATUS_BUSY;
            printf("[COMPRAS] #%d — STATUS_BUSY\n", ordem.order_id);
            write(cliente_fd, &ordem, sizeof(Order));
            continue; // mantem conexao, aguarda retry
        }

        // === CONTENT ENRICHER: preenche dados da compra bem-sucedida ===
        // id_recibo1: o orquestrador lê este campo e armazena no campo correto
        // da Order principal (id_recibo1 ou id_recibo2, dependendo do ativo).
        ordem.id_recibo1 = proximo_recibo++;
        // clock_gettime captura o timestamp real da execucao da compra.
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
    // XOR com getpid() para sementes diferentes quando múltiplos filhos
    // sao criados no mesmo segundo (evita sequências rand() idênticas).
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

        // fork() para processar compras em paralelo:
        // cada ordem do batch pode estar comprando ao mesmo tempo.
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
