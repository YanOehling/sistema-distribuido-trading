// operacao.c — orquestrador / Process Manager (Hub-and-Spoke)
//
// PADROES IMPLEMENTADOS:
//
// 1. PROCESS MANAGER (Hub-and-Spoke)
//    Ref: https://www.enterpriseintegrationpatterns.com/patterns/messaging/ProcessManager.html
//    O orquestrador é o UNICO que conhece o fluxo completo da transação.
//    Os servicos filhos (cotacao, risco, compras) sao os "spokes":
//      - NAO sabem da existência uns dos outros.
//      - NAO guardam estado entre chamadas (stateless).
//      - Apenas recebem requisicoes e devolvem respostas ao hub.
//    A "trigger message" é a interação do usuario (ENTER para iniciar).
//    O Correlation ID (order_id) garante que respostas de sockets sejam
//    correlacionadas à thread correta, mesmo com N threads paralelas.
//
// 2. SPLITTER-AGGREGATOR (Scatter-Gather)
//    Ref (Splitter): https://www.enterpriseintegrationpatterns.com/patterns/messaging/Sequencer.html
//    Ref (Aggregator): https://www.enterpriseintegrationpatterns.com/patterns/messaging/Aggregator.html
//    Para cotar 2 ativos, o orquestrador:
//      SPLITTER: divide a ordem em 2 requisicoes independentes.
//      SCATTER:  dispara 2 sub-threads, cada uma abrindo sua propria conexao TCP
//                ao servico de cotacao (uma por ativo).
//      AGGREGATOR (Wait for All + Timeout):
//                pthread_join() aguarda ambas terminarem.
//                Cada socket tem SO_RCVTIMEO configurado — se o timeout
//                estourar antes de receber a resposta, a transação aborta
//                com erro de rede, garantindo que o sistema nao trave.
//                Usa o MENOR TTL das duas respostas (mais conservador).
//
// 3. RETRY PATTERN
//    Ref: https://learn.microsoft.com/en-us/azure/architecture/patterns/retry
//    O servico de compras pode retornar STATUS_BUSY (falha transitória).
//    Em vez de desistir, tentamos até MAX_TENTATIVAS vezes com um usleep() entre elas.
//    O socket permanece aberto entre tentativas (sem reconexao).
//    Isso aumenta a DISPONIBILIDADE do ecossistema.
//
// 4. CONTENT ENRICHER (consumidor)
//    Ref: https://www.enterpriseintegrationpatterns.com/patterns/messaging/DataEnricher.html
//    A Order é criada quase vazia (so order_id e ativos) e acumula dados:
//      cotacao → precos + TTL + timestamp
//      risco   → score + aprovacao
//      compras → recibo + timestamp
//    Ao final, imprime a struct completa para rastreabilidade.
//
// 5. TTL (Time-to-Live) — Maquina de Estado
//    O orquestrador é o UNICO dono do TTL. Apos receber a cotacao, inicia
//    o relogio (gettimeofday). Antes de cada etapa (risco, compra1, compra2),
//    verifica se o tempo expirou. Se sim, aborta. Isso protege o sistema
//    de executar compras com precos desatualizados.
//
// FLUXO DE CADA ORDEM (executado em 1 thread):
//    [1] SPLITTER + SCATTER: 2 sub-threads cotam 2 ativos em paralelo
//    [2] AGGREGATOR (GATHER): aguarda e consolida as 2 respostas
//    [3] Valida TTL
//    [4] Hub → Risco (spoke) → Hub: envia ao risco, recebe score
//    [5] Valida TTL + aprovação
//    [6] Hub → Compras (spoke) → Hub: compra ativo1 com Retry
//    [7] Valida TTL
//    [8] Hub → Compras (spoke) → Hub: compra ativo2 com Retry
//    [9] Log final da struct enriquecida
//
// Grupo E — Yan, Raiden, Enzo Custodio — INE5645 UFSC 2026/1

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
#include "protocolo.h"

// === CONFIGURACOES (ajustaveis) ===
// Para simular diferentes cenarios, altere estes valores.
#define MAX_TENTATIVAS     3        // tentativas max do Retry Pattern
#define INTERVALO_RETRY_US 200000   // espera entre retries: 200ms
#define TIMEOUT_SCATTER_MS 2000     // timeout do Aggregator: 2s

