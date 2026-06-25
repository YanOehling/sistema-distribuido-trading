// Grupo E — Yan Oehling, Raiden Igarashi, Enzo Custodio - INE5645 2026.1

// Principais bibliotecas C para operacao local e remota (Sistemas Distribuidos)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <pthread.h> // Para rodarmos ordens separadas simultaneamente
#include <sys/socket.h> // Posix Sockets
#include <netinet/in.h> // Estruturas de rede
#include <arpa/inet.h> // Conversor de IPs (inet_addr)
#include <sys/time.h> // Medicao ultra-precisa de tempo
#include "protocolo.h"

// === CONFIGURACOES (ajustaveis) ===
// Timeout do Aggregator: Se as cotacoes demorarem mais que 3 segundos, cancelamos tudo
#define TIMEOUT_SCATTER_MS  3000 // 3s

// Trava para evitar que impressoes de log simultaneas na tela quebrem as linhas (embaralhem texto)
pthread_mutex_t mutex_log;

// Trava para controlar quem esta acessando a variavel global de ID e garantir sequencia exata
pthread_mutex_t mutex_id;
int proximo_id = 1;

// Retorna uma conexao FD pronta para enviar dados, se comunicando com o localhost e a porta dada
int conectar(int porta) {
    int fd = socket(AF_INET, SOCK_STREAM, 0); // TCP Socket local
    struct sockaddr_in endereco;
    endereco.sin_family = AF_INET;
    endereco.sin_addr.s_addr = inet_addr("127.0.0.1"); // Envia diretamente para nosso proprio micro
    endereco.sin_port = htons(porta); // A porta vem por argumento
    int tam = sizeof(endereco);
    
    // Tenta conectar. Retorna resultado.
    int resultado = connect(fd, (struct sockaddr *)&endereco, tam);
    if (resultado == -1) {
        perror("[OPERACAO] connect"); // Informa qual erro interno de C aconteceu
        close(fd);
        return -1;
    }
    return fd;
}

// Funcao auxiliar matematica que compara um ponto no tempo (inicio) com o Agora
// e diz exatamente quantos Milissegundos passaram.
long ms_decorridos(struct timeval *inicio) {
    struct timeval agora;
    gettimeofday(&agora, NULL); // Pega o tempo real de agora
    
    // A logica converte os Segundos e os Microsegundos e junta em uma string (tipo cast) unificada
    return (agora.tv_sec - inicio->tv_sec) * 1000L
         + (agora.tv_usec - inicio->tv_usec) / 1000L;
}

// Verifica se os milissegundos passados desde a cotacao sao MAIORES do que
// o tempo de vida (TTL) configurado pela cotacao.
int ttl_valido(Order *ordem, struct timeval *relogio_ttl) {
    long tempo = ms_decorridos(relogio_ttl); // Quantos tempo passou?
    if (tempo >= ordem->ttl_ms) {
        // Se bateu na trava ou estourou, eh invalido e abortamos
        printf("[OPERACAO] #%d — TTL EXPIRADO (%ldms >= %dms)\n",
               ordem->order_id, tempo, ordem->ttl_ms);
        return 0; // Falso
    }
    return 1; // Verdadeiro
}

// Essa estruturazinha auxilia o Splitter-Aggregator
// Usamos ela para empacotar o que mandamos pro SCATTER (ida), 
// para voltar depois as duas cotacoes pro GATHER (volta).
typedef struct {
    Order requisicao; // Ordem enviada (Scatter)
    Order resposta;   // Ordem que voltou preenchida pelo Enricher
    int sucesso;      // Controla se rolou timeout ou quebra de rede
} ArgScatter;

// === THREAD COTAR ===
// Este bloco eh executado DUAS VEZES EM PARALELO (uma pra cada ativo) no padrao Splitter.
void *thread_cotar(void *arg) {
    ArgScatter *dados = (ArgScatter *)arg; // Desempacotamos nossa arg struct
    dados->sucesso = 0; // Assume falha por padrao

    int fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in endereco;
    endereco.sin_family = AF_INET;
    endereco.sin_addr.s_addr = inet_addr("127.0.0.1"); // Vai pra cotacao local
    endereco.sin_port = htons(PORTA_COTACAO); // Usando a porta 8001 padrao
    int tam = sizeof(endereco);

    if (connect(fd, (struct sockaddr *)&endereco, tam) == -1) {
        close(fd);
        return 0; // Aborta e morre
    }

    // Configurando TEMPO LIMITE no Socket pra esperar a Cotacao!
    // Se o servico de cotacao nao responder em TIMEOUT_SCATTER_MS milissegundos, a rede fecha na cara dela!
    struct timeval timeout;
    timeout.tv_sec = TIMEOUT_SCATTER_MS / 1000;
    timeout.tv_usec = (TIMEOUT_SCATTER_MS % 1000) * 1000;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

    dados->resposta = dados->requisicao;
    write(fd, &dados->resposta, sizeof(Order)); // Pede a cotacao 
    
    // Devido as regras do RCVTIMEO ali de cima, esse 'read' destrava magicamente apos 2 segundos se falhar
    int n = read(fd, &dados->resposta, sizeof(Order));
    if (n == (int)sizeof(Order)) {
        // Leu os bytes com sucesso
        dados->sucesso = 1;
    }

    close(fd);
    return 0;
}

