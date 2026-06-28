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

// === CONFIGURACOES (ajustaveis) ===

// Contador global de recibos. Protegido por mutex pois threads acessam em paralelo.
int proximo_recibo = 1000;
pthread_mutex_t mutex_recibo;

// === ATENDER CLIENTE ===
// Thread que processa uma requisicao de compra de um ativo.
void *atender_cliente(void *arg) {
    int socket_cliente = *((int *)arg);
    free(arg); // Libera memoria para nao acumular Memory Leak

    OrdemCompra ordem;
    // Le a struct que o orquestrador enviou com os dados da compra
    int bytes_lidos = read(socket_cliente, &ordem, sizeof(OrdemCompra));
    if (bytes_lidos > 0) {
        printf("ORDEM #%d — compra recebida: %s @ %.2f\n", ordem.id_ordem, ordem.ativo1, ordem.preco1);

        // Simula o tempo de processamento da corretora ou mercado
        usleep((COMPRAS_LATENCIA_MIN_MS + rand() % (COMPRAS_LATENCIA_MAX_MS - COMPRAS_LATENCIA_MIN_MS)) * 1000);

        // Simula falha de execucao baseada na taxa de sucesso
        if (rand() % 100 >= COMPRAS_TAXA_SUCESSO) {
            ordem.status = STATUS_FALHA;
            printf("ORDEM #%d — compra FALHOU em %s\n", ordem.id_ordem, ordem.ativo1);
            write(socket_cliente, &ordem, sizeof(OrdemCompra));
            close(socket_cliente);
            return NULL;
        }

        // Regiao critica: duas threads nao podem pegar o mesmo numero de recibo
        pthread_mutex_lock(&mutex_recibo);

        // Verifica o TTL diretamente na corretora, antes de efetivar a compra
        struct timespec agora;
        clock_gettime(CLOCK_REALTIME, &agora);
        long tempo_decorrido = (agora.tv_sec - ordem.timestamp_cotacao.tv_sec) * 1000L +
                               (agora.tv_nsec - ordem.timestamp_cotacao.tv_nsec) / 1000000L;

        if (tempo_decorrido >= ordem.ttl_ms) {
            pthread_mutex_unlock(&mutex_recibo);
            ordem.status = STATUS_TTL_EXPIRADO;
            printf("ORDEM #%d — compra RECUSADA (TTL expirado na corretora: %ldms >= %dms)\n", 
                   ordem.id_ordem, tempo_decorrido, ordem.ttl_ms);
            write(socket_cliente, &ordem, sizeof(OrdemCompra));
            close(socket_cliente);
            return NULL;
        }

        ordem.id_recibo1 = proximo_recibo++;
        pthread_mutex_unlock(&mutex_recibo);

        // Registra o timestamp real da execucao (Content Enricher: enriquece timestamp_compra)
        clock_gettime(CLOCK_REALTIME, &ordem.timestamp_compra);
        ordem.status = STATUS_OK;
        printf("ORDEM #%d — compra OK (recibo #%d)\n", ordem.id_ordem, ordem.id_recibo1);

        // Devolve a ordem enriquecida com o recibo para o orquestrador
        write(socket_cliente, &ordem, sizeof(OrdemCompra));
    }

    close(socket_cliente);
    return NULL;
}

// === MAIN ===
// Servidor de execucao de compras. Stateless, atende multiplos clientes em paralelo.
int main() {
    srand(time(NULL));
    // Inicializamos o mutex antes de qualquer thread tentar usa-lo
    pthread_mutex_init(&mutex_recibo, NULL);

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
    endereco.sin_port = htons(PORTA_COMPRAS);
    int tamanho = sizeof(endereco);
    bind(socket_servidor, (struct sockaddr *)&endereco, tamanho);
    listen(socket_servidor, 10);

    printf("Compras aguardando na porta %d... (sucesso: %d%%)\n", PORTA_COMPRAS, COMPRAS_TAXA_SUCESSO);

    while (1) {
        struct sockaddr_in endereco_cliente;
        socklen_t tamanho_endereco = sizeof(endereco_cliente);
        // accept() bloqueia ate o orquestrador iniciar uma compra
        int socket_cliente = accept(socket_servidor, (struct sockaddr *)&endereco_cliente, &tamanho_endereco);
        if (socket_cliente < 0) continue;

        // Passamos o file_descriptor em memoria alocada para a thread — evita Race Condition
        int *ponteiro_socket = malloc(sizeof(int));
        *ponteiro_socket = socket_cliente;

        pthread_t thread;
        pthread_create(&thread, NULL, atender_cliente, ponteiro_socket);
        // pthread_detach: thread se auto-libera quando termina, sem precisar de join
        pthread_detach(thread);
    }

    pthread_mutex_destroy(&mutex_recibo);
    close(socket_servidor);
    return 0;
}