// --- mutexes globais ---
// mutex_log: garante que logs de multiplas threads nao se misturem no terminal.
// Sem mutex, printf de threads diferentes poderiam intercalar caracteres.
// mutex_id: protege o gerador de Correlation ID (proximo_id).
// (baseado nos exemplos ex1.c e ex3.c do Lab03 — pthread_mutex_init/lock/unlock)
pthread_mutex_t mutex_log;
pthread_mutex_t mutex_id;
int proximo_id = 1;

// gerar_id: gera um Correlation ID unico de forma thread-safe.
// Cada ordem recebe um ID unico, mesmo que N threads gerem IDs ao mesmo tempo.
// O mutex garante que o incremento (leitura + escrita) seja atomico.
int gerar_id() {
    pthread_mutex_lock(&mutex_id);
    int id = proximo_id++;
    pthread_mutex_unlock(&mutex_id);
    return id;
}

// conectar: abre uma conexao TCP com um servico na porta indicada.
// Encapsula o boilerplate de socket+connect para evitar duplicação.
// Estrutura baseada no cliente2.c dos exemplos (socket/sin_family/connect).
// Diferença: usa inet_addr() para converter "127.0.0.1" (está no cliente2.c).
int conectar(int porta) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in endereco;
    endereco.sin_family      = AF_INET;
    endereco.sin_addr.s_addr = inet_addr("127.0.0.1");
    endereco.sin_port        = htons(porta);
    int tam = sizeof(endereco);
    int resultado = connect(fd, (struct sockaddr *)&endereco, tam);
    if (resultado == -1) {
        perror("[OPERACAO] connect");
        close(fd);
        return -1;
    }
    return fd;
}

// trocar: envia uma Order e aguarda a resposta completa no mesmo fd.
// Simula a troca de mensagens request-response sobre TCP.
// Baseada em write()/read() dos exemplos (servidor3.c, cliente3.c).
int trocar(int fd, Order *ordem) {
    write(fd, ordem, sizeof(Order));
    int n = read(fd, ordem, sizeof(Order));
    return (n == (int)sizeof(Order)) ? 0 : -1;
}

// === TTL: maquina de estado do orquestrador ===
// gettimeofday(): NAO esta nos exemplos da disciplina.
// Usado para medir tempo decorrido em milissegundos com precisao de us.
// struct timeval: contem tv_sec (segundos) e tv_usec (microsegundos).
long ms_decorridos(struct timeval *inicio) {
    struct timeval agora;
    gettimeofday(&agora, NULL);
    return (agora.tv_sec - inicio->tv_sec) * 1000L
         + (agora.tv_usec - inicio->tv_usec) / 1000L;
}

// ttl_valido: retorna 1 se o TTL ainda é valido, 0 se expirou.
// Chamada antes de CADA etapa do pipeline apos a cotacao.
// O orquestrador é o UNICO responsavel por verificar o TTL —
// os servicos filhos nao sabem que o TTL existe.
int ttl_valido(Order *ordem, struct timeval *relogio_ttl) {
    long tempo = ms_decorridos(relogio_ttl);
    if (tempo >= ordem->ttl_ms) {
        printf("[OPERACAO] #%d — TTL EXPIRADO (%ldms >= %dms)\n",
               ordem->order_id, tempo, ordem->ttl_ms);
        return 0;
    }
    return 1;
}

// ============================================================
// SPLITTER-AGGREGATOR (Scatter-Gather)
// ============================================================

// ArgScatter: dados passados para cada sub-thread do Scatter.
// Cada thread trabalha em sua propria copia da Order,
// evitando race conditions durante o Scatter.
typedef struct {
    Order requisicao;
    Order resposta;
    int   sucesso;
} ArgScatter;

