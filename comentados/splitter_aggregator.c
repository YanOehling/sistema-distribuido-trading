// Grupo E — Yan Oehling, Raiden Igarashi, Enzo Custodio - INE5645 2026.1

// Bibliotecas padrao do C e do sistema POSIX para rede, threads e tempo
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <pthread.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/time.h>
#include "config.h"

// === STRUCT INTERNA DO SPLITTER ===
// Cada thread do Splitter carrega sua propria copia de requisicao e resposta.
// Assim, as threads nao compartilham dados sensiveis — sem necessidade de mutex aqui.
typedef struct {
    OrdemCompra requisicao; // Pedido enviado ao servico de cotacao
    OrdemCompra resposta;   // Resposta recebida do servico de cotacao
    int sucesso;            // 1 se a cotacao foi obtida com sucesso, 0 se falhou
} ArgSplitter;

// === THREAD SPLITTER ===
// Cada instancia dessa thread e responsavel por cotar UM ativo junto ao servico de cotacao.
// O nome do ativo a cotar ja vem dentro de 'requisicao.ativo1'.
void *cotar(void *arg) {
    ArgSplitter *dados = (ArgSplitter *)arg;
    dados->sucesso = 0; // Assume falha por padrao ate receber confirmacao

    // Cria socket TCP para conectar ao servico de Cotacao
    int file_descriptor = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in endereco;
    endereco.sin_family = AF_INET;
    endereco.sin_addr.s_addr = inet_addr(IP_SERVIDOR);
    endereco.sin_port = htons(PORTA_COTACAO);
    int tamanho_endereco = sizeof(endereco);

    // Configura timeout de leitura para nao bloquear indefinidamente
    // Se a cotacao nao responder em TIMEOUT_SISTEMA_MS, o read() retornara erro
    struct timeval timeout;
    timeout.tv_sec = TIMEOUT_SISTEMA_MS / 1000;
    timeout.tv_usec = (TIMEOUT_SISTEMA_MS % 1000) * 1000;
    setsockopt(file_descriptor, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

    if (connect(file_descriptor, (struct sockaddr *)&endereco, tamanho_endereco) == -1) {
        close(file_descriptor);
        return NULL;
    }

    // Envia o pedido de cotacao e aguarda a resposta enriquecida
    dados->resposta = dados->requisicao;
    write(file_descriptor, &dados->resposta, sizeof(OrdemCompra));
    int bytes_lidos = read(file_descriptor, &dados->resposta, sizeof(OrdemCompra));

    // So marca sucesso se leu todos os bytes E o servico nao reportou falha
    if (bytes_lidos == (int)sizeof(OrdemCompra) && dados->resposta.status == STATUS_OK) {
        dados->sucesso = 1;
    }

    close(file_descriptor);
    return NULL;
}

// === ATENDER CLIENTE (SPLITTER/AGGREGATOR) ===
// Esta funcao e executada em uma thread separada para cada conexao da operacao.
// Ela implementa o papel de Aggregator: aguarda as respostas das threads do Splitter
// e devolve uma unica mensagem consolidada para o orquestrador (operacao.c).
void *atender_cliente(void *arg) {
    int socket_cliente = *((int *)arg);
    free(arg);

    // Recebe a OrdemCompra vinda da operacao (apenas com ativo1 e ativo2 preenchidos)
    OrdemCompra ordem;
    int bytes_lidos = read(socket_cliente, &ordem, sizeof(OrdemCompra));
    if (bytes_lidos <= 0) {
        close(socket_cliente);
        return NULL;
    }

    int tentativa;
    // --- PADRAO RETRY COM BACKOFF EXPONENCIAL ---
    // Se uma cotacao falhar por instabilidade de rede, o Aggregator tenta novamente
    // antes de informar falha definitiva ao orquestrador.
    for (tentativa = 1; tentativa <= COTACAO_MAX_TENTATIVAS; tentativa++) {
        pthread_t t1, t2;
        ArgSplitter arg1, arg2;

        // Thread 1 vai cotar o ativo1 (ja esta em ordem.ativo1)
        arg1.requisicao = ordem;

        // Thread 2 vai cotar o ativo2 — copiamos ativo2 para ativo1 da requisicao
        // porque o servico de cotacao sempre le o ativo de 'ativo1'
        arg2.requisicao = ordem;
        strncpy(arg2.requisicao.ativo1, ordem.ativo2, sizeof(arg2.requisicao.ativo1) - 1);

        if (tentativa == 1) {
            printf("ORDEM #%d — splitter: cotando %s e %s em paralelo\n",
                   ordem.id_ordem, ordem.ativo1, ordem.ativo2);
        }

        // Disparo simultaneo das duas threads (Splitter / Fan-Out)
        pthread_create(&t1, NULL, cotar, &arg1);
        pthread_create(&t2, NULL, cotar, &arg2);

        // Barreira de sincronizacao: so avancamos quando as DUAS terminarem (Aggregator)
        // pthread_join e o "Wait for All" — garante que nao lemos resultados incompletos
        pthread_join(t1, NULL);
        pthread_join(t2, NULL);

        if (arg1.sucesso && arg2.sucesso) {
            printf("ORDEM #%d — aggregator: ambas cotacoes recebidas\n", ordem.id_ordem);

            // Agrega os dois resultados na struct principal e a devolve a operacao
            ordem.preco1 = arg1.resposta.preco1;
            ordem.preco2 = arg2.resposta.preco1; // ativo2 estava como ativo1 na thread 2

            // TTL da ordem e o menor TTL recebido das duas cotacoes (mais restritivo)
            if (arg1.resposta.ttl_ms < arg2.resposta.ttl_ms)
                ordem.ttl_ms = arg1.resposta.ttl_ms;
            else
                ordem.ttl_ms = arg2.resposta.ttl_ms;

            ordem.timestamp_cotacao = arg1.resposta.timestamp_cotacao;
            ordem.status = STATUS_OK;

            // Devolve a mensagem enriquecida para o orquestrador via socket
            write(socket_cliente, &ordem, sizeof(OrdemCompra));
            close(socket_cliente);
            return NULL;
        }

        // Se uma das cotacoes falhou, aplica Backoff Exponencial antes da proxima tentativa
        if (tentativa < COTACAO_MAX_TENTATIVAS) {
            // Backoff Exponencial: 200ms, 400ms... evita spammar um servico recem caido
            int backoff = COTACAO_BACKOFF_BASE_MS * (1 << (tentativa - 1));
            printf("ORDEM #%d — aggregator falhou (timeout). Tentativa %d/%d. Retrying em %dms (backoff exponencial)...\n",
                   ordem.id_ordem, tentativa, COTACAO_MAX_TENTATIVAS, backoff);
            usleep(backoff * 1000); // Pausa a thread atual pelo tempo de backoff
        }
    }

    // Atingiu o limite de tentativas — informa falha definitiva ao orquestrador
    printf("ORDEM #%d — aggregator falhou definitivamente apos %d tentativas\n",
           ordem.id_ordem, COTACAO_MAX_TENTATIVAS);
    ordem.status = STATUS_FALHA;
    write(socket_cliente, &ordem, sizeof(OrdemCompra));
    close(socket_cliente);
    return NULL;
}

// === MAIN ===
int main() {
    srand(time(NULL));

    // Cria o socket do servidor que ouvirá conexões da operacao.c
    int socket_servidor = socket(AF_INET, SOCK_STREAM, 0);
    int opcao_reuso = 1;
    setsockopt(socket_servidor, SOL_SOCKET, SO_REUSEADDR, &opcao_reuso, sizeof(opcao_reuso));

    struct sockaddr_in endereco;
    endereco.sin_family = AF_INET;
    endereco.sin_addr.s_addr = htonl(INADDR_ANY); // Aceita conexoes de qualquer interface
    endereco.sin_port = htons(PORTA_SPLITTER_AGGREGATOR);
    int tamanho = sizeof(endereco);
    bind(socket_servidor, (struct sockaddr *)&endereco, tamanho);
    listen(socket_servidor, 10);

    printf("Splitter-Aggregator aguardando na porta %d...\n", PORTA_SPLITTER_AGGREGATOR);

    while (1) {
        struct sockaddr_in endereco_cliente;
        socklen_t tamanho_endereco = sizeof(endereco_cliente);
        // Aceita uma nova conexao da operacao e dispara uma thread para atende-la
        int socket_cliente = accept(socket_servidor, (struct sockaddr *)&endereco_cliente, &tamanho_endereco);
        if (socket_cliente < 0) continue;

        int *ponteiro_socket = malloc(sizeof(int));
        *ponteiro_socket = socket_cliente;

        // Thread por conexao — garante que multiplos ordens sejam atendidas em paralelo
        pthread_t thread;
        pthread_create(&thread, NULL, atender_cliente, ponteiro_socket);
        pthread_detach(thread); // Detach: limpa automaticamente sem necessidade de join
    }

    return 0;
}
