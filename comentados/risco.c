// Grupo E — Yan Oehling, Raiden Igarashi, Enzo Custodio - INE5645 2026.1

// Bibliotecas padrao para I/O, alocacao de memoria, tempo e Pthreads
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <time.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <pthread.h>
#include "config.h"


// === ATENDER CLIENTE ===
// Thread responsavel por analisar o risco de uma ordem e devolver a decisao.
void *atender_cliente(void *arg) {
    int socket_cliente = *((int *)arg);
    free(arg); // Libera memoria alocada na main para evitar Memory Leak

    OrdemCompra ordem;
    // Aguarda a struct chegar pelo socket (bloqueante)
    int bytes_lidos = read(socket_cliente, &ordem, sizeof(OrdemCompra));
    if (bytes_lidos > 0) {
        // Simula tempo de processamento da analise de risco
        usleep((RISCO_LATENCIA_MIN_MS + rand() % (RISCO_LATENCIA_MAX_MS - RISCO_LATENCIA_MIN_MS)) * 1000);

        // Simula falha baseada na taxa de sucesso (ex: instabilidade de rede)
        if (rand() % 100 >= RISCO_TAXA_SUCESSO) {
            ordem.status = STATUS_FALHA;
            ordem.risco_aprovado = 0;
            printf("ORDEM #%d — risco FALHOU (erro no servico)\n", ordem.id_ordem);
            write(socket_cliente, &ordem, sizeof(OrdemCompra));
            close(socket_cliente);
            return NULL;
        }

        // Gera score aleatorio de 0 a 100 (Content Enricher: enriquece score_risco)
        ordem.score_risco = rand() % 101;
        // Operador ternario: aprovado se score atingir o minimo configurado
        ordem.risco_aprovado = (ordem.score_risco >= RISCO_SCORE_MINIMO) ? 1 : 0;
        // Status reflete a decisao de risco
        ordem.status = ordem.risco_aprovado ? STATUS_OK : STATUS_FALHA;

        printf("ORDEM #%d — risco score=%d — %s\n",
               ordem.id_ordem, ordem.score_risco,
               ordem.risco_aprovado ? "APROVADA" : "REPROVADA");

        // Devolve a struct enriquecida ao orquestrador
        write(socket_cliente, &ordem, sizeof(OrdemCompra));
    }
    close(socket_cliente);
    return NULL;
}

// === MAIN ===
// Servidor stateless de analise de risco. Cada conexao e uma thread independente.
int main() {
    srand(time(NULL));

    // Cria socket TCP e configura para reusar a porta sem esperar o TIME_WAIT do SO
    int socket_servidor = socket(AF_INET, SOCK_STREAM, 0);
    int opcao_reuso = 1;
    // setsockopt() é uma função POSIX usada para configurar opções internas de um socket.
    // Aqui, a opção SO_REUSEADDR avisa o Sistema Operacional para liberar a porta TCP
    // imediatamente após fecharmos o servidor, evitando o erro "Address already in use"
    // caso a gente precise reiniciar o processo rapidamente.
    setsockopt(socket_servidor, SOL_SOCKET, SO_REUSEADDR, &opcao_reuso, sizeof(opcao_reuso));

    struct sockaddr_in endereco;
    endereco.sin_family = AF_INET;
    endereco.sin_addr.s_addr = htonl(INADDR_ANY);
    endereco.sin_port = htons(PORTA_RISCO);
    int tamanho = sizeof(endereco);
    bind(socket_servidor, (struct sockaddr *)&endereco, tamanho);
    listen(socket_servidor, 10);

    printf("Risco aguardando na porta %d... (sucesso: %d%%)\n", PORTA_RISCO, RISCO_TAXA_SUCESSO);

    while (1) {
        struct sockaddr_in endereco_cliente;
        socklen_t tamanho_endereco = sizeof(endereco_cliente);
        // Bloqueia ate receber conexao do orquestrador
        int socket_cliente = accept(socket_servidor, (struct sockaddr *)&endereco_cliente, &tamanho_endereco);
        if (socket_cliente < 0) continue;

        // Aloca file_descriptor em heap para evitar Race Condition entre threads
        int *ponteiro_socket = malloc(sizeof(int));
        *ponteiro_socket = socket_cliente;

        pthread_t thread;
        pthread_create(&thread, NULL, atender_cliente, ponteiro_socket);
        // Detach: a thread libera seus proprios recursos ao terminar
        pthread_detach(thread);
    }

    close(socket_servidor);
    return 0;
}