// === SCATTER GATHER ===
// Onde a magica acontece! Uma funcao que dispara funcoes simultaneas para economizar tempo.
int scatter_gather(Order *ordem) {
    pthread_t t1, t2; // Duas sub-threads
    ArgScatter arg1, arg2;

    arg1.requisicao = *ordem;

    // A Thread 2 vai se fingir de boba e mandar a mesma struct pra cotacao, MAS trocando o nome da ativo principal
    arg2.requisicao = *ordem;
    strncpy(arg2.requisicao.ativo1, ordem->ativo2, sizeof(arg2.requisicao.ativo1) - 1);

    printf("[OPERACAO] #%d — SCATTER: cotando %s e %s em paralelo\n",
           ordem->order_id, ordem->ativo1, ordem->ativo2);

    // Manda bala! Executa as threads ao MESMO tempo! (SCATTER)
    pthread_create(&t1, NULL, thread_cotar, &arg1);
    pthread_create(&t2, NULL, thread_cotar, &arg2);

    // O Aggregator (Gather) acontece nestas linhas. O join serve como o "Wait-For-All".
    // Ou seja: Espera as duas sub-tarefas acabarem antes de ir pra baixo.
    pthread_join(t1, NULL);
    pthread_join(t2, NULL);

    if (!arg1.sucesso || !arg2.sucesso) {
        // Se uma das cotacoes estourou o tempo ou falhou, nos rejeitamos o orquestrador!
        printf("[OPERACAO] #%d — GATHER falhou (timeout ou erro de rede)\n", ordem->order_id);
        return -1;
    }

    printf("[OPERACAO] #%d — GATHER: ambas cotacoes recebidas\n", ordem->order_id);

    // Faz o Aggregator unificar os valores das duas cotacoes paralelas na nossa 
    // struct Ordem Original que estava esperando...
    ordem->preco1 = arg1.resposta.preco1;
    ordem->preco2 = arg2.resposta.preco1; // Lembre-se, o ativo2 fingiu ser o 1 la encima!
    
    // A TTL de Validade de Preco a ser salva sempre devera ser a menor
    // Se uma moeda tem TTL de 250 e a outra de 600, em 250ms nossa ordem INTEIRA ta expirada.
    if (arg1.resposta.ttl_ms < arg2.resposta.ttl_ms)
        ordem->ttl_ms = arg1.resposta.ttl_ms;
    else
        ordem->ttl_ms = arg2.resposta.ttl_ms;
        
    // Salva a assinatura do momento.
    ordem->ts_cotacao = arg1.resposta.ts_cotacao;
    ordem->status = STATUS_OK;

    return 0; // Feito! Scatter-Gather finalizado.
}

// === COMPRAR ATIVO ===
// Abre a conexao e realiza o envio para compras.c. Logica em metodo proprio para 
// facilitar a leitura em cascata e em caso da falha na 2a Compra (venda simulada).
StatusOp comprar_ativo(Order *ordem, char *nome_ativo, double preco, int *recibo_saida) {
    int fd = conectar(PORTA_COMPRAS);
    if (fd < 0) return STATUS_FALHA; // Erro de socket ou servidor off

    Order requisicao = *ordem;
    // O compras le tudo na posicao "1", entao se formos comprar o ativo2, temos q copiar pro espaco 1 dele.
    strncpy(requisicao.ativo1, nome_ativo, sizeof(requisicao.ativo1) - 1);
    requisicao.preco1 = preco;

    printf("[OPERACAO] #%d — compra %s @ %.2f\n", ordem->order_id, nome_ativo, preco);

    // Envia e recebe a resposta do mercado direto nas variaveis in-line
    write(fd, &requisicao, sizeof(Order));
    int n = read(fd, &requisicao, sizeof(Order));
    if (n != sizeof(Order)) {
        close(fd);
        return STATUS_FALHA;
    }

    // Se deu bom na volta do servidor de compras
    if (requisicao.status == STATUS_OK) {
        *recibo_saida = requisicao.id_recibo1; // Recupera o recibo do log
        close(fd);
        return STATUS_OK;
    }

    close(fd);
    return STATUS_FALHA;
}

