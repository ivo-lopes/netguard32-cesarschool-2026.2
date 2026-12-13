# NetGuard32 · guia da AV2

**Algoritmos e Estruturas de Dados · CESAR School · 2026.2**
Ivo Lopes da Silva Neto

## Pergunta do projeto

Em um minuto, quantas mensagens de serviço uma estação recebe, de quantas origens e com quais funções declaradas? O ESP32 também mede a própria conexão com o gateway, inclusive quando nenhum serviço se anuncia.

## Caminho de uma execução

```mermaid
flowchart TD
    USB["USB e inicialização"] --> STA{"Wi-Fi autorizado com IPv4?"}
    STA -->|Falha| FIM["Exibir estado final e aguardar reinício"]
    STA -->|Sim| TELA["Exibir conexão na placa"]
    TELA --> JANELA["Janela única de 60 s"]
    JANELA --> MDNS["Validar respostas mDNS e atualizar até 64 origens"]
    JANELA --> LINK["Amostrar RSSI e medir RTT até o gateway"]
    MDNS --> FECHAR["Concluir ou registrar interrupção"]
    LINK --> FECHAR
    FECHAR --> RESUMO["Zerar chaves, congelar dados e mostrar resumo"]
    RESUMO --> PRONTO{"JSON válido, Wi-Fi, SMTP, tela e Boot disponíveis?"}
    PRONTO -->|Não| FIM
    PRONTO -->|Sim| BOTAO{"Operador conferiu e segurou Boot por 2 s?"}
    BOTAO -->|Toque ou 30 s| FIM
    BOTAO -->|Sim| SMTP["Sincronizar relógio, validar TLS e tentar um envio"]
    SMTP --> FIM
```

## Onde conferir cada requisito

| Item | Implementação | Evidência ou forma de verificar |
|---|---|---|
| Contexto, autor, ambiente e uso | [README](../README.md) e [PlatformIO](../platformio.ini) | Compilação com e sem configuração local. |
| Montagem, interface e botões | [Adaptador da AM-032](../src/board.cpp) | [Diagrama e verificações de bancada](conexoes.md), incluindo pendências de identificação. |
| Uma rede autorizada e um ciclo | [Entrada do programa](../src/main.cpp) e [estação](../src/station.cpp) | O fluxo termina depois da decisão. Reiniciar cria uma janela independente. |
| Critérios de aceitação de mensagens | [Leitor mDNS](../src/mdns.cpp) | A função `parser` em [test.cpp](../tests/test.cpp) exercita perguntas, despedidas, compressão, truncamentos e registros válidos. |
| Vetor, busca e atualização por origem | [Tipos](../include/netguard.hpp) e [algoritmos](../src/netguard.cpp) | A sequência A, A, B abaixo e o teste de capacidade conferem ordem, repetições e conservação dos totais. |
| Diagnóstico da estação | [Amostragem](../src/station.cpp) e [estatísticas](../src/netguard.cpp) | `checksLink` simula respostas, silêncio, indisponibilidade e perda parcial. Validação da nova tela em bancada pendente. |
| Consentimento | [Interface](../src/panel.cpp) e [máquina de estados](../src/netguard.cpp) | `button` e `prompt` verificam soltura, trepidação, expiração, cancelamento, falha e uma única autorização. |
| JSON, privacidade e envio | [Serialização](../src/report.cpp), [MIME e SMTP](../src/mail.cpp), [relógio e TLS](../src/transport.cpp) | [Leitor independente](../tests/run.py) recupera 64 objetos. A versão anterior entregou um anexo real sem anúncios. |
| Comunicação do trabalho | [Artigo para Hackster.io](hackster.md), [roteiro](roteiro.md) e [exemplo fictício](netguard32.json) | Textos prontos para apresentação. A gravação do vídeo e a publicação do artigo ficam a cargo do autor. |

## Decisão de estrutura de dados

