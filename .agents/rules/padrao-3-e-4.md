---
trigger: always_on
---

3 e 4 -  Padrão "Splitter-Agreggator (Scatter-Gather Determinístico)" (VER SUAS IMAGENS EM /anexos !): 
Descrição oficial (Splitter):
(https://www.enterpriseintegrationpatterns.com/patterns/messaging/Sequencer.html)
"Muitas mensagens que trafegam por uma solução de integração são compostas por múltiplos elementos. Por exemplo, um pedido feito por um cliente pode conter mais de um item. Conforme descrito na documentação do Roteador Baseado em Conteúdo , cada item pode precisar ser gerenciado por um sistema de estoque diferente. Portanto, precisamos encontrar uma abordagem para processar um pedido completo, mas tratar cada item individualmente.
Como podemos processar uma mensagem se ela contiver múltiplos elementos, cada um dos quais pode precisar ser processado de uma maneira diferente?
Utilize um divisor (Splitter) para decompor a mensagem composta em uma série de mensagens individuais, cada uma contendo dados relacionados a um item.
Utilize um Splitter que consuma uma mensagem contendo uma lista de elementos repetidos, cada um dos quais pode ser processado individualmente. O Splitter publica uma mensagem para cada elemento (ou subconjunto de elementos) da mensagem original.
"

Fonte Formal (Aggregator): Enterprise Integration Patterns (https://www.enterpriseintegrationpatterns.com/patterns/messaging/Aggregator.html)
"Um divisor é útil para dividir uma única mensagem em uma sequência de submensagens que podem ser processadas individualmente. Da mesma forma, uma lista de destinatários ou um canal de publicação/assinatura é útil para encaminhar uma mensagem de solicitação para vários destinatários em paralelo, a fim de obter várias respostas para escolher. Na maioria desses cenários, o processamento subsequente depende do processamento bem-sucedido das submensagens. Por exemplo, podemos querer selecionar a melhor oferta dentre várias respostas de fornecedores ou faturar o cliente por um pedido após todos os itens terem sido retirados do estoque.
Como podemos combinar os resultados de mensagens individuais, mas relacionadas, para que possam ser processadas como um todo?


Utilize um filtro com estado, um Agregador , para coletar e armazenar mensagens individuais até que um conjunto completo de mensagens relacionadas seja recebido. Em seguida, o Agregador publica uma única mensagem, destilada das mensagens individuais.

O Agregador é um filtro especial que recebe um fluxo de mensagens e identifica mensagens correlacionadas. Assim que um conjunto completo de mensagens é recebido (mais detalhes sobre como determinar quando um conjunto está "completo" abaixo), o Agregador coleta informações de cada mensagem correlacionada e publica uma única mensagem agregada no canal de saída para processamento posterior.

Ao projetar um agregador , precisamos especificar os seguintes itens:

Correlação - quais mensagens recebidas pertencem ao mesmo grupo?
Condição de Completude - quando estaremos prontos para publicar a mensagem com o resultado?
Algoritmo de agregação - como combinamos as mensagens recebidas em uma única mensagem de resultado?
Existem diversas estratégias para as condições de completude do agregador. As estratégias disponíveis dependem principalmente de sabermos ou não quantas mensagens esperar. O agregador pode saber o número de submensagens esperadas porque recebeu uma cópia da mensagem composta original ou porque cada mensagem individual contém a contagem total (como descrito no exemplo do divisor ). Dependendo do quanto o agregador sabe sobre o fluxo de mensagens, as estratégias mais comuns são as seguintes:

"Aguardar Tudo" Aguarde até que todas as respostas sejam recebidas. Este cenário é o mais provável no exemplo de pedido que discutimos anteriormente. Um pedido incompleto pode não ser significativo. Portanto, se nem todos os itens forem recebidos dentro de um determinado período de tempo limite, uma condição de erro deverá ser gerada pelo Agregador . Essa abordagem pode nos fornecer a melhor base para a tomada de decisões, mas também pode ser a mais lenta e frágil (além de precisarmos saber quantas mensagens esperar). Uma única mensagem ausente ou atrasada impedirá o processamento posterior de todo o agregado. Resolver essas condições de erro pode ser uma questão complexa em sistemas assíncronos fracamente acoplados, porque o fluxo assíncrono de mensagens dificulta a detecção confiável de condições de erro (quanto tempo devemos esperar antes que uma mensagem seja considerada "ausente"?). Uma maneira de lidar com mensagens ausentes é reenviar a mensagem. No entanto, essa abordagem exige que o Agregador conheça a origem da mensagem, o que pode introduzir dependências adicionais entre o Agregador e outros componentes.
"Tempo limite" Aguarda um período de tempo especificado por respostas e, em seguida, toma uma decisão avaliando as respostas recebidas dentro desse limite. Se nenhuma resposta for recebida, o sistema pode reportar uma exceção ou tentar novamente. Essa heurística é útil se as respostas recebidas forem pontuadas e apenas a mensagem (ou um pequeno número de mensagens) com a pontuação mais alta for utilizada. Essa abordagem é comum em cenários de "licitação"."

Como aplicar no nosso caso: Para obter as cotações de 2 ativos distintos de uma mesma ordem (ex: ETH/USDT e USD/BRL), o Orquestrador não deve fazer requisições sequenciais. Ele aplica o Splitter, dividindo a ordem em duas requisições independentes. Dispara ambas em paralelo (usando sockets simultâneos ou threads separadas) para o processo de Cotação. Assim que as duas respostas retornarem, o Orquestrador atua como Aggregator, mesclando os dois preços recebidos de volta em uma única struct para que a ordem continue seu fluxo. Isso atende perfeitamente aos princípios de Desempenho e Comunicação Eficiente. Comportamento do Aggregator (Aguardar Tudo com Timeout): > Na etapa do Gather/Aggregator, a estratégia a ser utilizada é a "Wait for All" combinada com Timeout. O Orquestrador precisa receber a resposta de todas as cotações solicitadas para aquela ordem. No entanto, para garantir a Comunicação Confiável e evitar deadlocks, o recebimento nos sockets (Aggregator) deve ter um tempo limite. Se o timeout estourar antes de receber todas as respostas do Splitter, a transação deve ser abortada com status de erro de rede, garantindo que o sistema não trave.