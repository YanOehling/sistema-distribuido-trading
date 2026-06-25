# Sistema de Operações de Mercado — Protótipo Distribuído

**INE5645 — Programação Paralela e Distribuída — UFSC 2026/1**  
**Grupo E:** Yan · Raiden · Enzo Custódio

---

## Visão Geral da Arquitetura

```
                        ┌──────────────┐
                        │  operacao    │  ← Process Manager (Hub)
                        │  (orquestrador)│
                        └──────┬───────┘
                               │ pthreads (N ordens em paralelo)
              ┌────────────────┼────────────────┐
              │                │                │
        Thread #1         Thread #2        Thread #N
              │                │                │
   ┌──────────▼────────────────▼────────────────▼──────────┐
   │                   SCATTER-GATHER                       │
   │  ┌─────────────┐              ┌─────────────┐          │
   │  │  cotacao    │◄─────TCP────►│  cotacao    │          │
   │  │  (ETH/USDT) │              │  (USD/BRL)  │          │
   │  └─────────────┘              └─────────────┘          │
   └───────────────────────────────────────────────────────┘
              │
   ┌──────────▼───────────┐
   │       risco          │  ← Análise de risco (Score 0-100)
   └──────────┬───────────┘
              │
   ┌──────────▼───────────┐
   │      compras         │  ← Retry Pattern (30% BUSY chance)
   │   (ativo1, depois    │    até 3 tentativas por ativo
   │    ativo2)           │
   └──────────────────────┘
```

### Padrões de Integração Implementados

| Padrão | Onde | Referência |
|---|---|---|
| **Process Manager** | `operacao.c` — Orquestrador Hub-and-Spoke | [EIP Process Manager](https://www.enterpriseintegrationpatterns.com/patterns/messaging/ProcessManager.html) |
| **Scatter-Gather** | `operacao.c` → 2 threads paralelas para `cotacao` | [EIP Scatter-Gather](https://www.enterpriseintegrationpatterns.com/patterns/messaging/BroadcastAggregate.html) |
| **Retry Pattern** | `operacao.c` → `compras.c` (até 3 tentativas) | [MS Cloud Design Patterns](https://learn.microsoft.com/en-us/azure/architecture/patterns/retry) |
| **Content Enricher** | `cotacao.c`, `risco.c`, `compras.c` | [EIP Content Enricher](https://www.enterpriseintegrationpatterns.com/patterns/messaging/DataEnricher.html) |

---

## Pré-requisitos

- Linux (Ubuntu/Debian recomendado)
- GCC com suporte a C11
- pthreads (geralmente incluído no GCC do Linux)

```bash
# Ubuntu/Debian
sudo apt update && sudo apt install gcc make
```

---

## Compilação

```bash
# No diretório do projeto
make

# Resultado: 4 binários gerados
# ./cotacao  ./risco  ./compras  ./operacao
```

---

## Execução

Os serviços devem ser iniciados **em 4 terminais separados**, na ordem abaixo:

### Terminal 1 — Serviço de Cotação
```bash
./cotacao
# Saída esperada:
# [COTACAO] Servico iniciado na porta 8001. Aguardando requisicoes...
```

### Terminal 2 — Serviço de Análise de Risco
```bash
./risco
# Saída esperada:
# [RISCO] Servico iniciado na porta 8002. Aguardando requisicoes...
```

### Terminal 3 — Serviço de Compras
```bash
./compras
# Saída esperada:
# [COMPRAS] Servico iniciado na porta 8003. Aguardando requisicoes...
```

### Terminal 4 — Orquestrador (inicia o batch)
```bash
./operacao
```

---

## Fluxo de Execução Detalhado

1. **`operacao`** gera `BATCH_SIZE` (4) ordens, cada uma com `order_id` único (Correlation ID).
2. **N threads** iniciam em paralelo, uma por ordem.
3. Cada thread executa:
   1. **SCATTER**: dispara 2 sub-threads TCP ao `cotacao` — uma para `ETH/USDT`, outra para `USD/BRL`.
   2. **GATHER**: aguarda as 2 respostas e consolida preços na `Order`.
   3. **TTL check**: verifica se o tempo da cotação ainda é válido.
   4. Envia ao `risco` via TCP; recebe `score_risco` e `risco_aprovado`.
   5. **TTL check** novamente.
   6. **RETRY LOOP** para `ETH/USDT`: conecta ao `compras`, reenvia até 3x se `STATUS_BUSY`.
   7. **TTL check**.
   8. **RETRY LOOP** para `USD/BRL`: idem.
   9. Imprime log final com a struct completamente enriquecida.

---

## Estrutura de Arquivos

```
.
├── protocolo.h   # Header compartilhado: struct Order, constantes, portas
├── cotacao.c     # Serviço de cotação de ativos (porta 8001)
├── risco.c       # Serviço de análise de risco (porta 8002)
├── compras.c     # Serviço de execução de compras (porta 8003)
├── operacao.c    # Orquestrador — Process Manager (cliente)
├── Makefile      # Compilação de todos os binários
└── README.md     # Este arquivo
```

---

## Configuração (constantes em `protocolo.h` e nos `.c`)

| Constante | Arquivo | Descrição | Padrão |
|---|---|---|---|
| `BATCH_SIZE` | `protocolo.h` | Ordens em paralelo | `4` |
| `ATIVO1_NOME` | `protocolo.h` | Primeiro ativo | `"ETH/USDT"` |
| `ATIVO2_NOME` | `protocolo.h` | Segundo ativo | `"USD/BRL"` |
| `MAX_RETRY` | `operacao.c` | Tentativas de compra | `3` |
| `RETRY_SLEEP_US` | `operacao.c` | Intervalo entre retries | `200ms` |
| `PROB_BUSY_PERCENT` | `compras.c` | % de falhas transitórias | `30%` |
| `RISCO_MIN_APROVACAO` | `risco.c` | Score mínimo aprovado | `40` |
| `TTL_MIN_MS / TTL_MAX_MS` | `cotacao.c` | Faixa do TTL da cotação | `250-600ms` |

---

## Exemplo de Saída

```
╔══════════════════════════════════════════════════════╗
║  LOG FINAL — Order #2                               ║
╠══════════════════════════════════════════════════════╣
║  Ativos          : ETH/USDT    | USD/BRL             ║
║  Preços          :    1287.43  |       4.93          ║
║  TTL (ms)        : 380                               ║
║  Ts. Cotação     : 22:45:31                          ║
║  Score Risco     : 72   (APROVADO)                   ║
║  Recibo Ativo1   : #1001                             ║
║  Recibo Ativo2   : #1002                             ║
║  Ts. Compra      : 22:45:32                          ║
║  Status Final    : SUCESSO                           ║
╚══════════════════════════════════════════════════════╝
```

---

## Limpeza

```bash
make clean
```
