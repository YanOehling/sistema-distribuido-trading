## Protótipo de Sistema de Trading Distribuído — INE5645 UFSC 2026.1

* Grupo E: Yan Oehling, Raiden Igarashi, Enzo Custodio.

## Descrição do Projeto
Este projeto é um protótipo de sistema de trading automatizado distribuído desenvolvido em linguagem C utilizando Sockets Berkeley nativos e concorrência com Pthreads. O sistema implementa um fluxo de ordens de compra, cada uma de 2 ativos, gerenciado pelo processo central Operacao, que integra outros 4 processos distribuídos independentes.

Padrões de projeto de sistemas distribuídos utilizados:
*   Process Manager (No processo principal "operacao.c")
*   Splitter-Aggregator (No processo intermediário "splitter-agg.c" que acessa a Cotacao)
*   Content Enricher (Aplicado em todos os microsserviços que tem contato com a Operacao)
*   Retry Pattern (Implementado no Splitter Agreggator ao fazer as cotacoes com o processo Cotacao)
*   Saga Pattern (Para lidar com compensação atômica em falhas de compra parcial)

## Compilação e Execução
A compilação e execução do projeto requerem um compilador GCC compatível com a biblioteca de Pthreads POSIX (sistemas Linux/WSL).

Execute no terminal pra compilar (gerando os arquivos compilados na pasta de saída `compilados/`):
```bash
make clean   // Remove compilados antigos
make         // Compila e gera os novos binários
```

Para o sistema funcionar, os quatro servidores devem estar rodando antes de iniciar a Operação. Abra terminais diferentes e execute cada processo:

```bash
./compilados/splitter_aggregator  // Porta padrão: 8001
./compilados/cotacao              // Porta padrão: 8002
./compilados/risco                // Porta padrão: 8003
./compilados/compras              // Porta padrão: 8004

./compilados/operacao             // Processo principal (Operação)
```

Ao iniciar o processo de Operação, digite no console o número de ordens paralelas que você queira disparar.

## Configuração e Testes de Cenários (config.h)
O comportamento do sistema (latências, taxas de sucesso, limite de TTL) é centralizado no arquivo `config.h`. Alterar estas variáveis permite simular diferentes condições de rede e testar a resiliência da aplicação.

Principais variáveis que podem ser ajustadas para teste:
* `_TAXA_SUCESSO`: Define a probabilidade (0 a 100%) de um serviço responder com sucesso. Reduza (ex: `COMPRAS_TAXA_SUCESSO 50`) para forçar erros randômicos na integração.
* `_LATENCIA_MIN_MS` e `_MAX_MS`: Simulam a demora na resposta (sleep) de um processo antes de devolver os dados.
* `COTACAO_TTL_MIN_MS` e `MAX_MS`: Definem o tempo de vida (validade) do preço cotado. Abaixe drasticamente este valor (ex: `1` a `5`) para forçar o cenário de "TTL Expirado" ao longo do fluxo.

**Importante:** Sempre que você modificar o arquivo `config.h`, lembre-se de rodar `make` novamente para que os novos valores sejam aplicados aos executáveis.
