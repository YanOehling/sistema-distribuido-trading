// operacao.c — Orquestrador de Operações de Mercado (Process Manager)
//
// PADRÕES IMPLEMENTADOS:
//
// 1. Process Manager (Hub-and-Spoke)
//    Ref: https://www.enterpriseintegrationpatterns.com/patterns/messaging/ProcessManager.html
//    O orquestrador é o único que conhece o fluxo completo da transação.
//    Os serviços filhos (cotacao, risco, compras) são agnósticos: não sabem
//    da existência uns dos outros e não guardam estado entre chamadas.
//    Isso garante manutenabilidade: mudar o fluxo significa mudar só este arquivo.
//
// 2. Scatter-Gather
//    Ref: https://www.enterpriseintegrationpatterns.com/patterns/messaging/BroadcastAggregate.html
//    Para cotar 2 ativos, disparamos 2 threads simultâneas (Scatter), cada uma
//    abrindo uma conexão TCP independente ao serviço de cotação. Depois,
//    pthread_join aguarda ambas (Gather) e consolidamos os preços na Order.
//    Sem isso, seria sequencial: cotar ativo1, depois ativo2 — o dobro do tempo.
//
// 3. Retry Pattern
//    Ref: https://learn.microsoft.com/en-us/azure/architecture/patterns/retry
//    O serviço de compras pode retornar STATUS_BUSY (falha transitória).
//    Em vez de desistir, tentamos até MAX_RETRY vezes com um pequeno sleep.
//    O socket permanece aberto entre tentativas (sem reconexão).
//
// 4. Content Enricher (consumidor)
//    Ref: https://www.enterpriseintegrationpatterns.com/patterns/messaging/DataEnricher.html
//    A Order é criada quase vazia (só order_id e ativos) e vai acumulando
//    campos ao longo do pipeline. Ao final, impressa completa para rastreabilidade.
//
// 5. TTL (Time-to-Live) — Máquina de Estado
//    O orquestrador é o único dono do TTL. Após receber a cotação, inicia
//    o relógio. Antes de cada etapa subsequente (risco, compra1, compra2),
//    verifica se o tempo expirou. Se sim, aborta. Isso protege o sistema
//    de executar compras com preços desatualizados.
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

// MAX_RETRY: quantas vezes tentamos antes de desistir de uma compra.
// 3 tentativas é o padrão recomendado pelo Retry Pattern para falhas transitórias.
#define MAX_RETRY      3

// RETRY_SLEEP_US: tempo de espera entre tentativas (em microsegundos).
// 200000us = 200ms. Dá tempo ao serviço de se recuperar antes de retentar.
#define RETRY_SLEEP_US 200000

// log_mutex: garante que logs de múltiplas threads não se misturem no terminal.
// Sem mutex, printf de threads diferentes poderia intercalar os caracteres.
static pthread_mutex_t log_mutex = PTHREAD_MUTEX_INITIALIZER;

// id_mutex + next_id: gerador de Correlation ID thread-safe.
// Cada ordem recebe um ID único, mesmo que N threads gerem IDs ao mesmo tempo.
// O mutex garante que o incremento (leitura + escrita) seja atômico.
static pthread_mutex_t id_mutex = PTHREAD_MUTEX_INITIALIZER;
static int next_id = 1;

int gerar_id() {
    pthread_mutex_lock(&id_mutex);
    int id = next_id++;
    pthread_mutex_unlock(&id_mutex);
    return id;
}

// conectar: cria um socket TCP e conecta ao serviço na porta indicada.
// Encapsula o boilerplate de socket+connect para reutilização.
// Retorna o fd do socket conectado, ou -1 em falha.
int conectar(int porta) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in addr;
    addr.sin_family = AF_INET;
    addr.sin_port   = htons(porta); // converte para big-endian de rede
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr); // endereço local
    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("connect"); close(fd); return -1;
    }
    return fd;
}

