// Grupo E — Yan Oehling, Raiden Igarashi, Enzo Custodio - INE5645 2026.1

// Bibliotecas padrao em C e para uso da rede (Sockets)
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <time.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <pthread.h> // Habilita o uso de Multi-threading
#include "protocolo.h"

// === CONFIGURACOES (ajustaveis) ===
// Tempo de processamento do risco simulado
#define LATENCIA_MIN_US  800000 // latencia minima: 0.8s
#define LATENCIA_MAX_US  1500000 // latencia maxima: 1.5s
#define SCORE_MINIMO  40 // Se a analise bater uma pontuacao >= 40, a compra eh liberada

// === ATENDER CLIENTE ===
// Rotina executada separadamente (em paralelo) por cada thread criada
void *atender_cliente(void *arg) {
    // Transformamos o ponteiro generico que veio do pthread_create em int real
    int cliente_fd = *((int *)arg);
    free(arg); // Desalocamos para nao deixar "lixo" acumulado na memoria
    
    Order ordem;
    // O risco simplesmente le os dados que o orquestrador mandou
    int n = read(cliente_fd, &ordem, sizeof(Order));
    if (n > 0) {
        // Dorme por alguns milissegundos para emular analise pesada ou gargalo de rede
        usleep(LATENCIA_MIN_US + rand() % (LATENCIA_MAX_US - LATENCIA_MIN_US));

        // Logica simplificada de Analise de Risco
        ordem.score_risco = rand() % 101; // Sorteia entre 0 e 100
        
        // Operador ternario: se score_risco for maior ou igual a 40, 
        // aprovado vira 1 (True), senao vira 0 (False)
        ordem.risco_aprovado = (ordem.score_risco >= SCORE_MINIMO) ? 1 : 0;
        
        // Se aprovado, devolve STATUS_OK, senao STATUS_FALHA
        ordem.status = ordem.risco_aprovado ? STATUS_OK : STATUS_FALHA;

        // Imprime log no console desse micro-servico (spoke)
        printf("[RISCO] #%d — score=%d — %s\n",
               ordem.order_id, ordem.score_risco,
               ordem.risco_aprovado ? "APROVADA" : "REPROVADA");

        // Escreve as decisoes de risco de volta pela rede
        write(cliente_fd, &ordem, sizeof(Order));
    }
    
    // Desliga a conexao do Socket no final para poupar recursos
    close(cliente_fd);
    return NULL;
}

// === MAIN ===
// Rotina principal do Sistema de Risco Distribuido
int main() {
    srand(time(NULL));

    // Prepara o servidor para escutar requisicoes do tipo TCP (SOCK_STREAM)
    int servidor_fd = socket(AF_INET, SOCK_STREAM, 0);
    
    // Evita o erro irritante de porta ocupada se reiniciarmos o programa
    int opt = 1;
    setsockopt(servidor_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    // Determina que vamos escutar pela internet inteira ou local na Porta 8002 (Risco)
    struct sockaddr_in endereco;
    endereco.sin_family = AF_INET;
    endereco.sin_addr.s_addr = htonl(INADDR_ANY);
    endereco.sin_port = htons(PORTA_RISCO);
    int tamanho = sizeof(endereco);
    
    // Aplica as configuracoes de binding
    bind(servidor_fd, (struct sockaddr *)&endereco, tamanho);
    listen(servidor_fd, 10);

    printf("[RISCO] aguardando na porta %d...\n", PORTA_RISCO);

    // Servidor opera em laco continuo
    while (1) {
        struct sockaddr_in end_cliente;
        socklen_t tam = sizeof(end_cliente);
        
        // Permanece pausado ate algum outro processo tentar conectar com a porta 8002
        int cliente_fd = accept(servidor_fd, (struct sockaddr *)&end_cliente, &tam);
        if (cliente_fd < 0) continue; // Tratamento basico caso o accept quebre

        // Passamos o cliente_fd adiante por memoria alocada (evita Data Race)
        int *fd_ptr = malloc(sizeof(int));
        *fd_ptr = cliente_fd;
        
        // Criacao da Thread de Servico (Concorrente)
        pthread_t thread;
        pthread_create(&thread, NULL, atender_cliente, fd_ptr);
        
        // Como o Risco eh assincrono e independente, ele "se desprende" (detach)
        // do sistema principal para morrer em paz depois que devolver a resposta
        pthread_detach(thread);
    }

    close(servidor_fd);
    return 0;
}
