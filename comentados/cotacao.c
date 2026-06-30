// Grupo E — Yan Oehling, Raiden Igarashi, Enzo Custodio - INE5645 2026.1

// ==============================================================================
// === BIBLIOTECAS UTILIZADAS                                                 ===
// ==============================================================================
#include <stdio.h>      // Funções básicas de E/S (printf)
#include <stdlib.h>     // Alocação de memória e geração de números aleatórios
#include <string.h>     // Manipulação de strings
#include <unistd.h>     // Funções do sistema operacional (usleep para pausar a thread)
#include <time.h>       // Manipulação de tempo (necessário para pegar o timestamp real)
#include <sys/socket.h> // Interface de Sockets
#include <netinet/in.h> // Estruturas de rede IPv4
#include <pthread.h>    // Threads para atender vários clientes simultaneamente
#include "config.h"     // Nossa configuração e definição de estruturas

// ==============================================================================
// === BANCO DE DADOS EM MEMÓRIA (Tabela de Preços)                           ===
// ==============================================================================
// Como não temos um banco de dados real, simulamos os valores base das moedas
// aqui. Eles sofrerão uma leve variação (volatilidade) a cada consulta.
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
// Calcula quantos elementos a tabela tem para usarmos no loop de busca
int total_ativos = sizeof(tabela_precos) / sizeof(tabela_precos[0]);

// ==============================================================================
// === LÓGICA DE NEGÓCIO: ATENDER CLIENTE                                     ===
// ==============================================================================
// Esta função é chamada por uma nova Thread sempre que o Splitter-Aggregator
// pede a cotação de uma moeda. Como é um sistema distribuído, o Splitter-Aggregator
// é um "cliente" para este serviço de Cotação.
void *atender_cliente(void *arg) {
    // Pega o ID da conexão (socket) e libera a memória alocada na main
    int socket_cliente = *((int *)arg);
    free(arg);

    // Variável para guardar o pacote de dados que vai chegar pela rede.
    // Perceba que recebemos APENAS a estrutura "MensagemCotacao" (1 moeda), 
    // e não a "OrdemCompra" inteira (2 moedas). O padrão Splitter já cuidou de dividir isso!
    MensagemCotacao msg;
    
    // Fica travado lendo da rede até os dados chegarem
    int bytes_lidos = read(socket_cliente, &msg, sizeof(MensagemCotacao));
    
    if (bytes_lidos > 0) { // Se recebeu dados corretamente
        
        // --- 1. Simula Latência (Demora da Rede/Processamento) ---
        // Sorteia um tempo de pausa entre MIN e MAX (configurado em config.h).
        // usleep espera o tempo em microssegundos (por isso multiplicamos por 1000)
        usleep((COTACAO_LATENCIA_MIN_MS + rand() % (COTACAO_LATENCIA_MAX_MS - COTACAO_LATENCIA_MIN_MS)) * 1000);

        // --- 2. Simula Falha no Serviço (Caos) ---
        // Se a taxa de sucesso é 80%, sorteamos um número de 0 a 99. 
        // Se cair de 80 a 99 (20%), nós "falhamos" a operação de propósito.
        if (rand() % 100 >= COTACAO_TAXA_SUCESSO) {
            msg.status = STATUS_FALHA; // Marca falha no pacote
            printf("ORDEM #%d — cotacao FALHOU em %s\n", msg.id_correlacao, msg.ativo);
            
            // Devolve o pacote com erro e fecha a ligação
            write(socket_cliente, &msg, sizeof(MensagemCotacao));
            close(socket_cliente);
            return NULL;
        }

        // --- 3. Busca o Preço do Ativo ---
        msg.preco = 0.0;
        for (int i = 0; i < total_ativos; i++) {
            // Compara as strings (strcmp retorna 0 se forem idênticas)
            if (strcmp(tabela_precos[i].nome, msg.ativo) == 0) {
                // Achou o ativo! Calcula uma variação de 1% (para cima ou para baixo)
                double variacao = tabela_precos[i].base * 0.01;
                if (rand() % 2 == 0) variacao = -variacao; // Sorteia se sobe ou desce
                
                // Preenche o campo de preço (Enriquecimento da mensagem)
                msg.preco = tabela_precos[i].base + variacao;
                break;
            }
        }

        // --- 4. Geração do TTL e Timestamp ---
        // TTL (Time To Live): Sorteia a validade desse preço cotado (ex: 3 a 5 segundos)
        msg.ttl_ms = COTACAO_TTL_MIN_MS + rand() % (COTACAO_TTL_MAX_MS - COTACAO_TTL_MIN_MS);
        
        // Marca o momento exato em que esse preço foi gerado.
        clock_gettime(CLOCK_REALTIME, &msg.timestamp);
        
        // Tudo certo!
        msg.status = STATUS_OK;

        printf("ORDEM #%d — cotacao %s = %.2f (TTL: %dms)\n",
               msg.id_correlacao, msg.ativo, msg.preco, msg.ttl_ms);

        // --- 5. Devolve o pacote para quem pediu ---
        write(socket_cliente, &msg, sizeof(MensagemCotacao));
    }
    
    // Encerra a conexão
    close(socket_cliente);
    return NULL; // Fim da thread
}