// trocar: envia a Order e aguarda a resposta completa no mesmo fd.
// Simula a troca de mensagens request-response sobre TCP.
// MSG_WAITALL garante que read() só retorna após receber todos os bytes.
int trocar(int fd, Order *order) {
    write(fd, order, sizeof(Order));
    int n = read(fd, order, sizeof(Order));
    return (n == (int)sizeof(Order)) ? 0 : -1;
}

// ms_desde: calcula quantos milissegundos se passaram desde `inicio`.
// Usado para verificar se o TTL da cotação ainda é válido.
long ms_desde(struct timeval *inicio) {
    struct timeval agora;
    gettimeofday(&agora, NULL);
    return (agora.tv_sec - inicio->tv_sec) * 1000L
         + (agora.tv_usec - inicio->tv_usec) / 1000L;
}

// ttl_ok: retorna 1 se o TTL ainda é válido, 0 se expirou.
// É chamado antes de cada etapa do pipeline após a cotação.
// Garante que não executamos compras com preços vencidos.
int ttl_ok(Order *o, struct timeval *t0) {
    if (ms_desde(t0) >= o->ttl_ms) {
        printf("[OPERACAO] order #%d — TTL expirado (%ldms >= %dms). Abortando.\n",
               o->order_id, ms_desde(t0), o->ttl_ms);
        return 0;
    }
    return 1;
}

// ============================================================
// SCATTER-GATHER
// ============================================================

// ScatterArg: dados passados para cada thread de cotação.
// Cada thread trabalha em sua própria cópia da Order (sem compartilhamento),
// evitando race conditions durante o Scatter.
typedef struct {
    Order req; // Order enviada ao serviço (com o ativo a cotar em ativo1)
    Order res; // Order recebida de volta (enriquecida com o preço)
    int   ok;  // 1 = cotação obtida com sucesso, 0 = falha
} ScatterArg;

// thread_cotar: executada por cada thread do Scatter.
// Abre uma conexão TCP ao cotacao, envia a Order e armazena a resposta.
// Ao retornar, o Gather (pthread_join) pode ler s->res e s->ok.
void *thread_cotar(void *arg) {
    ScatterArg *s = (ScatterArg *)arg;
    s->ok = 0;
    int fd = conectar(PORT_COTACAO);
    if (fd < 0) return NULL;
    s->res = s->req;                         // copia a requisição
    if (trocar(fd, &s->res) == 0) s->ok = 1; // envia e recebe
    close(fd);
    return NULL;
}

// scatter_gather: implementa o padrão Scatter-Gather para cotação de 2 ativos.
//
// Problema: precisamos dos preços de 2 ativos. Se fizéssemos sequencialmente
// (cotacao(ativo1), depois cotacao(ativo2)), demoraríamos 2x o tempo de um round-trip.
//
// Solução Scatter-Gather:
//   SCATTER: criamos 2 threads simultâneas, cada uma abrindo sua própria
//            conexão TCP ao serviço de cotacao com um ativo diferente.
//   GATHER:  pthread_join() aguarda ambas terminarem.
//   MERGE:   consolidamos os dois preços na Order principal.
//
// Truque para usar a mesma struct Order:
//   Cada thread coloca o ativo a cotar em `ativo1` e zera `ativo2`.
//   O serviço de cotação preenche `preco1`. Ao final:
//     a1.res.preco1 = preço do ativo1 original
//     a2.res.preco1 = preço do ativo2 original
int scatter_gather(Order *order) {
    pthread_t t1, t2;
    ScatterArg a1, a2;

    // Prepara thread 1: cotacao do ativo1
    a1.req = *order;
    memset(a1.req.ativo2, 0, sizeof(a1.req.ativo2)); // ativo2 vazio

    // Prepara thread 2: cotacao do ativo2 — enviado no campo ativo1
    a2.req = *order;
    strncpy(a2.req.ativo1, order->ativo2, sizeof(a2.req.ativo1) - 1);
    memset(a2.req.ativo2, 0, sizeof(a2.req.ativo2));

    printf("[OPERACAO] order #%d — SCATTER: cotacoes de %s e %s em paralelo\n",
           order->order_id, order->ativo1, order->ativo2);

    // SCATTER: dispara as 2 threads
    pthread_create(&t1, NULL, thread_cotar, &a1);
    pthread_create(&t2, NULL, thread_cotar, &a2);

    // GATHER: aguarda ambas terminarem antes de prosseguir
    pthread_join(t1, NULL);
    pthread_join(t2, NULL);

    if (!a1.ok || !a2.ok) {
        printf("[OPERACAO] order #%d — GATHER falhou\n", order->order_id);
        return -1;
    }

    printf("[OPERACAO] order #%d — GATHER: cotacoes recebidas\n", order->order_id);

    // Consolida os resultados das 2 threads na Order principal
    order->preco1     = a1.res.preco1;       // preco do ativo1
    order->preco2     = a2.res.preco1;       // preco do ativo2 (estava em ativo1 da thread)
    order->ttl_ms     = a1.res.ttl_ms;       // TTL vem da primeira resposta
    order->ts_cotacao = a1.res.ts_cotacao;   // timestamp da cotação
    order->status     = STATUS_OK;
    return 0;
}

