# Sistema de Trading Distribuido — INE5645 UFSC 2026.1

**Grupo E:** Yan Oehling, Raiden Igarashi, Enzo Custodio

## Estrutura

```text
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

Os codigos nas pastas `cru/` e `comentado/` sao **identicos** byte a byte em suas lógicas de execução.

## Padroes Implementados

| Padrao | Onde | Referencia |
|---|---|---|
| Process Manager (Hub-and-Spoke) | `operacao.c` | [EIP Process Manager](https://www.enterpriseintegrationpatterns.com/patterns/messaging/ProcessManager.html) |
| Splitter-Aggregator (Scatter-Gather) | `operacao.c` → 2 threads paralelas → `cotacao.c` | [EIP Splitter](https://www.enterpriseintegrationpatterns.com/patterns/messaging/Sequencer.html) / [Aggregator](https://www.enterpriseintegrationpatterns.com/patterns/messaging/Aggregator.html) |
| Content Enricher | `cotacao.c`, `risco.c`, `compras.c` | [EIP Content Enricher](https://www.enterpriseintegrationpatterns.com/patterns/messaging/DataEnricher.html) |

## Fluxo (Process Manager Hub-and-Spoke)

```text
Usuario (trigger) → [operacao.c] ← Hub central
                         │
       ┌─────────────────┼──────────────────┐
       │                 │                  │
   [cotacao.c]       [risco.c]         [compras.c]
    (spoke)           (spoke)            (spoke)
```

Os spokes NAO se comunicam entre si. Tudo passa pelo hub (Process Manager). A concorrência para múltiplos clientes é tratada via `Pthreads` nativas em C (`pthread_create`). Funções menores foram inseridas inline para uma leitura acadêmica sequencial mais simples e próxima dos laboratórios da disciplina.

## Compilacao e Execucao

Para rodar os serviços, utilize um ambiente Linux (ou WSL), pois são utilizados Sockets Berkeley nativos da API POSIX.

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

As principais configurações simuladas do protótipo podem ser alteradas no topo dos arquivos correspondentes (`#define`).

| Constante | Arquivo | Padrao |
|---|---|---|
| `TAMANHO_BATCH` | `protocolo.h` | 4 ordens simultâneas |
| `TIMEOUT_SCATTER_MS` | `operacao.c` | 2000ms (timeout das threads de cotação) |
| `SCORE_MINIMO` | `risco.c` | 40 (probabilidade de passar) |
| `TTL_MIN_MS / TTL_MAX_MS` | `cotacao.c` | 250-600ms (validade do preço) |
| `LATENCIA_MIN_US / LATENCIA_MAX_US` | todos os .c | Varia (simula o delay de rede e processamento) |
