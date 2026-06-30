// Grupo E — Yan Oehling, Raiden Igarashi, Enzo Custodio - INE5645 2026.1

// ==============================================================================
// === BIBLIOTECAS UTILIZADAS                                                 ===
// ==============================================================================
#include <stdio.h>      // Funções básicas de E/S (printf)
#include <stdlib.h>     // Alocação de memória (malloc, free)
#include <string.h>     // Manipulação de strings (strncpy, memset)
#include <unistd.h>     // Funções do SO (usleep, read, write)
#include <sys/socket.h> // Interface de Sockets TCP
#include <netinet/in.h> // Estruturas de rede IPv4
#include <arpa/inet.h>  // Conversão de endereços IP
#include <pthread.h>    // Threads para requisições paralelas (Splitter)
#include "config.h"     // Definições de estruturas e constantes globais

// ==============================================================================
// === ESTRUTURAS AUXILIARES                                                  ===
// ==============================================================================
// Como o Splitter quebra a ordem grande em requisições pequenas, usamos esta 
// struct auxiliar para mandar e receber a resposta de apenas UM ativo.
// Isso facilita o trabalho das threads que farão as requisições paralelas.
typedef struct {
    MensagemCotacao requisicao; // O que vamos enviar
    MensagemCotacao resposta;   // O que recebemos de volta
    int sucesso;                // Flag para sabermos se deu certo (1) ou erro (0)
} ArgSplitter;