// ============================================================
// RETRY PATTERN
// ============================================================

// comprar: envia a Order ao serviço de compras e aplica o Retry Pattern.
//
// Fluxo:
//   1. Conecta ao serviço de compras (1 conexão TCP que fica aberta).
//   2. Envia a Order e aguarda resposta.
//   3. Se STATUS_OK  → sucesso, armazena recibo e retorna.
//   4. Se STATUS_BUSY → espera RETRY_SLEEP_US e reenvia NO MESMO SOCKET.
//      (O serviço mantém o socket aberto esperando o retry.)
//   5. Após MAX_RETRY falhas → desiste, fecha o socket.
//
// Por que reenvia no mesmo socket?
//   Evita o custo de TCP handshake a cada tentativa. O socket é uma
//   conexão estabelecida; basta escrever novamente nele.
//   O serviço compras.c tem um while(1) que aguarda esse reenvio.
StatusOp comprar(Order *order, const char *ativo, double preco,
                 struct timeval *t0, int *recibo_out)
{
    int fd = conectar(PORT_COMPRAS);
    if (fd < 0) return STATUS_FALHA;

    // Monta a requisição de compra para este ativo específico.
    // Copiamos toda a Order (para preservar os campos já preenchidos)
    // e sobrescrevemos ativo1 e preco1 com o ativo desta compra.
    Order req = *order;
    strncpy(req.ativo1, ativo, sizeof(req.ativo1) - 1);
    req.preco1 = preco;

    StatusOp res = STATUS_FALHA;

    for (int t = 1; t <= MAX_RETRY; t++) {
        // Verifica TTL antes de cada tentativa.
        // Não faz sentido retentar se a cotação já venceu.
        if (!ttl_ok(order, t0)) { res = STATUS_TTL_EXPIRADO; break; }

        printf("[OPERACAO] order #%d — tentativa %d/%d: compra %s @ %.2f\n",
               order->order_id, t, MAX_RETRY, ativo, preco);

        if (trocar(fd, &req) < 0) break; // erro de I/O — desiste

        if (req.status == STATUS_OK) {
            // Compra bem-sucedida: armazena o recibo gerado pelo serviço.
            *recibo_out = req.id_recibo1;
            res = STATUS_OK;
            break;
        } else if (req.status == STATUS_BUSY) {
            // Falha transitória: espera e reenvia no mesmo socket.
            printf("[OPERACAO] order #%d — BUSY, aguardando %dms...\n",
                   order->order_id, RETRY_SLEEP_US / 1000);
            usleep(RETRY_SLEEP_US);
            // O serviço compras.c está bloqueado em read() esperando nosso reenvio.
            // Na próxima iteração do for(), trocar() reenvia req pelo mesmo fd.
        } else {
            break; // STATUS_FALHA definitivo
        }
    }
    // Ao fechar o socket, o serviço de compras detecta EOF em read() e encerra.
    close(fd);
    return res;
}