// thread_cotar: executada por cada sub-thread do Scatter.
// Abre sua propria conexao TCP ao servico de cotacao, envia a Order
// e armazena a resposta. O Aggregator (pthread_join) lê o resultado.
//
// TIMEOUT (nao esta nos exemplos):
//   setsockopt(SO_RCVTIMEO) configura um timeout no read().
//   Se o servico de cotacao nao responder em TIMEOUT_SCATTER_MS,
//   read() retorna -1 (erro) em vez de ficar bloqueado para sempre.
//   Isso implementa o "Wait for All + Timeout" do Aggregator,
//   garantindo que o sistema nao trave se um servico cair.
void *thread_cotar(void *arg) {
    ArgScatter *dados = (ArgScatter *)arg;
    dados->sucesso = 0;

    // Cria socket e conecta (inline, similar ao cliente2.c dos exemplos)
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in endereco;
    endereco.sin_family      = AF_INET;
    endereco.sin_addr.s_addr = inet_addr("127.0.0.1");
    endereco.sin_port        = htons(PORTA_COTACAO);
    int tam = sizeof(endereco);

    if (connect(fd, (struct sockaddr *)&endereco, tam) == -1) {
        close(fd);
        return 0;
    }

    // Configura timeout no read (Aggregator com Timeout)
    // struct timeval: tv_sec=segundos, tv_usec=microsegundos.
    // SO_RCVTIMEO: setsockopt que faz read() retornar erro apos timeout.
    struct timeval timeout;
    timeout.tv_sec  = TIMEOUT_SCATTER_MS / 1000;
    timeout.tv_usec = (TIMEOUT_SCATTER_MS % 1000) * 1000;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

    // Envia Order e aguarda resposta
    dados->resposta = dados->requisicao;
    write(fd, &dados->resposta, sizeof(Order));
    int n = read(fd, &dados->resposta, sizeof(Order));
    if (n == (int)sizeof(Order)) {
        dados->sucesso = 1;
    }
    // Se n != sizeof(Order), timeout estourou ou erro de rede → sucesso fica 0

    close(fd);
    return 0;
}

// scatter_gather: implementa os padroes Splitter + Scatter-Gather.
//
// SPLITTER:
//   A ordem original tem 2 ativos (ativo1 e ativo2).
//   Dividimos em 2 requisicoes independentes, cada uma com apenas 1 ativo.
//   Thread 1: envia Order com ativo1 = nome do primeiro ativo
//   Thread 2: envia Order com ativo1 = nome do segundo ativo
//   (o servico de cotacao sempre cota o que estiver em ativo1)
//
// SCATTER:
//   Criamos 2 pthreads simultaneas, cada uma abrindo sua propria conexao TCP.
//   Baseado no pthread_create do ex1.c do Lab03.
//
// AGGREGATOR (Wait for All + Timeout):
//   pthread_join() aguarda ambas terminarem (Wait for All).
//   O timeout esta no setsockopt(SO_RCVTIMEO) dentro de cada thread.
//   Se alguma falhar (timeout ou erro), abortamos toda a transação.
//
// MERGE:
//   Consolidamos os precos das 2 respostas na Order principal.
//   Usamos o MENOR TTL das duas respostas (abordagem conservadora).
int scatter_gather(Order *ordem) {
    pthread_t t1, t2;
    ArgScatter arg1, arg2;

    // SPLITTER: divide em 2 requisicoes, uma por ativo
    arg1.requisicao = *ordem;
    // arg1.requisicao.ativo1 ja contem o nome do ativo1 (ok)

    arg2.requisicao = *ordem;
    // Coloca o ativo2 no campo ativo1 da segunda requisicao,
    // pois o servico de cotacao sempre cota o que esta em ativo1.
    strncpy(arg2.requisicao.ativo1, ordem->ativo2, sizeof(arg2.requisicao.ativo1) - 1);

    printf("[OPERACAO] #%d — SCATTER: cotando %s e %s em paralelo\n",
           ordem->order_id, ordem->ativo1, ordem->ativo2);

    // SCATTER: dispara 2 threads simultaneas (baseado no ex1.c do Lab03)
    pthread_create(&t1, NULL, thread_cotar, &arg1);
    pthread_create(&t2, NULL, thread_cotar, &arg2);

    // AGGREGATOR (Wait for All): aguarda ambas terminarem
    // (baseado no pthread_join do ex1.c do Lab03)
    pthread_join(t1, NULL);
    pthread_join(t2, NULL);

    // Verifica se ambas retornaram com sucesso
    if (!arg1.sucesso || !arg2.sucesso) {
        printf("[OPERACAO] #%d — GATHER falhou (timeout ou erro de rede)\n",
               ordem->order_id);
        return -1;
    }

    printf("[OPERACAO] #%d — GATHER: ambas cotacoes recebidas\n", ordem->order_id);

    // MERGE: consolida os resultados na Order principal
    ordem->preco1     = arg1.resposta.preco1;
    ordem->preco2     = arg2.resposta.preco1;
    // Usa o menor TTL das duas respostas — mais conservador, mais seguro.
    if (arg1.resposta.ttl_ms < arg2.resposta.ttl_ms)
        ordem->ttl_ms = arg1.resposta.ttl_ms;
    else
        ordem->ttl_ms = arg2.resposta.ttl_ms;
    ordem->ts_cotacao = arg1.resposta.ts_cotacao;
    ordem->status     = STATUS_OK;

    return 0;
}

