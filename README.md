# Sistema de Trading Distribuido — INE5645 UFSC 2026/1

**Grupo E:** Yan · Raiden · Enzo Custodio

## Estrutura

```
├── cru/                  ← codigo limpo para apresentacao (comentarios minimos)
│   ├── protocolo.h       ← struct Order compartilhada + defines
│   ├── cotacao.c         ← servico de cotacao (porta 8001)
│   ├── risco.c           ← servico de risco (porta 8002)
│   ├── compras.c         ← servico de compras (porta 8003)
│   ├── operacao.c        ← orquestrador / Process Manager
│   └── Makefile
└── comentado/            ← mesmo codigo com comentarios didaticos detalhados
    ├── (mesmos arquivos)
    └── Makefile
```

Os codigos nas pastas `cru/` e `comentado/` sao **identicos** — apenas os comentarios diferem.

## Padroes Implementados

| Padrao | Onde | Referencia |
|---|---|---|
| Process Manager (Hub-and-Spoke) | `operacao.c` | [EIP](https://www.enterpriseintegrationpatterns.com/patterns/messaging/ProcessManager.html) |
| Splitter-Aggregator (Scatter-Gather) | `operacao.c` → 2 threads paralelas → `cotacao.c` | [EIP Splitter](https://www.enterpriseintegrationpatterns.com/patterns/messaging/Sequencer.html) / [Aggregator](https://www.enterpriseintegrationpatterns.com/patterns/messaging/Aggregator.html) |
| Retry Pattern | `operacao.c` → `compras.c` (ate 3 tentativas) | [MS Cloud Patterns](https://learn.microsoft.com/en-us/azure/architecture/patterns/retry) |
| Content Enricher | `cotacao.c`, `risco.c`, `compras.c` | [EIP](https://www.enterpriseintegrationpatterns.com/patterns/messaging/DataEnricher.html) |

## Fluxo (Process Manager Hub-and-Spoke)

```
Usuario (trigger) → [operacao.c] ← Hub central
                         │
       ┌─────────────────┼──────────────────┐
       │                 │                  │
   [cotacao.c]       [risco.c]         [compras.c]
    (spoke)           (spoke)            (spoke)
```

Os spokes NAO se comunicam entre si. Tudo passa pelo hub.

## Compilacao e Execucao

```bash
cd cru/   # ou cd comentado/
make

# Terminal 1
./cotacao

# Terminal 2
./risco

# Terminal 3
./compras

# Terminal 4
./operacao
```

## Configuracoes

| Constante | Arquivo | Padrao |
|---|---|---|
| `TAMANHO_BATCH` | `protocolo.h` | 4 |
| `MAX_TENTATIVAS` | `operacao.c` | 3 |
| `INTERVALO_RETRY_US` | `operacao.c` | 200ms |
| `TIMEOUT_SCATTER_MS` | `operacao.c` | 2000ms |
| `CHANCE_BUSY` | `compras.c` | 30% |
| `SCORE_MINIMO` | `risco.c` | 40 |
| `TTL_MIN_MS / TTL_MAX_MS` | `cotacao.c` | 250-600ms |
| `LATENCIA_*_US` | todos os .c | varia |