// log_final: imprime o estado completo da Order ao final do processamento.
// Demonstra o Content Enricher: todos os campos foram preenchidos ao longo do fluxo.
void log_final(Order *o) {
    const char *s;
    switch (o->status) {
        case STATUS_OK:           s = "SUCESSO";      break;
        case STATUS_FALHA:        s = "FALHA";        break;
        case STATUS_TTL_EXPIRADO: s = "TTL_EXPIRADO"; break;
        default:                  s = "BUSY";         break;
    }
    // mutex garante que o log de uma ordem sai completo sem intercalar com outra
    pthread_mutex_lock(&log_mutex);
    printf("\n--- LOG order #%d ---\n", o->order_id);
    printf("ativos   : %s | %s\n",     o->ativo1, o->ativo2);
    printf("precos   : %.2f | %.2f\n", o->preco1, o->preco2);
    printf("ttl_ms   : %d\n",          o->ttl_ms);
    printf("score    : %d (%s)\n",     o->score_risco,
           o->risco_aprovado ? "APROVADO" : "REPROVADO");
    printf("recibos  : #%d | #%d\n",  o->id_recibo1, o->id_recibo2);
    printf("status   : %s\n\n",        s);
    pthread_mutex_unlock(&log_mutex);
}

// ============================================================
// PROCESS MANAGER — Thread principal de uma ordem
// ============================================================