// ============================================================
// RETRY PATTERN — compra com resiliencia
// ============================================================

// comprar_ativo: envia uma ordem de compra ao servico de compras,
// aplicando o Retry Pattern quando recebe STATUS_BUSY.
//
// Fluxo:
//   1. Conecta ao servico de compras (1 connect TCP).
//   2. Envia a Order e aguarda resposta (trocar).
//   3. Se STATUS_OK  → sucesso, armazena recibo e retorna.
//   4. Se STATUS_BUSY → espera INTERVALO_RETRY_US e reenvia NO MESMO SOCKET.
//      O servico compras.c esta em while(1) esperando nosso reenvio.
//   5. Apos MAX_TENTATIVAS falhas → desiste, fecha o socket.
//
// POR QUE MESMO SOCKET?
//   Evita o custo de TCP handshake a cada tentativa. O socket é uma
//   conexao ja estabelecida — basta escrever novamente nele.
//   O servico compras.c tem um while(1) que aguarda esse reenvio.
StatusOp comprar_ativo(Order *ordem, char *nome_ativo, double preco,
                       struct timeval *relogio_ttl, int *recibo_saida)
{
    int fd = conectar(PORTA_COMPRAS);
    if (fd < 0) return STATUS_FALHA;

    // Monta a requisicao de compra para este ativo especifico.
    // Copiamos toda a Order (para preservar o order_id e outros campos)
    // e sobrescrevemos ativo1/preco1 com o ativo desta compra.
    Order requisicao = *ordem;
    strncpy(requisicao.ativo1, nome_ativo, sizeof(requisicao.ativo1) - 1);
    requisicao.preco1 = preco;

    StatusOp resultado = STATUS_FALHA;
    int tentativa;

    for (tentativa = 1; tentativa <= MAX_TENTATIVAS; tentativa++) {
        // Verifica TTL antes de cada tentativa.
        // Nao faz sentido retentar se a cotacao ja venceu.
        if (!ttl_valido(ordem, relogio_ttl)) {
            resultado = STATUS_TTL_EXPIRADO;
            break;
        }

        printf("[OPERACAO] #%d — tentativa %d/%d compra %s @ %.2f\n",
               ordem->order_id, tentativa, MAX_TENTATIVAS, nome_ativo, preco);

        // trocar(): envia e recebe pelo mesmo fd
        if (trocar(fd, &requisicao) < 0) break;

        if (requisicao.status == STATUS_OK) {
            // Compra bem-sucedida: armazena o recibo gerado pelo servico.
            *recibo_saida = requisicao.id_recibo1;
            resultado = STATUS_OK;
            break;
        } else if (requisicao.status == STATUS_BUSY) {
            // Falha transitoria: espera e reenvia no mesmo socket.
            printf("[OPERACAO] #%d — BUSY, retry em %dms...\n",
                   ordem->order_id, INTERVALO_RETRY_US / 1000);
            usleep(INTERVALO_RETRY_US);
            // Na proxima iteracao do for(), trocar() reenvia pelo mesmo fd.
            // O servico compras.c esta bloqueado em read() esperando isso.
        } else {
            break;
        }
    }

    // Ao fechar o socket, o servico de compras detecta EOF em read() e encerra.
    close(fd);
    return resultado;
}

// ============================================================
// LOG FINAL — Content Enricher completo
// ============================================================

// imprimir_log: exibe todos os campos da Order ao final do processamento.
// Demonstra o Content Enricher: cada servico preencheu sua parte da struct.
// O mutex garante que o log de uma ordem saia completo, sem misturar com outra.
void imprimir_log(Order *ordem) {
    char *status_str;
    switch (ordem->status) {
        case STATUS_OK:           status_str = "SUCESSO";      break;
        case STATUS_FALHA:        status_str = "FALHA";        break;
        case STATUS_TTL_EXPIRADO: status_str = "TTL_EXPIRADO"; break;
        default:                  status_str = "BUSY";         break;
    }
    pthread_mutex_lock(&mutex_log);
    printf("\n--- LOG #%d ---\n", ordem->order_id);
    printf("ativos   : %s | %s\n",     ordem->ativo1, ordem->ativo2);
    printf("precos   : %.2f | %.2f\n", ordem->preco1, ordem->preco2);
    printf("ttl_ms   : %d\n",          ordem->ttl_ms);
    printf("score    : %d (%s)\n",     ordem->score_risco,
           ordem->risco_aprovado ? "APROVADO" : "REPROVADO");
    printf("recibos  : #%d | #%d\n",  ordem->id_recibo1, ordem->id_recibo2);
    printf("status   : %s\n\n",        status_str);
    pthread_mutex_unlock(&mutex_log);
}

