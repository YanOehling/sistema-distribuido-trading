// Grupo E — Yan Oehling, Raiden Igarashi, Enzo Custodio - INE5645 2026.1

// Bibliotecas padrao da linguagem C para entrada/saida e alocacao dinamica
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Bibliotecas do sistema operacional (POSIX) para lidar com tempo e delays (usleep)
#include <unistd.h>
#include <time.h>

// Bibliotecas necessarias para utilizarmos threads (execucao paralela) e
// sockets de rede (comunicacao distribuida via protocolo TCP/IP)
#include <pthread.h>
#include <sys/socket.h>
#include <netinet/in.h>

// Incluimos o nosso cabecalho para termos acesso a estrutura 'Order' e as constantes
#include "protocolo.h"

// === CONFIGURACOES (ajustaveis) ===
#define LATENCIA_MIN_US  800000 // latencia minima: 0.8s
#define LATENCIA_MAX_US  1500000 // latencia maxima: 1.5s
#define TTL_MIN_MS  5000 // ttl minimo da cotacao (Tempo de Vida 5s)
#define TTL_MAX_MS  8000 // ttl maximo da cotacao (8s)

// Estrutura interna para simularmos um banco de dados de precos dos ativos
typedef struct { char nome[16]; double base; double variacao; } Ativo;
Ativo tabela_precos[] = {
    { "ETH/USDT", 1300.0, 150.0 },
    { "USD/BRL", 5.0, 0.5 },
    { "BTC/USDT", 42000.0, 2000.0 },
    { "BNB/USDT", 310.0, 30.0 },
};
// Calculamos automaticamente o numero de elementos no nosso vetor
int total_ativos = sizeof(tabela_precos) / sizeof(tabela_precos[0]);

// === ATENDER CLIENTE ===
// Funcao responsavel por atender CADA pedido que chega pela rede.
// Note que ela retorna 'void *' e recebe 'void *arg' porque eh executada 
// paralelamente como uma Thread independente.
void *atender_cliente(void *arg) {
    // Convertendo o ponteiro generico de volta para int e extraindo o socket
    int cliente_fd = *((int *)arg);
    
    // Liberamos o pequeno bloco de memoria alocado la na main.
    // Isso evita Vazamento de Memoria (Memory Leak).
    free(arg);
    
    Order ordem;
    
    // Fazemos a leitura (read) direto do canal de comunicacao (socket).
    // Aqui o programa "bloqueia" e fica esperando ate que o Orquestrador mande algo.
    int n = read(cliente_fd, &ordem, sizeof(Order));
    if (n > 0) {
        // Simulamos o atraso de processamento tipico de sistemas distribuidos reais
        usleep(LATENCIA_MIN_US + rand() % (LATENCIA_MAX_US - LATENCIA_MIN_US));

        // Esta é a logica aberta de calculo do preco (foi deixada inline como pedido)
        ordem.preco1 = 0.0;
        // Varremos a tabela procurando o ativo desejado
        for (int i = 0; i < total_ativos; i++) {
            // Se o nome recebido via rede combinar perfeitamente (strcmp == 0)
            if (strcmp(tabela_precos[i].nome, ordem.ativo1) == 0) {
                // Sorteamos uma variacao com base na variacao maxima configurada
                double v = ((double)rand() / RAND_MAX) * tabela_precos[i].variacao;
                // Metade das vezes subtrai (preco caiu), metade das vezes soma (preco subiu)
                if (rand() % 2) v = -v;
                // Salvamos o preco calculado final
                ordem.preco1 = tabela_precos[i].base + v;
                break;
            }
        }
        
        // Atribuimos um Tempo Limite de Validade aleatorio (TTL)
        ordem.ttl_ms = TTL_MIN_MS + rand() % (TTL_MAX_MS - TTL_MIN_MS);
        
        // Gravamos a "hora" exata que tiramos essa cotacao (Timestamp)
        clock_gettime(CLOCK_REALTIME, &ordem.ts_cotacao);
        
        // Retornamos tudo indicando sucesso
        ordem.status = STATUS_OK;

        // Imprimimos na tela para debug e apresentacao do painel
        printf("[COTACAO] ordem #%d: %s = %.2f (TTL: %dms)\n",
               ordem.order_id, ordem.ativo1, ordem.preco1, ordem.ttl_ms);

        // Devolvemos a estrutura inteira preenchida pro Orquestrador atraves da rede
        write(cliente_fd, &ordem, sizeof(Order));
    }
    
    // Finalizamos e fechamos a conexao de rede com esse cliente especifico
    close(cliente_fd);
    return NULL;
}

// === MAIN ===
// Ponto de entrada do nosso servico de Cotacao
int main() {
    // Inicializa o gerador de numeros aleatorios com a hora atual do PC
    srand(time(NULL));

    // Passo 1: Cria o Socket (parecido com abrir uma "porta" no SO)
    // AF_INET significa IPv4, SOCK_STREAM significa TCP (confiavel)
    int servidor_fd = socket(AF_INET, SOCK_STREAM, 0);
    
    int opt = 1;
    // setsockopt(SO_REUSEADDR) eh o segredo para nao tomar erro de "Address already in use"
    // quando paramos o programa e tentamos rodar de novo logo em seguida
    setsockopt(servidor_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    // Passo 2: Configuramos os detalhes do nosso "Endereco"
    struct sockaddr_in endereco;
    endereco.sin_family = AF_INET;
    endereco.sin_addr.s_addr = htonl(INADDR_ANY); // Aceita de qualquer interface de rede
    endereco.sin_port = htons(PORTA_COTACAO); // A porta escolhida convertida para a rede (Network Byte Order)
    int tamanho = sizeof(endereco);
    
    // Passo 3: Atrela (Bind) o socket a esse endereco e porta criados
    bind(servidor_fd, (struct sockaddr *)&endereco, tamanho);
    
    // Passo 4: Fica disponivel pra ouvir conexoes (Listen), podendo "enfileirar" ate 10
    listen(servidor_fd, 10);

    printf("[COTACAO] aguardando na porta %d...\n", PORTA_COTACAO);

    // Servidores rodam para sempre, logo usamos loop infinito
    while (1) {
        struct sockaddr_in end_cliente;
        socklen_t tam = sizeof(end_cliente);
        
        // Aceitamos a chamada e recebemos um file descriptor exclusivo pra esse cliente
        int cliente_fd = accept(servidor_fd, (struct sockaddr *)&end_cliente, &tam);
        if (cliente_fd < 0) continue; // Caso de falha na rede, ignora e tenta o proximo

        // Usamos malloc para alocar dinamicamente a memoria do id do socket
        // Isso impede a "Condicao de Corrida", ja que varias threads leriam 
        // a mesma variavel ao mesmo tempo se usassemos o &cliente_fd normal
        int *fd_ptr = malloc(sizeof(int));
        *fd_ptr = cliente_fd;

        // Cria e despacha a Thread para tratar esse pedido e nao travar a main
        pthread_t thread;
        pthread_create(&thread, NULL, atender_cliente, fd_ptr);
        
        // Pthread Detach faz o S.O recolher a thread assim que ela terminar seu trabalho
        // sem precisar de um pthread_join travando a execucao aqui
        pthread_detach(thread);
    }

    // Fechamento padrao (codigo nunca chega aqui, mas eh boa pratica deixar)
    close(servidor_fd);
    return 0;
}