// === IMPRIMIR LOG ===
// Imprime com tranca de console (mutex) todas as alteracoes do Padrao Content Enricher feitas na struct
void imprimir_log(Order *ordem) {
    char *status_str;
    switch (ordem->status) {
        case STATUS_OK: status_str = "SUCESSO"; break;
        case STATUS_FALHA: status_str = "FALHA"; break;
        case STATUS_TTL_EXPIRADO: status_str = "TTL_EXPIRADO"; break;
        default: status_str = "DESCONHECIDO"; break;
    }
    
    pthread_mutex_lock(&mutex_log); // Tranca a saida (tela/stdout) para ninguem se misturar
    
    printf("\n--- LOG #%d ---\n", ordem->order_id);
    printf("ativos   : %s | %s\n", ordem->ativo1, ordem->ativo2);
    printf("precos   : %.2f | %.2f\n", ordem->preco1, ordem->preco2);
    printf("ttl_ms   : %d\n", ordem->ttl_ms);
    printf("score    : %d (%s)\n", ordem->score_risco,
           ordem->risco_aprovado ? "APROVADO" : "REPROVADO");
    printf("recibos  : #%d | #%d\n", ordem->id_recibo1, ordem->id_recibo2);
    printf("status   : %s\n\n", status_str);
    
    pthread_mutex_unlock(&mutex_log); // Destranca a tela
}

// === PROCESSAR ORDEM ===
// ESTA EH A FUNCAO PRINCIPAL DO "PROCESS MANAGER" DE FATO.
// O orquestrador central coordena passo-a-passo. Ninguem age independente fora ele.
void *processar_ordem(void *arg) {
    int id = *((int *)arg);
    free(arg); // Desaloca ponteiro do ID pra evitar Vazamentos (Leak)

    Order ordem;
    memset(&ordem, 0, sizeof(Order)); // Zera (limpa) toda a memoria com lixo usando padroes do C
    ordem.order_id = id;
    
    // Ordem limpa - Nasce vazia apenas com Nomes
    strncpy(ordem.ativo1, NOME_ATIVO1, sizeof(ordem.ativo1) - 1);
    strncpy(ordem.ativo2, NOME_ATIVO2, sizeof(ordem.ativo2) - 1);

    printf("[OPERACAO] #%d — ordem iniciada\n", id);

    // Passo 1 - Dispara padrao Splitter e Gather
    if (scatter_gather(&ordem) < 0) {
        ordem.status = STATUS_FALHA;
        imprimir_log(&ordem);
        return 0; // Termina
    }
    printf("[OPERACAO] #%d — cotacao: %s=%.2f | %s=%.2f | TTL=%dms\n",
           id, ordem.ativo1, ordem.preco1, ordem.ativo2, ordem.preco2, ordem.ttl_ms);

    // O RELOGIO COMECA A CONTAR
    // Esse relogio_ttl eh imutavel e ficaremos perguntando pro tempo decorrido quanto passou.
    struct timeval relogio_ttl;
    gettimeofday(&relogio_ttl, NULL);

    // Passo 2 - Verifica Validade
    if (!ttl_valido(&ordem, &relogio_ttl)) {
        ordem.status = STATUS_TTL_EXPIRADO;
        imprimir_log(&ordem);
        return 0;
    }

    // Passo 3 - Roteia (Hub) os dados ricos da Cotacao direto pro Risco
    printf("[OPERACAO] #%d — enviando ao risco\n", id);
    int fd_risco = conectar(PORTA_RISCO);
    if (fd_risco < 0) {
        // Se a porta tava inativa
        ordem.status = STATUS_FALHA;
        imprimir_log(&ordem);
        return 0;
    }
    
    // Troca info via sockets abertos in-line
    write(fd_risco, &ordem, sizeof(Order));
    int n = read(fd_risco, &ordem, sizeof(Order));
    close(fd_risco);

    if (n != sizeof(Order)) {
        // Erro na Leitura
        ordem.status = STATUS_FALHA;
        imprimir_log(&ordem);
        return 0;
    }

    // Acessa valor validado pelo orgao do risco.c 
    if (!ordem.risco_aprovado) {
        printf("[OPERACAO] #%d — reprovada pelo risco (score=%d)\n", id, ordem.score_risco);
        ordem.status = STATUS_FALHA;
        imprimir_log(&ordem);
        return 0;
    }

    // Passo 4 - Verifica Validade antes das Compras
    if (!ttl_valido(&ordem, &relogio_ttl)) {
        ordem.status = STATUS_TTL_EXPIRADO;
        imprimir_log(&ordem);
        return 0;
    }

    // Passo 5 - Roteia Execucao da Primeira Compra do Batch
    int recibo1 = 0;
    StatusOp res1 = comprar_ativo(&ordem, ordem.ativo1, ordem.preco1, &recibo1);
    if (res1 != STATUS_OK) {
        printf("[OPERACAO] #%d — falha na compra de %s\n", id, ordem.ativo1);
        ordem.status = res1;
        imprimir_log(&ordem);
        return 0;
    }
    ordem.id_recibo1 = recibo1;

    // Passo 6 - Verifica novamente pra garantir Seguranca Atomica
    if (!ttl_valido(&ordem, &relogio_ttl)) {
        // Expirou NO MEIO DA TRANSACAO. Ou seja, compramos um ativo e perdemos a validade do outro.
        // Simulamos o roll-back (venda) garantindo estabilidade ao Processo.
        printf("[OPERACAO] #%d — TTL venceu apos %s. Simulando venda.\n", id, ordem.ativo1);
        ordem.status = STATUS_TTL_EXPIRADO;
        imprimir_log(&ordem);
        return 0;
    }

    // Passo 7 - Efetiva ultima Etapa do Processo
    int recibo2 = 0;
    StatusOp res2 = comprar_ativo(&ordem, ordem.ativo2, ordem.preco2, &recibo2);
    if (res2 != STATUS_OK) {
        printf("[OPERACAO] #%d — falha em %s, simulando venda de %s\n", id, ordem.ativo2, ordem.ativo1);
        ordem.status = res2;
        imprimir_log(&ordem);
        return 0; // Termina
    }
    ordem.id_recibo2 = recibo2;

    // Fim da Vida! A ordem passou por todo o Hub e esta completa (Content Enricher 100%)
    ordem.status = STATUS_OK;
    printf("[OPERACAO] #%d — CONCLUIDA COM SUCESSO\n", id);
    imprimir_log(&ordem);
    return 0;
}