// ============================================================
// PROCESS MANAGER — thread principal de cada ordem
// ============================================================

// processar_ordem: executada por 1 pthread para cada ordem do batch.
// Esta funcao é o "hub" do Process Manager Hub-and-Spoke:
//   - Conhece o fluxo completo (cotacao → risco → compra1 → compra2).
//   - Coordena todos os servicos ("spokes"), mas nao executa a logica deles.
//   - Os servicos NAO se comunicam entre si — tudo passa por aqui.
//
// O order_id é alocado na heap pelo main() via malloc().
// Se passássemos &i do for loop, todas as threads leriam o mesmo endereco
// de memoria e poderiam ver o valor de i ja incrementado (race condition).
// Isso é similar ao exemplo ex1.c do Lab03 que passa ids[i].
void *processar_ordem(void *arg) {
    int id = *((int *)arg);
    free(arg);

    // [ETAPA 0] Inicializa a Order — Content Enricher começa aqui.
    // Apenas os campos de responsabilidade do orquestrador sao preenchidos.
    // memset zera todos os outros campos (precos, scores, recibos, etc.).
    Order ordem;
    memset(&ordem, 0, sizeof(Order));
    ordem.order_id = id;
    strncpy(ordem.ativo1, NOME_ATIVO1, sizeof(ordem.ativo1) - 1);
    strncpy(ordem.ativo2, NOME_ATIVO2, sizeof(ordem.ativo2) - 1);

    printf("[OPERACAO] #%d — ordem iniciada\n", id);

    // [ETAPA 1+2] SPLITTER + SCATTER-GATHER: cotacao paralela dos 2 ativos.
    // Apos esta chamada, ordem.preco1, preco2, ttl_ms e ts_cotacao estao preenchidos.
    if (scatter_gather(&ordem) < 0) {
        ordem.status = STATUS_FALHA;
        imprimir_log(&ordem);
        return 0;
    }
    printf("[OPERACAO] #%d — cotacao: %s=%.2f | %s=%.2f | TTL=%dms\n",
           id, ordem.ativo1, ordem.preco1, ordem.ativo2, ordem.preco2, ordem.ttl_ms);

    // Inicia o relogio do TTL.
    // O tempo comeca a contar AGORA, pois a cotacao acabou de chegar.
    // O orquestrador é o UNICO dono deste relogio — os servicos nao sabem do TTL.
    struct timeval relogio_ttl;
    gettimeofday(&relogio_ttl, NULL);

    // [ETAPA 3] Valida TTL antes de enviar ao risco.
    // Mesmo que a cotacao tenha demorado muito, nao enviamos dados velhos.
    if (!ttl_valido(&ordem, &relogio_ttl)) {
        ordem.status = STATUS_TTL_EXPIRADO;
        imprimir_log(&ordem);
        return 0;
    }

    // [ETAPA 4] Envia ao servico de risco (hub → spoke → hub).
    // O risco recebe a Order com cotacoes e adiciona score + aprovacao.
    // O risco NAO sabe que existe cotacao nem compras — só processa o que recebe.
    printf("[OPERACAO] #%d — enviando ao risco\n", id);
    int fd_risco = conectar(PORTA_RISCO);
    if (fd_risco < 0 || trocar(fd_risco, &ordem) < 0) {
        if (fd_risco >= 0) close(fd_risco);
        ordem.status = STATUS_FALHA;
        imprimir_log(&ordem);
        return 0;
    }
    close(fd_risco);

    // [ETAPA 5] Verifica aprovacao de risco.
    // Se score < SCORE_MINIMO, o risco.c devolveu STATUS_FALHA.
    if (!ordem.risco_aprovado) {
        printf("[OPERACAO] #%d — reprovada pelo risco (score=%d)\n",
               id, ordem.score_risco);
        ordem.status = STATUS_FALHA;
        imprimir_log(&ordem);
        return 0;
    }

    // Valida TTL novamente — a analise de risco pode ter demorado muito.
    if (!ttl_valido(&ordem, &relogio_ttl)) {
        ordem.status = STATUS_TTL_EXPIRADO;
        imprimir_log(&ordem);
        return 0;
    }

    // [ETAPA 6] Compra do ativo1 com Retry Pattern (hub → spoke → hub).
    // comprar_ativo() tenta ate MAX_TENTATIVAS vezes, reusando o mesmo socket TCP.
    // O servico de compras NAO sabe que existe risco ou cotacao.
    int recibo1 = 0;
    StatusOp res1 = comprar_ativo(&ordem, ordem.ativo1, ordem.preco1,
                                   &relogio_ttl, &recibo1);
    if (res1 != STATUS_OK) {
        printf("[OPERACAO] #%d — falha na compra de %s\n", id, ordem.ativo1);
        ordem.status = res1;
        imprimir_log(&ordem);
        return 0;
    }
    ordem.id_recibo1 = recibo1;

    // [ETAPA 7] Valida TTL antes da segunda compra.
    // Se a compra do ativo1 demorou muito (com retries), o TTL pode ter vencido.
    // Neste caso, a ATOMICIDADE exige que abortemos — simulamos a venda do ativo1.
    if (!ttl_valido(&ordem, &relogio_ttl)) {
        printf("[OPERACAO] #%d — TTL venceu apos %s. Simulando venda.\n",
               id, ordem.ativo1);
        ordem.status = STATUS_TTL_EXPIRADO;
        imprimir_log(&ordem);
        return 0;
    }

    // [ETAPA 8] Compra do ativo2 com Retry Pattern (hub → spoke → hub).
    int recibo2 = 0;
    StatusOp res2 = comprar_ativo(&ordem, ordem.ativo2, ordem.preco2,
                                   &relogio_ttl, &recibo2);
    if (res2 != STATUS_OK) {
        // Falha na segunda compra: como o ativo1 ja foi comprado,
        // em um sistema real fariamos o rollback (venda do ativo1).
        printf("[OPERACAO] #%d — falha em %s, simulando venda de %s\n",
               id, ordem.ativo2, ordem.ativo1);
        ordem.status = res2;
        imprimir_log(&ordem);
        return 0;
    }
    ordem.id_recibo2 = recibo2;

    // [ETAPA 9] Ordem concluida com sucesso.
    // A struct Order esta completamente enriquecida (Content Enricher).
    ordem.status = STATUS_OK;
    printf("[OPERACAO] #%d — CONCLUIDA COM SUCESSO\n", id);
    imprimir_log(&ordem);
    return 0;
}