// ==============================================================================
// === MAIN (Início do Servidor)                                              ===
// ==============================================================================
int main() {
    srand(time(NULL)); // Inicializa semente aleatória

    // 1. Cria um socket (telefone) do tipo TCP IPv4
    int socket_servidor = socket(AF_INET, SOCK_STREAM, 0);
    
    // Configura o socket para liberar a porta imediatamente se o programa fechar (SO_REUSEADDR)
    int opcao_reuso = 1;
    setsockopt(socket_servidor, SOL_SOCKET, SO_REUSEADDR, &opcao_reuso, sizeof(opcao_reuso));

    // 2. Prepara os dados de onde este servidor vai funcionar (Porta 8002)
    struct sockaddr_in endereco;
    endereco.sin_family = AF_INET;
    endereco.sin_addr.s_addr = htonl(INADDR_ANY); // Aceita conexões de qualquer IP na rede
    endereco.sin_port = htons(PORTA_COTACAO);
    
    // 3. Associa (bind) o socket físico à porta escolhida
    int tamanho = sizeof(endereco);
    bind(socket_servidor, (struct sockaddr *)&endereco, tamanho);
    
    // 4. Diz ao Sistema Operacional: "Estou pronto para ouvir chamadas. Posso enfileirar até 10 ao mesmo tempo".
    listen(socket_servidor, 10);

    printf("Servico de Cotacao aguardando conexoes na porta %d...\n", PORTA_COTACAO);

    // 5. Loop Infinito (Serviço sempre rodando)
    while (1) {
        struct sockaddr_in endereco_cliente;
        socklen_t tamanho_endereco = sizeof(endereco_cliente);
        
        // accept() bloqueia (pausa) o código aqui até alguém tentar conectar.
        // Quando alguém conecta, ele cria um NOVO socket (socket_cliente) só para conversar com ele.
        int socket_cliente = accept(socket_servidor, (struct sockaddr *)&endereco_cliente, &tamanho_endereco);
        if (socket_cliente < 0) continue; // Se der erro na conexão, ignora e espera o próximo

        // Como vamos mandar esse socket para uma nova thread rodar em paralelo, alocamos memória para ele.
        int *ponteiro_socket = malloc(sizeof(int));
        *ponteiro_socket = socket_cliente;

        // 6. Cria a thread paralela. Assim a Main volta rápido para o accept() para ouvir novos clientes!
        pthread_t thread;
        pthread_create(&thread, NULL, atender_cliente, ponteiro_socket);
        
        // Detach avisa ao sistema: "Essa thread vai morrer sozinha, não vou usar join nela depois".
        // Isso limpa os recursos de memória automaticamente ao terminar.
        pthread_detach(thread);
    }

    return 0; // Na prática, como é um loop infinito, nunca chegará aqui a menos que fechem o programa forçadamente.
}
