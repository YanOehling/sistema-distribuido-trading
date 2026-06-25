---
trigger: always_on
---

Você deverá implementar um protótipo de sistema de operação em mercado (trading) automatizado, simulando o fluxo de compras (com dois ativos) a partir de dados recebidos de sistemas de cotação e análise de risco. O sistema de operação deve ser configurável a fim de permitir o processamento de até N ordens de compra, realizando as quatro integrações a processos independentes (cotação, análise, compra ativo 1, compra ativo 2) de forma confiável e atômica. Deve-se assumir que a cotação dos pares possui um tempo limite de vida (TTL), onde em caso excedido antes e depois de cada integração, deve-se abortar a operação de compra dos ativos. Uma falha na compra de qualquer ativo também deve resultar no cancelamento da operação. Como exemplo, considere os seguinte rastro de execução válido:

Exemplo 1: Compras efetuadas com sucesso:
1. Sistema de operação gera a ordem de compra dos mercados ETH/USDT (Ethereum/Tether) e USD/BRL (Dólar americano/Real);
2. Sistema de operação realiza uma requisição ao sistema de cotação informando os dois ativos, e recebe as cotações ETH/USDT: $1,300.00 e USD/BRL $5.00 com um TTL de 300ms;
3. Sistema de operação envia os dados recebidos ao sistema de risco, que decide por prosseguir com a operação após um tempo de processamento (latência) aleatório;
4. Sistema de operação envia a requisição de compra do par ETH/USDT ao sistema de compras, que a realiza com sucesso;
5. Sistema de operação envia a requisição de compra do par USD/BRL ao sistema de compras, que a realiza com sucesso.

Exemplo 2: Falha na compra do segundo ativo:
1. Sistema de operação gera a ordem de compra dos mercados ETH/USDT e USD/BRL;
2. Sistema de operação realiza uma requisição ao sistema de cotação informando os dois ativos, e recebe as cotações ETH/USDT: $1,250.00 e USD/BRL $4.90 com um
TTL de 400ms;
3. Sistema de operação envia os dados recebidos ao sistema de risco, que decide por prosseguir com a operação após um tempo de processamento (latência) aleatório;
4. Sistema de operação envia a requisição de compra do par ETH/USDT ao sistema de compras, que a realiza com sucesso;
5. Sistema de operação envia a requisição de compra do par USD/BRL ao sistema de compras, que falha;
6. Sistema de operação aborta a operação realizando a venda do ativo ETH/USDT.

Como requisito de implementação, é necessário que cada sistema possua uma taxa de sucesso e tempo de processamento (sleep) configuráveis, a fim de modelar diferentes cenários de falha e lentidão na integração.

Você deve implementar os quatro processos (sistemas de operação, cotação, risco e
compra) em processos distribuídos independentes, utilizando os padrões de projeto de comunicação documentados nas suas outras regras de agente;