// ==============================================================================
// === LÓGICA DE NEGÓCIO: COTAÇÃO INDIVIDUAL (Thread Auxiliar)                ===
// ==============================================================================
// Esta thread atua como "cliente" do serviço de Cotação real.
// O Splitter vai criar duas destas (uma para cada moeda).
void *cotar(void *arg) {
    ArgSplitter *dados = (ArgSplitter *)arg;
    dados->sucesso = 0; // Por padrão, assume que deu erro até provar o contrário.

    // 1. Cria socket e tenta conectar no serviço de Cotação
    int file_descriptor = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in endereco;
    endereco.sin_family = AF_INET;
    endereco.sin_addr.s_addr = inet_addr(IP_SERVIDOR);
    endereco.sin_port = htons(PORTA_COTACAO);
    int tamanho_endereco = sizeof(endereco);

    // 2. Define o Timeout.
    // Se a Cotação demorar mais que o TIMEOUT_SISTEMA_MS, o socket levanta erro.
    struct timeval timeout;
    timeout.tv_sec = TIMEOUT_SISTEMA_MS / 1000;
    timeout.tv_usec = (TIMEOUT_SISTEMA_MS % 1000) * 1000;
    setsockopt(file_descriptor, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

    if (connect(file_descriptor, (struct sockaddr *)&endereco, tamanho_endereco) == -1) {
        // Se a Cotação estiver fora do ar, desliga e retorna erro
        close(file_descriptor);
        return NULL;
    }

    // 3. Envia o pacote de requisição
    dados->resposta = dados->requisicao; 
    write(file_descriptor, &dados->resposta, sizeof(MensagemCotacao));
    
    // 4. Aguarda e recebe o pacote de resposta
    int bytes_lidos = read(file_descriptor, &dados->resposta, sizeof(MensagemCotacao));
    
    // Se não veio quebrado e o status foi OK, marcamos sucesso!
    if (bytes_lidos == (int)sizeof(MensagemCotacao) && dados->resposta.status == STATUS_OK) {
        dados->sucesso = 1;
    }

    close(file_descriptor);
    return NULL;
}

// ==============================================================================
// === LÓGICA DE NEGÓCIO: SPLITTER-AGGREGATOR                                 ===
// ==============================================================================
// O Orquestrador se conecta aqui pedindo a cotação de DOIS ativos.
// Esta função "Racha" (Split) o pedido em 2, dispara pra cotação, e depois
// "Junta" (Aggregate) as duas respostas para devolver pro Orquestrador.
void *atender_cliente(void *arg) {
    // Pega o ID da conexão do Orquestrador e libera a memória
    int socket_cliente = *((int *)arg);
    free(arg);

    OrdemCompra ordem;
    // Recebe a ordem COMPLETA (as 2 moedas)
    int bytes_lidos = read(socket_cliente, &ordem, sizeof(OrdemCompra));
    if (bytes_lidos <= 0) {
        close(socket_cliente);
        return NULL;
    }

    // --- PADRÃO RETRY COM BACKOFF EXPONENCIAL ---
    // Cotação é o serviço mais falho do sistema. Se der erro de primeira, 
    // nós não desistimos! Tentamos de novo até COTACAO_MAX_TENTATIVAS.
    int tentativa;
    for (tentativa = 1; tentativa <= COTACAO_MAX_TENTATIVAS; tentativa++) {
        pthread_t t1, t2; // Threads que farão as consultas
        ArgSplitter arg1, arg2; // Structs para enviar/receber os dados

        // === FASE 1: SPLITTER (Divisor) ===
        // Criamos o pacote da moeda 1 (isolado)
        memset(&arg1.requisicao, 0, sizeof(MensagemCotacao));
        arg1.requisicao.id_correlacao = ordem.id_ordem; // Ajuda a rastrear nos logs
        strncpy(arg1.requisicao.ativo, ordem.ativo1, sizeof(arg1.requisicao.ativo) - 1);

        // Criamos o pacote da moeda 2 (isolado)
        memset(&arg2.requisicao, 0, sizeof(MensagemCotacao));
        arg2.requisicao.id_correlacao = ordem.id_ordem;
        strncpy(arg2.requisicao.ativo, ordem.ativo2, sizeof(arg2.requisicao.ativo) - 1);

        if (tentativa == 1) {
            printf("ORDEM #%d — splitter: enviando %s e %s em paralelo\n",
                   ordem.id_ordem, ordem.ativo1, ordem.ativo2);
        }

        // Dispara as consultas ao mesmo tempo (Fan-Out)
        pthread_create(&t1, NULL, cotar, &arg1);
        pthread_create(&t2, NULL, cotar, &arg2);

        // === FASE 2: AGGREGATOR (Agregador - Wait-for-All) ===
        // O join funciona como uma barreira: nós travamos a execução aqui até
        // as DUAS threads (as duas moedas) voltarem com seus resultados.
        pthread_join(t1, NULL);
        pthread_join(t2, NULL);

        // Se AS DUAS cotações voltaram com sucesso, podemos agregar!
        if (arg1.sucesso && arg2.sucesso) {
            printf("ORDEM #%d — aggregator: ambas cotacoes recebidas\n", ordem.id_ordem);
            
            // Juntamos os pedaços separados de volta na Ordem original
            ordem.preco1 = arg1.resposta.preco;
            ordem.preco2 = arg2.resposta.preco;
            
            // Qual é o TTL válido para a compra toda? O MENOR entre os dois!
            if (arg1.resposta.ttl_ms < arg2.resposta.ttl_ms)
                ordem.ttl_ms = arg1.resposta.ttl_ms;
            else
                ordem.ttl_ms = arg2.resposta.ttl_ms;
                
            // O Timestamp de cotação deve ser da moeda 1 (como referência)
            ordem.timestamp_cotacao = arg1.resposta.timestamp;
            ordem.status = STATUS_OK;
            
            // Tudo deu certo. Devolve pro Orquestrador.
            write(socket_cliente, &ordem, sizeof(OrdemCompra));
            close(socket_cliente);
            return NULL;
        }

        // === FASE 3: FALLBACK E BACKOFF ===
        // Se caiu aqui, é porque uma das cotações (ou ambas) falhou.
        if (tentativa < COTACAO_MAX_TENTATIVAS) {
            // Em vez de floodar a rede instantaneamente, esperamos um tempo antes 
            // de tentar de novo. O tempo dobra a cada erro (Backoff Exponencial).
            // 200ms -> 400ms -> 800ms...
            int backoff = COTACAO_BACKOFF_BASE_MS * (1 << (tentativa - 1)); // Deslocamento de bit para potência de 2
            printf("ORDEM #%d — aggregator falhou (timeout). Tentativa %d/%d. Retrying em %dms (backoff exponencial)...\n",
                   ordem.id_ordem, tentativa, COTACAO_MAX_TENTATIVAS, backoff);
                   
            // Pausa a execução pelo tempo calculado antes do próximo laço 'for'
            usleep(backoff * 1000); 
        }
    }

    // Se o 'for' acabar, esgotamos todas as tentativas.
    printf("ORDEM #%d — aggregator falhou definitivamente apos %d tentativas\n",
           ordem.id_ordem, COTACAO_MAX_TENTATIVAS);
           
    // Marca como falha e devolve o lixo para o Orquestrador tratar
    ordem.status = STATUS_FALHA;
    write(socket_cliente, &ordem, sizeof(OrdemCompra));
    close(socket_cliente);
    return NULL;
}

// ==============================================================================
// === MAIN (Início do Servidor)                                              ===
// ==============================================================================
// O Splitter-Aggregator funciona como um serviço independente no meio do caminho 
// (Middleware). Ele recebe da Operação (Orquestrador) e conversa com a Cotação.
int main() {
    srand(time(NULL));

    // 1. Cria socket TCP e configura reuso da porta
    int socket_servidor = socket(AF_INET, SOCK_STREAM, 0);
    int opcao_reuso = 1;
    setsockopt(socket_servidor, SOL_SOCKET, SO_REUSEADDR, &opcao_reuso, sizeof(opcao_reuso));

    // 2. Prepara o endereço para escutar na PORTA_SPLITTER_AGGREGATOR (8001)
    struct sockaddr_in endereco;
    endereco.sin_family = AF_INET;
    endereco.sin_addr.s_addr = htonl(INADDR_ANY);
    endereco.sin_port = htons(PORTA_SPLITTER_AGGREGATOR);
    
    // 3. Associa a porta (bind) e inicia modo escuta (listen)
    int tamanho = sizeof(endereco);
    bind(socket_servidor, (struct sockaddr *)&endereco, tamanho);
    listen(socket_servidor, 10);

    printf("Splitter-Aggregator aguardando na porta %d...\n", PORTA_SPLITTER_AGGREGATOR);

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

        // 5. Atende o cliente em uma nova Thread
        pthread_t thread;
        pthread_create(&thread, NULL, atender_cliente, ponteiro_socket);
        
        // Pthread_detach garante que a memória da thread seja varrida automaticamente ao acabar
        pthread_detach(thread);
    }

    return 0;
}