// ============================================================
// MAIN — trigger message do Process Manager + lancamento do batch
// ============================================================

int main() {
    srand(time(NULL));
    // Inicializa mutexes (baseado no pthread_mutex_init do ex1.c do Lab03)
    pthread_mutex_init(&mutex_log, NULL);
    pthread_mutex_init(&mutex_id, NULL);

    printf("=== Sistema de Trading Distribuido ===\n");
    printf("Grupo E — Yan, Raiden, Enzo Custodio\n");
    printf("Batch de %d ordens prontas para execucao.\n\n", TAMANHO_BATCH);

    // TRIGGER MESSAGE do Process Manager (padrao-1):
    // Uma interacao simples com o usuario inicia o fluxo.
    // Conforme descrito nas regras, a trigger message é via input.
    printf("Pressione ENTER para disparar o batch...\n");
    getchar();

    printf("[OPERACAO] disparando %d ordens em paralelo...\n\n", TAMANHO_BATCH);

    // Cria TAMANHO_BATCH threads, cada uma processando uma ordem completa.
    // Todas as threads sao lancadas ANTES de qualquer pthread_join(),
    // garantindo paralelismo real entre as ordens do batch.
    // (baseado no for+pthread_create do ex1.c do Lab03)
    int i;
    pthread_t threads[TAMANHO_BATCH];
    int ids[TAMANHO_BATCH];

    for (i = 0; i < TAMANHO_BATCH; i++) {
        // Aloca o ID na heap para que cada thread tenha seu proprio ponteiro.
        // Se passássemos &i, todas leriam o mesmo endereco de memoria
        // e veriam o valor de i ja incrementado pelo loop (race condition).
        int *id = malloc(sizeof(int));
        *id = gerar_id();
        ids[i] = *id;
        pthread_create(&threads[i], NULL, processar_ordem, id);
    }

    // Aguarda todas as threads do batch terminarem.
    // (baseado no for+pthread_join do ex1.c do Lab03)
    for (i = 0; i < TAMANHO_BATCH; i++) {
        pthread_join(threads[i], NULL);
    }

    printf("[OPERACAO] batch concluido.\n");

    // Destroi mutexes (baseado no pthread_mutex_destroy do ex1.c do Lab03)
    pthread_mutex_destroy(&mutex_log);
    pthread_mutex_destroy(&mutex_id);
    return 0;
}