Cada posição do vetor `origins` reúne instantes, contagem de mensagens, bytes e categorias de uma origem. O vetor paralelo `keys_` contém a chave de agrupamento temporária. Os índices dos dois vetores correspondem entre si. A posição mais um gera o ID local. Ao finalizar, o programa zera as chaves e mantém os agregados em RAM até o fim do ciclo.

A capacidade de 64 torna o custo da busca previsível e dispensa alocação dinâmica por mensagem. A ordem de inserção já é a ordem da primeira observação. Para categorias, cada bit representa uma função reconhecida. A operação OU preserva as anteriores sem criar duplicatas.

```text
para cada mensagem válida dentro da janela
    incrementar total de mensagens
    procurar a origem nas k posições ocupadas
    se a origem for nova
        se k for 64
            incrementar mensagens sem registro
            continuar para a próxima mensagem
        gravar chave e instante inicial na posição k
        ocupar a posição e incrementar k
    atualizar instante final, mensagens, bytes e categorias na posição localizada
```

A busca faz uma comparação no melhor caso com o vetor ocupado e até **k** no pior. A atualização após localizar a posição custa **O(1)**. Para **m** mensagens já validadas, a agregação custa **O(m · k)** no pior caso, com **k ≤ 64**. O custo da leitura dos datagramas é separado da busca. A serialização percorre os registros e as amostras em ordem. O espaço reservado para registros e chaves é fixo, mesmo se o volume de tráfego aumentar.

## Teste de mesa com A, A, B

A e B representam origens fictícias. O segundo datagrama anuncia duas funções. Cada datagrama aceito soma uma mensagem.

| Instante | Entrada | Busca e ação | Estado após processar |
|---|---|---|---|
| 2.000 ms | A, impressão | Vetor vazio, inserir no índice 0 | D001 × 1 |
| 42.000 ms | A, impressão e mídia | Encontrada no índice 0, atualizar | D001 × 2 |
| 42.500 ms | B, categoria desconhecida | Percorrer a posição 0, inserir no índice 1 | D001 × 2, D002 × 1 |

Aos 60.000 ms, D001 soma 133 bytes. Seu intervalo observado é 42.000 − 2.000 = 40.000 ms. Como há dois eventos, existe um único intervalo e a média também vale 40.000 ms. Desde a última observação passaram 18.000 ms. D002 soma 48 bytes, tem duração observada zero e média `null`, pois só houve um evento.

O mesmo [exemplo](netguard32.json) contém 60 leituras de sinal e 28 respostas em 30 tentativas ao gateway. A fração sem resposta é 2 ÷ 30, ou 6,7% com uma casa decimal. As respostas ICMP não alteram o vetor de origens.

## Como verificar sem depender do tráfego da sala

Na raiz, execute `python3 tests/run.py` com Python 3 e G++ disponíveis. O teste produz datagramas em memória e usa um servidor SMTP simulado. Não envia tráfego. O arquivo de exemplo é comparado com o JSON produzido pelo código C++.

- **Capacidade** — 64 origens registradas, 66 mensagens associadas e 3 sem espaço. A soma é 69. As três mensagens excedentes podem incluir repetições. Por isso a tela indica “64+”.
- **Integridade** — a quantidade de objetos coincide com `origens_registradas`. A serialização recusa uma soma inconsistente antes do envio. O anexo de 18.407 bytes é decodificado e comparado integralmente.
- **Janela silenciosa** — a coleta pode terminar com zero anúncios e ainda ter respostas do gateway. Uma falha anterior ao início deixa as métricas indisponíveis em `null`. Uma queda posterior preserva as observações até a interrupção.
- **Consentimento** — o teste mantém Boot pressionado antes do pedido, simula trepidação e verifica que a autorização só ocorre uma vez após soltura e nova pressão contínua.

Em bancada, mostre as telas que realmente aparecerem. Se usar o exemplo da suíte, identifique-o como simulação. O total de clientes associados ao ponto de acesso e a identidade física de cada origem permanecem desconhecidos.
