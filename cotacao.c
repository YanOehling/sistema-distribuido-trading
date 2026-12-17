// Grupo E — Yan Oehling, Raiden Igarashi, Enzo Custodio - INE5645 2026.1

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <pthread.h>
#include "config.h"

// === TABELA DE PREÇOS (BASE) ===
typedef struct { char nome[16]; double base; } Ativo;
Ativo tabela_precos[] = {
    { "ETH/USDT", 1300.0 },
    { "USDT/ETH", 0.000769 },
    { "ETH/BRL", 6500.0 },
    { "BRL/ETH", 0.000153 },
    { "BTC/USDT", 42000.0 },
    { "USDT/BTC", 0.000023 },
    { "BTC/BRL", 210000.0 },
    { "BRL/BTC", 0.000004 },
    { "USD/BRL", 5.0 },
    { "BRL/USD", 0.2 },
    { "USD/USDT", 1.0 },
    { "USDT/USD", 1.0 }
};
int total_ativos = sizeof(tabela_precos) / sizeof(tabela_precos[0]);

// === ATENDER CLIENTE (THREAD) ===
void *atender_cliente(void *arg) {
    int socket_cliente = *((int *)arg);
    free(arg);

    MensagemCotacao msg;
    // Le a mensagem contendo o ativo requisitado
    int bytes_lidos = read(socket_cliente, &msg, sizeof(MensagemCotacao));
    
    if (bytes_lidos > 0) {
        // Simula o tempo de latencia do servico
        usleep((COTACAO_LATENCIA_MIN_MS + rand() % (COTACAO_LATENCIA_MAX_MS - COTACAO_LATENCIA_MIN_MS)) * 1000);

        // Simula chance de falha do servico
        if (rand() % 100 >= COTACAO_TAXA_SUCESSO) {
            msg.status = STATUS_FALHA;
            printf("ORDEM #%d — cotacao FALHOU em %s\n", msg.id_correlacao, msg.ativo);
            write(socket_cliente, &msg, sizeof(MensagemCotacao));
            close(socket_cliente);
            return NULL;
        }

        // Busca o preco base do ativo e aplica pequena variacao aleatoria
        msg.preco = 0.0;
        for (int i = 0; i < total_ativos; i++) {
            if (strcmp(tabela_precos[i].nome, msg.ativo) == 0) {
                double variacao = tabela_precos[i].base * 0.01;
                if (rand() % 2 == 0) variacao = -variacao;
                
                msg.preco = tabela_precos[i].base + variacao;
                break;
            }
        }

        // Define o tempo de validade do preco cotado e gera o timestamp
        msg.ttl_ms = COTACAO_TTL_MIN_MS + rand() % (COTACAO_TTL_MAX_MS - COTACAO_TTL_MIN_MS);
        clock_gettime(CLOCK_REALTIME, &msg.timestamp);
        msg.status = STATUS_OK;

        printf("ORDEM #%d — cotacao %s = %.2f (TTL: %dms)\n",
               msg.id_correlacao, msg.ativo, msg.preco, msg.ttl_ms);

        // Envia o pacote enriquecido de volta para o Splitter-Aggregator
        write(socket_cliente, &msg, sizeof(MensagemCotacao));
    }
    close(socket_cliente);
    return NULL;
}

// === MAIN (SERVIDOR DE SOCKETS) ===
int main() {
    srand(time(NULL));

    int socket_servidor = socket(AF_INET, SOCK_STREAM, 0);
    // Configura porta para reuso imediato apos reiniciar
    int opcao_reuso = 1;
    setsockopt(socket_servidor, SOL_SOCKET, SO_REUSEADDR, &opcao_reuso, sizeof(opcao_reuso));

    struct sockaddr_in endereco;
    endereco.sin_family = AF_INET;
    endereco.sin_addr.s_addr = htonl(INADDR_ANY);
    endereco.sin_port = htons(PORTA_COTACAO);
    int tamanho = sizeof(endereco);
    
    // Associa o socket a porta e comeca a ouvir conexoes
    bind(socket_servidor, (struct sockaddr *)&endereco, tamanho);
    listen(socket_servidor, 10);

    printf("Servico de Cotacao aguardando conexoes na porta %d...\n", PORTA_COTACAO);

    // Loop principal do servidor para aceitar conexoes de entrada
    while (1) {
        struct sockaddr_in endereco_cliente;
        socklen_t tamanho_endereco = sizeof(endereco_cliente);
        int socket_cliente = accept(socket_servidor, (struct sockaddr *)&endereco_cliente, &tamanho_endereco);
        if (socket_cliente < 0) continue;

        int *ponteiro_socket = malloc(sizeof(int));
        *ponteiro_socket = socket_cliente;

        // Despacha conexao para uma thread trabalhadora dedicada
        pthread_t thread;
        pthread_create(&thread, NULL, atender_cliente, ponteiro_socket);
        pthread_detach(thread);
    }

    return 0;
}
