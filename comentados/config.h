// Grupo E — Yan Oehling, Raiden Igarashi, Enzo Custodio - INE5645 2026.1

// O comando #ifndef (if not defined) e #define abaixo são uma proteção padrão do C chamada "Include Guard".
// Eles garantem que o conteúdo deste arquivo seja incluído apenas uma vez durante a compilação, 
// mesmo que vários outros arquivos façam #include "config.h". Sem isso, teríamos erros de redefinição de variáveis.
#ifndef CONFIG_H_H
#define CONFIG_H_H

// A biblioteca <time.h> é importada pois precisamos da estrutura 'timespec'.
// Ela nos permite registrar o momento exato (timestamp) de quando a cotação foi feita e da compra.
// Isso é essencial para calcularmos se o tempo limite (TTL - Time to Live) expirou.
#include <time.h>

// ==============================================================================
// === CONFIGURAÇÕES GERAIS DO SISTEMA (Painel de Controle)                   ===
// ==============================================================================
// Todas as constantes essenciais que controlam o comportamento dos processos
// estão definidas aqui. Se você precisar ajustar as taxas de falha, latências
// ou portas dos processos, é só mudar aqui e recompilar!

// ------------------------------------------------------------------------------
// 1. Configuração de Rede (Comunicação)
// ------------------------------------------------------------------------------
// IP onde os serviços rodam. "127.0.0.1" significa a própria máquina (localhost).
#define IP_SERVIDOR                     "127.0.0.1"

// Cada processo servidor fica "ouvindo" em uma porta diferente para receber conexões.
#define PORTA_SPLITTER_AGGREGATOR       8001
#define PORTA_COTACAO                   8002
#define PORTA_RISCO                     8003
#define PORTA_COMPRAS                   8004

// ------------------------------------------------------------------------------
// 2. Serviço de Operação (Process Manager)
// ------------------------------------------------------------------------------
// Se uma comunicação levar mais tempo que isso, o orquestrador aborta.
#define TIMEOUT_SISTEMA_MS              2000

// ------------------------------------------------------------------------------
// 3. Serviço de Cotação
// ------------------------------------------------------------------------------
// O Splitter-Aggregator usa o Padrão "Retry com Backoff Exponencial".
// Se a comunicação falhar, ele tenta de novo no máximo COTACAO_MAX_TENTATIVAS vezes.
#define COTACAO_MAX_TENTATIVAS          3
// O tempo de espera entre as tentativas dobra a cada falha (começa em 200ms).
#define COTACAO_BACKOFF_BASE_MS         200

// Simula o tempo que o serviço leva para calcular e devolver a cotação (latência de rede).
#define COTACAO_LATENCIA_MIN_MS         100
#define COTACAO_LATENCIA_MAX_MS         300

// Tempo de validade (Time-to-Live) das cotações. Se a compra não for 
// finalizada dentro desse tempo, ela é cancelada por estar com "preço defasado".
#define COTACAO_TTL_MIN_MS              3000
#define COTACAO_TTL_MAX_MS              5000

// Define a confiabilidade deste serviço (ex: 80% das requisições dão sucesso, 20% falham de propósito para testes).
#define COTACAO_TAXA_SUCESSO            80 

// ------------------------------------------------------------------------------
// 4. Serviço de Risco
// ------------------------------------------------------------------------------
#define RISCO_LATENCIA_MIN_MS           100
#define RISCO_LATENCIA_MAX_MS           300
#define RISCO_TAXA_SUCESSO              85 
#define RISCO_SCORE_MINIMO              30 // Score (de 0 a 100) mínimo para o risco ser aprovado.

// ------------------------------------------------------------------------------
// 5. Serviço de Compras
// ------------------------------------------------------------------------------
#define COMPRAS_LATENCIA_MIN_MS         100
#define COMPRAS_LATENCIA_MAX_MS         300
#define COMPRAS_TAXA_SUCESSO            80 


// ==============================================================================
// === ESTRUTURAS DE DADOS (Mensagens Trocadas)                               ===
// ==============================================================================

// Lista de possíveis status de uma ordem durante o seu ciclo de vida.
typedef enum {
    STATUS_OK = 0,
    STATUS_FALHA = 1,
    STATUS_TTL_EXPIRADO = 2,
    STATUS_FALHA_COTACAO = 3,
    STATUS_FALHA_RISCO = 4,
    STATUS_REPROVADO_RISCO = 5,
    STATUS_FALHA_COMPRAS = 6
} StatusOperacao;

// ------------------------------------------------------------------------------
// MENSAGEM DO PADRÃO SPLITTER-AGGREGATOR
// ------------------------------------------------------------------------------
// Quando o Orquestrador pede cotação de dois ativos, o componente "Splitter"
// divide esse pedido em duas mensagens independentes do tipo abaixo.
// Elas são enviadas ao serviço de Cotação, que responde com os preços.
// Depois, o componente "Aggregator" junta os dois preços e devolve ao orquestrador.
typedef struct {
    int id_correlacao;        // Identificador para ligar a resposta à requisição correta
    char ativo[16];           // Nome da moeda/ativo, ex: "ETH/USDT"
    double preco;             // Preço calculado pelo serviço
    int ttl_ms;               // Tempo de vida (validade do preço)
    struct timespec timestamp;// Momento em que foi calculada
    int status;               // Indica se houve erro na cotação desse ativo específico
} MensagemCotacao;


// ------------------------------------------------------------------------------
// MENSAGEM DO PADRÃO PROCESS MANAGER e CONTENT ENRICHER
// ------------------------------------------------------------------------------
// Esta é a estrutura central (a "Ordem de Compra") que transita pelo sistema.
// Padrão Content Enricher: Ela nasce vazia (somente com os nomes dos ativos e ID) no Orquestrador.
// Quando passa pela Cotação, ganha os preços.
// Quando passa pelo Risco, ganha o Score.
// Quando passa pelas Compras, ganha o número dos recibos.
typedef struct {
    int id_ordem;       // ID único gerado pela Operação no momento da criação

    char ativo1[16];    // Nome do primeiro ativo solicitado (ex: "ETH/USDT")
    char ativo2[16];    // Nome do segundo ativo solicitado (ex: "USD/BRL")

    // Campos enriquecidos pelo serviço de Cotação (via Splitter-Aggregator):
    double preco1;      // Preço cotado para o ativo1
    double preco2;      // Preço cotado para o ativo2
    int ttl_ms;         // O menor tempo de vida recebido entre as duas cotações
    struct timespec timestamp_cotacao; // Momento da menor cotação gerada

    // Campos enriquecidos pelo serviço de Risco:
    int score_risco;    // Pontuação de risco calculada
    int risco_aprovado; // 1 = Compra segura, 0 = Compra perigosa (reprovado)

    // Campos enriquecidos pelo serviço de Compras:
    int id_recibo1;     // Número do recibo emitido na compra do ativo1
    int id_recibo2;     // Número do recibo emitido na compra do ativo2
    struct timespec timestamp_compra; // Momento exato em que as compras foram finalizadas

    StatusOperacao status;    // Registra se houve falha em alguma etapa do fluxo
} OrdemCompra;

#endif

