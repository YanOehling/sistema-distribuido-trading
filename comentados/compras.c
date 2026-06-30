// Grupo E — Yan Oehling, Raiden Igarashi, Enzo Custodio - INE5645 2026.1

// ==============================================================================
// === BIBLIOTECAS UTILIZADAS                                                 ===
// ==============================================================================
#include <stdio.h>      // Funções básicas de E/S (printf)
#include <stdlib.h>     // Alocação de memória e geração de números aleatórios
#include <unistd.h>     // Funções do sistema (usleep, read, write)
#include <time.h>       // Manipulação de tempo, essencial para checar o TTL exato da compra
#include <sys/socket.h> // Interface de Sockets TCP
#include <netinet/in.h> // Estruturas de rede IPv4
#include <pthread.h>    // Threads para processar múltiplas ordens de compra em paralelo
#include "config.h"     // Definições de estruturas e constantes globais

// ==============================================================================
// === VARIÁVEIS GLOBAIS DA CORRETORA                                         ===
// ==============================================================================

// Simulamos que a corretora emite um número de recibo sequencial a cada compra.
// Como várias threads (compras diferentes) vão tentar pegar o "próximo número"
// ao mesmo tempo, precisamos protegê-lo com um Mutex para evitar que duas 
// pessoas fiquem com o mesmo número de recibo.
int proximo_recibo = 1;
pthread_mutex_t mutex_recibo;

// ==============================================================================
// === LÓGICA DE NEGÓCIO: EFETUAR COMPRA                                      ===
// ==============================================================================
// Esta Thread processa o pedido de compra de UM ativo por vez.
void *atender_cliente(void *arg) {
    // Pega o ID da conexão e libera a memória
    int socket_cliente = *((int *)arg);
    free(arg); 

    OrdemCompra ordem;
    // Aguarda o pacote chegar do Orquestrador
    int bytes_lidos = read(socket_cliente, &ordem, sizeof(OrdemCompra));
    
    if (bytes_lidos > 0) {
        printf("ORDEM #%d — compra recebida: %s @ %.2f\n", ordem.id_ordem, ordem.ativo1, ordem.preco1);

        // --- 1. Simula Latência (Demora do Mercado) ---
        // Comprar ações/cripto no mercado real tem um "delay". 
        // Simulamos isso parando a thread por um tempo aleatório.
        usleep((COMPRAS_LATENCIA_MIN_MS + rand() % (COMPRAS_LATENCIA_MAX_MS - COMPRAS_LATENCIA_MIN_MS)) * 1000);

        // --- 2. Simula Falha de Mercado (Falta de liquidez, erro no provedor, etc) ---
        if (rand() % 100 >= COMPRAS_TAXA_SUCESSO) {
            ordem.status = STATUS_FALHA; // Marca a ordem como falha
            printf("ORDEM #%d — compra FALHOU em %s\n", ordem.id_ordem, ordem.ativo1);
            
            // Devolve pro orquestrador dizendo que deu erro e encerra
            write(socket_cliente, &ordem, sizeof(OrdemCompra));
            close(socket_cliente);
            return NULL;
        }

        // --- 3. Efetiva a Compra (Região Crítica e Verificação de TTL) ---
        // A partir deste ponto, vamos verificar o tempo e gerar o recibo.
        // Ninguém mais mexe na variável "proximo_recibo" até destrancarmos (unlock).
        pthread_mutex_lock(&mutex_recibo);

        // A CORRETORA verifica a validade do preço (TTL) no momento final da execução.
        // Pegamos a hora atual.
        struct timespec agora;
        clock_gettime(CLOCK_REALTIME, &agora);
        
        // Calculamos quantos milissegundos se passaram desde que a cotação foi criada.
        long tempo_decorrido = (agora.tv_sec - ordem.timestamp_cotacao.tv_sec) * 1000L +
                               (agora.tv_nsec - ordem.timestamp_cotacao.tv_nsec) / 1000000L;

        // Se o tempo decorrido for maior ou igual à validade da cotação...
        if (tempo_decorrido >= ordem.ttl_ms) {
            // Destranca o Mutex antes de sair, senão a próxima thread fica travada para sempre!
            pthread_mutex_unlock(&mutex_recibo);
            
            // Rejeita a compra por Preço Expirado
            ordem.status = STATUS_TTL_EXPIRADO;
            printf("ORDEM #%d — compra RECUSADA (TTL expirado na corretora: %ldms >= %dms)\n", 
                   ordem.id_ordem, tempo_decorrido, ordem.ttl_ms);
                   
            // Devolve informando a recusa
            write(socket_cliente, &ordem, sizeof(OrdemCompra));
            close(socket_cliente);
            return NULL;
        }

        // Tudo certo! O TTL ainda é válido. 
        // Pegamos o número atual do recibo e já somamos 1 (++) para o próximo cliente.
        ordem.id_recibo1 = proximo_recibo++;
        
        // Libera o cadeado para o próximo cliente poder pegar seu recibo.
        pthread_mutex_unlock(&mutex_recibo);

        // --- 4. Finalização (Enriquecimento de Mensagem) ---
        // Gravamos a hora exata em que a compra foi confirmada no mercado.
        clock_gettime(CLOCK_REALTIME, &ordem.timestamp_compra);
        ordem.status = STATUS_OK; // Sucesso total
        
        printf("ORDEM #%d — compra OK (recibo #%d)\n", ordem.id_ordem, ordem.id_recibo1);

        // Manda de volta para o Orquestrador
        write(socket_cliente, &ordem, sizeof(OrdemCompra));
    }

    // Fecha a ligação
    close(socket_cliente);
    return NULL;
}