// === MAIN ===
// Trigger e Entrada do Orquestrador Principal
int main() {
    srand(time(NULL));
    pthread_mutex_init(&mutex_log, NULL);
    pthread_mutex_init(&mutex_id, NULL);

    printf("=== Sistema de Trading Distribuido ===\n");
    printf("%d ordens prontas para execucao.\n\n", TAMANHO_BATCH);
    
    // Isso eh o Trigger que aciona nosso Process Manager
    printf("Pressione ENTER para disparar o batch...\n");
    getchar();

    printf("[OPERACAO] disparando %d ordens em paralelo...\n\n", TAMANHO_BATCH);

    int i;
    // O Sistema consegue disparar dezenas de transacoes inteiras com um simples comando em paralelo
    pthread_t threads[TAMANHO_BATCH];

    // O for abre todas as Threads de uma vez, mas com as travas Mutex pro S.O nao bugar as variaveis
    for (i = 0; i < TAMANHO_BATCH; i++) {
        int *id = malloc(sizeof(int));
        
        pthread_mutex_lock(&mutex_id);
        // Regiao Critica! Incrementa a contagem Global com seguranca (codigo inline).
        *id = proximo_id++;
        pthread_mutex_unlock(&mutex_id);
        
        
        // Envia a ordem do Orquestrador para rodar em BACKGROUND total! (Nao-bloqueante)
        pthread_create(&threads[i], NULL, processar_ordem, id);
    }

    // Agora travamos a execucao apenas garantindo que a tela nao feche 
    // enquanto TODAS as threads do S.O nao retornarem do seu processamento!
    for (i = 0; i < TAMANHO_BATCH; i++) {
        pthread_join(threads[i], NULL); // Barreira de sincronismo (Wait For All Threads)
    }

    printf("[OPERACAO] batch concluido.\n");

    pthread_mutex_destroy(&mutex_log);
    pthread_mutex_destroy(&mutex_id);
    return 0;
}
