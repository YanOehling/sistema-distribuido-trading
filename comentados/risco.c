// Grupo E — Yan Oehling, Raiden Igarashi, Enzo Custodio - INE5645 2026.1

// ==============================================================================
// === BIBLIOTECAS UTILIZADAS                                                 ===
// ==============================================================================
#include <stdio.h>      // Funções básicas de E/S (printf)
#include <stdlib.h>     // Alocação de memória e geração de números aleatórios
#include <unistd.h>     // Funções do sistema operacional (usleep, read, write)
#include <time.h>       // Manipulação de tempo
#include <sys/socket.h> // Interface de Sockets
#include <netinet/in.h> // Estruturas de rede IPv4
#include <pthread.h>    // Threads para atender vários clientes simultaneamente
#include "config.h"     // Nossa configuração e definição de estruturas


// ==============================================================================
// === LÓGICA DE NEGÓCIO: ANÁLISE DE RISCO                                    ===
// ==============================================================================
// Esta Thread recebe a ordem completa, sorteia uma "nota" (score) para ela e
// decide se o sistema tem permissão para comprá-la ou não.
void *atender_cliente(void *arg) {
    // Pega o ID da conexão (socket) e libera a memória alocada na main
    int socket_cliente = *((int *)arg);
    free(arg); // Evita Memory Leak (vazamento de memória)

    // Variável para guardar o pacote de dados que vai chegar pela rede
    OrdemCompra ordem;
    
    // Fica travado lendo da rede até a ordem chegar do Orquestrador
    int bytes_lidos = read(socket_cliente, &ordem, sizeof(OrdemCompra));
    
    if (bytes_lidos > 0) { // Recebeu com sucesso
        
        // --- 1. Simula Latência (Demora do Processamento) ---
        // Análise de risco costuma ser demorada. Sorteamos um tempo de pausa
        // entre MIN e MAX (configurado em config.h).
        usleep((RISCO_LATENCIA_MIN_MS + rand() % (RISCO_LATENCIA_MAX_MS - RISCO_LATENCIA_MIN_MS)) * 1000);

        // --- 2. Simula Falha no Serviço (Caos) ---
        // Igual na cotação: se cair nos % de falha, nós devolvemos o pacote com erro
        if (rand() % 100 >= RISCO_TAXA_SUCESSO) {
            ordem.status = STATUS_FALHA;
            ordem.risco_aprovado = 0;
            printf("ORDEM #%d — risco FALHOU (erro no servico)\n", ordem.id_ordem);
            
            write(socket_cliente, &ordem, sizeof(OrdemCompra));
            close(socket_cliente);
            return NULL;
        }

        // --- 3. Geração do Score (Padrão Content Enricher) ---
        // Sorteamos um Score aleatório de 0 a 100.
        // O "Content Enricher" preenche campos que estavam vazios (-1) na ordem.
        ordem.score_risco = rand() % 101;
        
        // Operador ternário: Se o score for maior ou igual ao mínimo exigido, 
        // aprovado (1), senão reprovado (0).
        ordem.risco_aprovado = (ordem.score_risco >= RISCO_SCORE_MINIMO) ? 1 : 0;
        
        // Atualiza o status geral da ordem para refletir essa decisão
        ordem.status = ordem.risco_aprovado ? STATUS_OK : STATUS_FALHA;

        printf("ORDEM #%d — risco score=%d — %s\n",
               ordem.id_ordem, ordem.score_risco,
               ordem.risco_aprovado ? "APROVADA" : "REPROVADA");

        // --- 4. Devolve a ordem para o Orquestrador ---
        write(socket_cliente, &ordem, sizeof(OrdemCompra));
    }
    
    close(socket_cliente); // Encerra o atendimento
    return NULL;
}

// ==============================================================================
// === MAIN (Início do Servidor)                                              ===
// ==============================================================================
// Servidor stateless (sem estado) de análise de risco. Cada conexão é atendida 
// por uma thread independente, e ele não guarda informações sobre ordens passadas.
int main() {
    srand(time(NULL)); // Semente para sorteios

    // 1. Cria socket TCP e configura
    int socket_servidor = socket(AF_INET, SOCK_STREAM, 0);
    int opcao_reuso = 1;
    // setsockopt() é uma função POSIX usada para configurar opções internas de um socket.
    // Aqui, a opção SO_REUSEADDR avisa o Sistema Operacional para liberar a porta TCP
    // imediatamente após fecharmos o servidor, evitando o erro "Address already in use"
    // caso a gente precise reiniciar o processo rapidamente para outro teste.
    setsockopt(socket_servidor, SOL_SOCKET, SO_REUSEADDR, &opcao_reuso, sizeof(opcao_reuso));

    // 2. Associa o socket à PORTA_RISCO (8003)
    struct sockaddr_in endereco;
    endereco.sin_family = AF_INET;
    endereco.sin_addr.s_addr = htonl(INADDR_ANY);
    endereco.sin_port = htons(PORTA_RISCO);
    int tamanho = sizeof(endereco);
    bind(socket_servidor, (struct sockaddr *)&endereco, tamanho);
    
    // 3. Permite até 10 conexões na fila de espera simultaneamente
    listen(socket_servidor, 10);

    printf("Risco aguardando na porta %d... (sucesso: %d%%)\n", PORTA_RISCO, RISCO_TAXA_SUCESSO);

    // 4. Loop Infinito recebendo conexões
    while (1) {
        struct sockaddr_in endereco_cliente;
        socklen_t tamanho_endereco = sizeof(endereco_cliente);
        
        // Bloqueia até o Orquestrador se conectar
        int socket_cliente = accept(socket_servidor, (struct sockaddr *)&endereco_cliente, &tamanho_endereco);
        if (socket_cliente < 0) continue;

        // Aloca espaço no Heap (memória dinâmica) para passar o ID do socket para a thread.
        // Isso evita "Race Condition" (onde uma thread nova lê a variável da thread velha).
        int *ponteiro_socket = malloc(sizeof(int));
        *ponteiro_socket = socket_cliente;

        // 5. Despacha o atendimento para uma thread em background
        pthread_t thread;
        pthread_create(&thread, NULL, atender_cliente, ponteiro_socket);
        
        // Detach: Avisa ao SO que não vamos dar "join" nesta thread, 
        // permitindo que ela libere a memória sozinha quando acabar.
        pthread_detach(thread);
    }

    close(socket_servidor);
    return 0;
}