// ==============================================================================
// === MAIN (Início do Servidor)                                              ===
// ==============================================================================
// O servidor de Compras, assim como Cotação e Risco, é Stateless (não guarda
// estado entre as requisições) e atende de forma 100% paralela (Threads).
int main() {
    srand(time(NULL));
    
    // Inicializamos o Mutex do recibo antes de qualquer cliente poder conectar
    pthread_mutex_init(&mutex_recibo, NULL);

    // 1. Cria socket TCP e configura reuso da porta (para não prender a porta ao fechar)
    int socket_servidor = socket(AF_INET, SOCK_STREAM, 0);
    int opcao_reuso = 1;
    setsockopt(socket_servidor, SOL_SOCKET, SO_REUSEADDR, &opcao_reuso, sizeof(opcao_reuso));

    // 2. Prepara o endereço para escutar na PORTA_COMPRAS (8004)
    struct sockaddr_in endereco;
    endereco.sin_family = AF_INET;
    endereco.sin_addr.s_addr = htonl(INADDR_ANY);
    endereco.sin_port = htons(PORTA_COMPRAS);
    int tamanho = sizeof(endereco);
    
    // 3. Associa a porta (bind) e inicia modo escuta (listen) para até 10 simultâneos
    bind(socket_servidor, (struct sockaddr *)&endereco, tamanho);
    listen(socket_servidor, 10);

    printf("Compras aguardando na porta %d... (sucesso: %d%%)\n", PORTA_COMPRAS, COMPRAS_TAXA_SUCESSO);

    // 4. Loop Infinito
    while (1) {
        struct sockaddr_in endereco_cliente;
        socklen_t tamanho_endereco = sizeof(endereco_cliente);
        
        // Fica parado esperando o telefone tocar (Orquestrador ligando)
        int socket_cliente = accept(socket_servidor, (struct sockaddr *)&endereco_cliente, &tamanho_endereco);
        if (socket_cliente < 0) continue;

        // Ao atender, passamos o identificador da ligação por memória dinâmica
        int *ponteiro_socket = malloc(sizeof(int));
        *ponteiro_socket = socket_cliente;

        // 5. Atende o cliente em uma nova Thread, e volta a esperar o próximo telefone tocar
        pthread_t thread;
        pthread_create(&thread, NULL, atender_cliente, ponteiro_socket);
        
        // Pthread_detach garante que a memória da thread seja varrida automaticamente ao acabar
        pthread_detach(thread);
    }

    // Destrói o Mutex se o programa algum dia sair do laço
    pthread_mutex_destroy(&mutex_recibo);
    close(socket_servidor);
    return 0;
}
