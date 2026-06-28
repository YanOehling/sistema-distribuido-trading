// Grupo E — Yan Oehling, Raiden Igarashi, Enzo Custodio - INE5645 2026.1

// Bibliotecas padrao da linguagem C para entrada/saida, alocacao e strings
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Bibliotecas POSIX para tempo e delays
#include <unistd.h>
#include <time.h>

// Bibliotecas para threads e sockets TCP/IP
#include <sys/socket.h>
#include <netinet/in.h>
#include <pthread.h>

#include "config.h"

// === CONFIGURACOES (ajustaveis) ===
// A porta fica aqui pois apenas este processo precisa conhece-la

// Banco de dados interno dos ativos. Cada ativo tem nome, preco base e variacao maxima.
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
// Calculamos o numero de ativos automaticamente com sizeof para nao manter um contador manual
int total_ativos = sizeof(tabela_precos) / sizeof(tabela_precos[0]);

// === ATENDER CLIENTE ===
// Cada pedido de cotacao e atendido por uma Thread propria, em paralelo.
// O padrao void *arg e void * retorno e exigencia da API pthread_create.
void *atender_cliente(void *arg) {
    int socket_cliente = *((int *)arg);
    free(arg); // Libera o bloco alocado na main — evita Memory Leak

    OrdemCompra ordem;
    // Bloqueia aqui ate o orquestrador enviar a struct pela rede
    int bytes_lidos = read(socket_cliente, &ordem, sizeof(OrdemCompra));
    if (bytes_lidos > 0) {
        // Simula latencia de rede ou processamento pesado
        usleep((COTACAO_LATENCIA_MIN_MS + rand() % (COTACAO_LATENCIA_MAX_MS - COTACAO_LATENCIA_MIN_MS)) * 1000);

        // Se rand() % 100 for maior ou igual a taxa de sucesso, o servico falha (simulando instabilidade).
        if (rand() % 100 >= COTACAO_TAXA_SUCESSO) {
            ordem.status = STATUS_FALHA;
            printf("ORDEM #%d — cotacao FALHOU em %s\n", ordem.id_ordem, ordem.ativo1);
            write(socket_cliente, &ordem, sizeof(OrdemCompra));
            close(socket_cliente);
            return NULL;
        }

        // Percorre a tabela de precos buscando o ativo pelo nome (Content Enricher)
        ordem.preco1 = 0.0;
        for (int i = 0; i < total_ativos; i++) {
            if (strcmp(tabela_precos[i].nome, ordem.ativo1) == 0) {
                // Fator fixo de variacao de 1% (didatico) para simular o sobe/desce
                double variacao = tabela_precos[i].base * 0.01;
                if (rand() % 2 == 0) variacao = -variacao;
                
                ordem.preco1 = tabela_precos[i].base + variacao;
                break;
            }
        }

        // Sorteia o tempo de vida (TTL) do preco e registra o timestamp
        ordem.ttl_ms = COTACAO_TTL_MIN_MS + rand() % (COTACAO_TTL_MAX_MS - COTACAO_TTL_MIN_MS);
        clock_gettime(CLOCK_REALTIME, &ordem.timestamp_cotacao);
        ordem.status = STATUS_OK;

        printf("ORDEM #%d — cotacao %s = %.2f (TTL: %dms)\n",
               ordem.id_ordem, ordem.ativo1, ordem.preco1, ordem.ttl_ms);

        // Devolve a struct enriquecida para o orquestrador
        write(socket_cliente, &ordem, sizeof(OrdemCompra));
    }
    close(socket_cliente);
    return NULL;
}

// === MAIN ===
// Servidor de cotacoes. Loop infinito, cada conexao vira uma thread independente.
int main() {
    srand(time(NULL));

    // AF_INET = IPv4, SOCK_STREAM = TCP (confiavel, orientado a conexao)
    int socket_servidor = socket(AF_INET, SOCK_STREAM, 0);
    int opcao_reuso = 1;
    // setsockopt() é uma função POSIX usada para configurar opções internas de um socket.
    // Aqui, a opção SO_REUSEADDR avisa o Sistema Operacional para liberar a porta TCP
    // imediatamente após fecharmos o servidor, evitando o erro "Address already in use"
    // caso a gente precise reiniciar o processo rapidamente.
    setsockopt(socket_servidor, SOL_SOCKET, SO_REUSEADDR, &opcao_reuso, sizeof(opcao_reuso));

    struct sockaddr_in endereco;
    endereco.sin_family = AF_INET;
    endereco.sin_addr.s_addr = htonl(INADDR_ANY); // aceita conexoes de qualquer interface
    endereco.sin_port = htons(PORTA_COTACAO);      // porta em Network Byte OrdemCompra
    int tamanho = sizeof(endereco);
    bind(socket_servidor, (struct sockaddr *)&endereco, tamanho);
    listen(socket_servidor, 10); // fila de ate 10 conexoes pendentes

    printf("Cotacao aguardando na porta %d... (sucesso: %d%%)\n", PORTA_COTACAO, COTACAO_TAXA_SUCESSO);

    while (1) {
        struct sockaddr_in endereco_cliente;
        socklen_t tamanho_endereco = sizeof(endereco_cliente);
        // accept() bloqueia ate alguem conectar. Retorna um file_descriptor exclusivo para esse cliente.
        int socket_cliente = accept(socket_servidor, (struct sockaddr *)&endereco_cliente, &tamanho_endereco);
        if (socket_cliente < 0) continue;

        // Aloca o file_descriptor em heap para evitar Race Condition ao passar para a thread
        int *ponteiro_socket = malloc(sizeof(int));
        *ponteiro_socket = socket_cliente;

        // Cria thread e a desprende (detach) — ela se auto-limpa ao terminar
        pthread_t thread;
        pthread_create(&thread, NULL, atender_cliente, ponteiro_socket);
        pthread_detach(thread);
    }

    close(socket_servidor);
    return 0;
}
