// Grupo E — Yan Oehling, Raiden Igarashi, Enzo Custodio - INE5645 2026.1

// Header files convencionais do C
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <time.h>
// Header files necessarios para utilizacao do protocolo TCP/IP nos Sockets POSIX
#include <sys/socket.h>
#include <netinet/in.h>
#include <pthread.h>

// Chama o cabeçalho compartilhado entre todos os processos 
#include "protocolo.h"

// === CONFIGURACOES (ajustaveis) ===
#define LATENCIA_MIN_US  800000 // latencia minima: 0.8s
#define LATENCIA_MAX_US  1500000 // latencia maxima: 1.5s

// Variavel Global compartilhada entre todas as Threads!
// Cuidado, operacoes nessa variavel precisam ser protegidas.
int proximo_recibo = 1000;
// Usamos esse 'Mutex' (Trava Mutua) para impedir que duas operacoes 
// simultaneas peguem o MESMO NUMERO de recibo.
pthread_mutex_t mutex_recibo;

// === ATENDER CLIENTE ===
// Funcao designada a finalizar a compra das moedas passadas
void *atender_cliente(void *arg) {
    int cliente_fd = *((int *)arg);
    free(arg);
    
    Order ordem;

    // Fica aguardando para ler o que o orquestrador mandou
    int n = read(cliente_fd, &ordem, sizeof(Order));
    if (n > 0) {
        // Mostra o que chegou pra gente
        printf("[COMPRAS] #%d — compra: %s @ %.2f\n", ordem.order_id, ordem.ativo1, ordem.preco1);

        // Atraso intencional - fingindo interacao com um mercado internacional
        usleep(LATENCIA_MIN_US + rand() % (LATENCIA_MAX_US - LATENCIA_MIN_US));

        // Como `proximo_recibo` eh global, trancamos a regiao critica (Mutex Lock)
        pthread_mutex_lock(&mutex_recibo);
        
        // Essa unica thread eh dona exclusiva dessa linha de codigo enquanto trancado.
        // Assim, nenhuma concorrencia causara recibos duplicados!
        ordem.id_recibo1 = proximo_recibo++;
        
        // Destranca para que a proxima thread na fila possa pegar um recibo
        pthread_mutex_unlock(&mutex_recibo);

        // Funcao nativa para tirar uma "foto" exata da hora do Sistema (Timestamp).
        // Assim registramos oficialmente quando a compra foi de fato processada
        clock_gettime(CLOCK_REALTIME, &ordem.ts_compra);

        ordem.status = STATUS_OK;
        printf("[COMPRAS] #%d — SUCESSO (recibo #%d)\n", ordem.order_id, ordem.id_recibo1);

        // Despachamos as alteracoes de volta pro hub que as solicitou
        write(cliente_fd, &ordem, sizeof(Order));
    }

    // Rotina encerrada
    close(cliente_fd);
    return NULL;
}

// === MAIN ===
// Rotina Servidora do sistema de compras
int main() {
    srand(time(NULL));
    
    // Precisamos iniciar a trava Mutex do nosso S.O antes de usar
    pthread_mutex_init(&mutex_recibo, NULL);

    int servidor_fd = socket(AF_INET, SOCK_STREAM, 0);
    
    // Configura o socket para liberar a porta assim que o executavel for encerrado
    int opt = 1;
    setsockopt(servidor_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    // Padroes classicos da linguagem para formatar enderecos de Internet
    struct sockaddr_in endereco;
    endereco.sin_family = AF_INET;
    endereco.sin_addr.s_addr = htonl(INADDR_ANY);
    endereco.sin_port = htons(PORTA_COMPRAS);
    int tamanho = sizeof(endereco);
    
    // O "bind" amarra de fato o nosso fd a esse IP local e porta configurados
    bind(servidor_fd, (struct sockaddr *)&endereco, tamanho);
    listen(servidor_fd, 10);

    printf("[COMPRAS] aguardando na porta %d...\n", PORTA_COMPRAS);

    // Repeticao padrao de Servidor (Daemon)
    while (1) {
        struct sockaddr_in end_cliente;
        socklen_t tam = sizeof(end_cliente);
        
        // Cada 'accept' cria uma comunicacao exclusiva, nos liberando para aceitar outros
        int cliente_fd = accept(servidor_fd, (struct sockaddr *)&end_cliente, &tam);
        if (cliente_fd < 0) continue;

        int *fd_ptr = malloc(sizeof(int));
        *fd_ptr = cliente_fd;
        
        // Cria uma thread paralela pra cuidar exclusivamente dessa compra (Desempenho)
        pthread_t thread;
        pthread_create(&thread, NULL, atender_cliente, fd_ptr);
        
        // O Detach elimina problemas de lixo deixados em segundo plano pelo S.O
        pthread_detach(thread);
    }

    // Remove o uso do mutex do sistema operacional
    pthread_mutex_destroy(&mutex_recibo);
    close(servidor_fd);
    return 0;
}