// processar_ordem: executada por uma pthread para cada ordem do batch.
//
// Esta função é o Process Manager Hub-and-Spoke:
//   - Conhece o fluxo completo (cotacao → risco → compra1 → compra2).
//   - Coordena todos os serviços, mas não executa a lógica deles.
//   - Os serviços são "spokes" independentes; esta função é o "hub".
//
// O order_id é alocado na heap pelo main() para evitar race condition:
// se passássemos &i do for loop, todas as threads leriam o mesmo endereço.
void *processar_ordem(void *arg) {
    int order_id = *((int *)arg);
    free(arg); // libera a memória alocada pelo main()

    // [STEP 0] Inicializa a Order — Content Enricher começa vazio aqui.
    // Apenas os campos de responsabilidade do orquestrador são preenchidos.
    Order order;
    memset(&order, 0, sizeof(Order)); // zera todos os campos
    order.order_id = order_id;        // Correlation ID único
    strncpy(order.ativo1, ATIVO1_NOME, sizeof(order.ativo1) - 1);
    strncpy(order.ativo2, ATIVO2_NOME, sizeof(order.ativo2) - 1);

    printf("[OPERACAO] order #%d — iniciada\n", order_id);

    // [STEP 1+2] Scatter-Gather: cotação paralela dos 2 ativos.
    // Após esta chamada, order.preco1, order.preco2 e order.ttl_ms estão preenchidos.
    if (scatter_gather(&order) < 0) {
        order.status = STATUS_FALHA; log_final(&order); return NULL;
    }
    printf("[OPERACAO] order #%d — cotacao: %s=%.2f | %s=%.2f | TTL=%dms\n",
           order_id, order.ativo1, order.preco1,
           order.ativo2, order.preco2, order.ttl_ms);

    // Inicia o relógio do TTL.
    // O tempo começa a contar a partir do momento em que a cotação foi recebida.
    // O orquestrador é o único dono deste relógio — os serviços não sabem do TTL.
    struct timeval t0;
    gettimeofday(&t0, NULL);

    // [STEP 3] Valida TTL antes de enviar ao risco.
    // Mesmo que a cotação demore muito, não enviamos dados velhos ao risco.
    if (!ttl_ok(&order, &t0)) {
        order.status = STATUS_TTL_EXPIRADO; log_final(&order); return NULL;
    }

    // [STEP 4] Envia ao serviço de risco via TCP.
    // Após esta chamada, order.score_risco e order.risco_aprovado estão preenchidos.
    printf("[OPERACAO] order #%d — enviando ao risco\n", order_id);
    int fd = conectar(PORT_RISCO);
    if (fd < 0 || trocar(fd, &order) < 0) {
        order.status = STATUS_FALHA; log_final(&order); return NULL;
    }
    close(fd);

    // [STEP 5] Verifica aprovação de risco.
    // Se score_risco < SCORE_MINIMO, o risco.c terá devolvido STATUS_FALHA.
    if (!order.risco_aprovado) {
        printf("[OPERACAO] order #%d — reprovada pelo risco (score=%d)\n",
               order_id, order.score_risco);
        order.status = STATUS_FALHA; log_final(&order); return NULL;
    }

    // Valida TTL de novo — a análise de risco pode ter demorado muito.
    if (!ttl_ok(&order, &t0)) {
        order.status = STATUS_TTL_EXPIRADO; log_final(&order); return NULL;
    }

    // [STEP 6] Compra do ativo1 com Retry Pattern.
    // comprar() tenta até MAX_RETRY vezes, reusando o mesmo socket TCP.
    int recibo1 = 0;
    StatusOp r1 = comprar(&order, order.ativo1, order.preco1, &t0, &recibo1);
    if (r1 != STATUS_OK) {
        order.status = r1; log_final(&order); return NULL;
    }
    order.id_recibo1 = recibo1; // armazena recibo no campo correto da struct

    // [STEP 7] Valida TTL antes de comprar o segundo ativo.
    // Se a compra do ativo1 demorou muito (com retries), o TTL pode ter vencido.
    // Neste caso, a atomicidade exige que abortemos (simulando venda do ativo1).
    if (!ttl_ok(&order, &t0)) {
        printf("[OPERACAO] order #%d — TTL venceu apos compra de %s. Abortando.\n",
               order_id, order.ativo1);
        order.status = STATUS_TTL_EXPIRADO; log_final(&order); return NULL;
    }

    // [STEP 8] Compra do ativo2 com Retry Pattern.
    int recibo2 = 0;
    StatusOp r2 = comprar(&order, order.ativo2, order.preco2, &t0, &recibo2);
    if (r2 != STATUS_OK) {
        // Falha na segunda compra: como o ativo1 já foi comprado,
        // em um sistema real faríamos o rollback (venda do ativo1).
        printf("[OPERACAO] order #%d — falha em %s, simulando venda de %s\n",
               order_id, order.ativo2, order.ativo1);
        order.status = r2; log_final(&order); return NULL;
    }
    order.id_recibo2 = recibo2;

    // [STEP 9] Ordem concluída com sucesso.
    // Preenche o timestamp final da compra e imprime o log completo.
    clock_gettime(CLOCK_REALTIME, &order.ts_compra);
    order.status = STATUS_OK;
    printf("[OPERACAO] order #%d — CONCLUIDA COM SUCESSO\n", order_id);
    log_final(&order);
    return NULL;
}

// ============================================================
// MAIN — Lança o batch de N ordens em paralelo
// ============================================================

int main() {
    srand((unsigned)time(NULL));
    printf("[OPERACAO] iniciando batch de %d ordens em paralelo\n\n", BATCH_SIZE);

    // Cria BATCH_SIZE threads, cada uma processando uma ordem completa.
    // Todas as threads são lançadas antes de qualquer pthread_join(),
    // garantindo paralelismo real entre as ordens do batch.
    pthread_t threads[BATCH_SIZE];
    for (int i = 0; i < BATCH_SIZE; i++) {
        // Aloca o ID na heap para que cada thread tenha seu próprio ponteiro.
        // Se passássemos &i, todas as threads leriam o mesmo endereço de memória
        // e poderiam ver o valor de i já incrementado pelo loop (race condition).
        int *id = malloc(sizeof(int));
        *id = gerar_id(); // gera ID único de forma thread-safe
        pthread_create(&threads[i], NULL, processar_ordem, id);
    }

    // Aguarda todas as threads do batch terminarem antes de encerrar.
    for (int i = 0; i < BATCH_SIZE; i++)
        pthread_join(threads[i], NULL);

    printf("\n[OPERACAO] batch concluido.\n");
    return 0;
}
