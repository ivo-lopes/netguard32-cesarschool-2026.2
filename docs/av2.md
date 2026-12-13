# NetGuard32 · guia da AV2

**Algoritmos e Estruturas de Dados · CESAR School · 2026.2**
Ivo Lopes da Silva Neto

## Pergunta do projeto

Em um único ciclo Wi-Fi, quantos serviços se anunciam passivamente em 60 s, como se comporta o enlace até o gateway e quais hosts e portas TCP estão ativos na sub-rede local?

## Caminho de uma execução

```mermaid
flowchart TD
    USB["USB e inicialização"] --> STA{"Wi-Fi autorizado com IPv4?"}
    STA -->|Falha| FIM["Exibir estado final e aguardar reinício"]
    STA -->|Sim| TELA["Exibir conexão na placa"]
    TELA --> JANELA["Janela passiva de 60 s"]
    JANELA --> MDNS["Validar respostas mDNS e atualizar até 64 origens"]
    JANELA --> LINK["Amostrar RSSI e medir RTT até o gateway"]
    MDNS --> SCAN["Varredura ativa de IPs (ICMP + ARP) e portas TCP"]
    LINK --> SCAN
    SCAN --> SERIAL["Imprimir resumo com IPs e portas na serial"]
    SERIAL --> RESUMO["Exibir resumos no OLED (mDNS, enlace, varredura, hosts)"]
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
| Contexto, autor, ambiente e uso | [README](../README.md) e [PlatformIO](../platformio.ini) | Compilação com e sem configuração local (`sdkconfig.defaults` com 16 sockets, 32 PCBs TCP, `SO_LINGER` e pilha de 20 KiB). |
| Montagem, interface e botões | [Adaptador da AM-032](../src/board.cpp) | [Diagrama e verificações de bancada](conexoes.md), incluindo ensaio completo na placa em `COM5`. |
| Uma rede autorizada e um ciclo | [Entrada do programa](../src/main.cpp) e [estação](../src/station.cpp) | O fluxo termina depois da decisão. Reiniciar cria um ciclo independente. |
| Critérios de aceitação de mensagens | [Leitor mDNS](../src/mdns.cpp) | A função `parser` em [test.cpp](../tests/test.cpp) exercita perguntas, despedidas, compressão, truncamentos e registros válidos. |
| Vetor, busca e atualização mDNS | [Tipos](../include/netguard.hpp) e [algoritmos](../src/netguard.cpp) | A sequência A, A, B e o teste de capacidade conferem ordem temporal, IPv4 real e conservação dos totais. |
| Diagnóstico da estação | [Amostragem](../src/station.cpp) e [estatísticas](../src/netguard.cpp) | `checksLink` simula respostas, silêncio, indisponibilidade e perda parcial. |
| Varredura ativa de IPs e portas | [Motor de varredura](../src/scanner.cpp), [planejamento/busca](../src/netguard.cpp) e [ARP/rede](../src/station.cpp) | `planSubnet`, `normalizePorts`, `portService`, lote ICMP/ARP (`arpSafeBatch = 6`) e TCP não bloqueante com `select()`/`SO_LINGER`. Validado em `checksScan` e em bancada na AM-032. |
| Consentimento | [Interface](../src/panel.cpp) e [máquina de estados](../src/netguard.cpp) | `button` e `prompt` verificam soltura, trepidação, expiração, cancelamento, falha e uma única autorização. |
| JSON e envio | [Serialização](../src/report.cpp), [MIME e SMTP](../src/mail.cpp), [relógio e TLS](../src/transport.cpp) | [Leitor independente](../tests/run.py) recupera 64 origens mDNS e 64 hosts × 20 portas TCP; placa em bancada entregou anexo real após varredura. |
| Comunicação do trabalho | [Artigo para Hackster.io](hackster.md), [roteiro](roteiro.md) e [exemplo fictício](netguard32.json) | Textos prontos para apresentação. |

## Decisão de estrutura de dados

O NetGuard32 emprega duas estratégias complementares em vetores de capacidade fixa, sem alocação dinâmica por pacote ou host:

1. **Origens mDNS (`origins[64]`):** vetor mantido na **ordem da primeira observação** (IDs `D001` a `D064` com seu `ipv4` real). A busca linear custa **O(k)** (`k ≤ 64`) e a atualização em posição localizada custa **O(1)**. Para **m** mensagens válidas, a agregação custa **O(m · k)**.
2. **Varredura ativa (`scan.hosts[64]` e `openPorts[24]`):** como a sondagem ICMP, ARP, TCP e a importação mDNS podem descobrir hosts e portas fora de ordem, os dois vetores são mantidos **ordenados por chave crescente** (IPv4 em `hosts` e número da porta em `openPorts` e `configuredPorts`):
   - A localização usa **busca binária** (`lowerBoundHost` em **O(log h)**, `h ≤ 64`; `lowerBoundPort` em **O(log p)**, `p ≤ 24`).
   - A inserção de novo elemento desloca o sufixo em **O(h)** ou **O(p)**, preservando o vetor ordenado sem ponteiros, árvores ou heap dinâmico.
   - A normalização das portas configuradas (`normalizePorts`) remove zeros e duplicatas em **O(p²)** na inicialização (`p ≤ 24`), e a tradução de porta para nome de serviço (`portService`) usa **busca binária O(log S)** sobre a tabela estática ordenada `knownServices`.

```text
para cada alvo (IP ou porta) descoberto na varredura
    localizar posição por busca binária no vetor ordenado
    se já existir na posição
        mesclar flags de descoberta / menor RTT em O(1)
    senão se vetor estiver cheio (h == 64)
        incrementar hosts_sem_registro e retornar
    senão
        deslocar sufixo à direita e inserir mantendo a ordenação
```

## Teste de mesa com A, A, B e varredura /24

A e B representam origens fictícias em `192.0.2.0/24` (`192.0.2.1` e `192.0.2.2`). O segundo datagrama anuncia duas funções. Cada datagrama aceito soma uma mensagem.

| Instante | Entrada | Busca e ação | Estado após processar |
|---|---|---|---|
| 2.000 ms | `192.0.2.1`, impressão | Vetor vazio, inserir no índice 0 | D001 (`192.0.2.1`) × 1 |
| 42.000 ms | `192.0.2.1`, impressão e mídia | Encontrada no índice 0, atualizar | D001 (`192.0.2.1`) × 2 |
| 42.500 ms | `192.0.2.2`, categoria desconhecida | Percorrer posição 0, inserir no índice 1 | D001 × 2, D002 (`192.0.2.2`) × 1 |

Aos 60.000 ms, o [exemplo](netguard32.json) também registra 60 leituras de sinal, 28/30 respostas do gateway (perda de 6,7%) e a varredura ativa subsequente dos 253 IPs da sub-rede (`192.0.2.1–192.0.2.254`, excluindo `192.0.2.200`), encontrando 4 hosts ativos ordenados e 6 portas TCP abertas:
- `192.0.2.1` (`icmp, arp, tcp, mdns`, RTT 2 ms): portas `80/http`, `631/ipp`, `9100/jetdirect`
- `192.0.2.2` (`arp, mdns`, sem resposta ICMP): nenhuma porta aberta monitorada
- `192.0.2.10` (`arp, tcp`, silencioso em mDNS e ICMP): porta `22/ssh`
- `192.0.2.254` (`icmp, arp, tcp`, RTT 3 ms): portas `53/dns`, `80/http`

## Como verificar sem depender do tráfego da sala

Na raiz, execute `python3 tests/run.py` com Python 3 e G++ disponíveis. O teste produz datagramas, sub-redes e respostas SMTP em memória. Não envia tráfego pela rede. O arquivo de exemplo é comparado com o JSON produzido pelo código C++.

- **Sub-rede e ordenação** — `checksScan` valida planejamento de `/24`, `/30`, truncamento de `/16` para `/24` local com gateway externo, remoção de duplicatas em portas, busca binária de serviços e inserções fora de ordem em `hosts` e `openPorts`.
- **Capacidade** — 64 origens mDNS (66 mensagens associadas + 3 sem espaço) e 64 hosts ativos × 20 portas TCP abertas (`1.280` portas) + 2 hosts excedentes. O anexo MIME de `42.476` bytes é decodificado e comparado integralmente.
- **Janela silenciosa** — a coleta passiva pode terminar com zero anúncios e ainda registrar respostas do gateway e hosts ativos na varredura.
- **Consentimento** — o teste mantém Boot pressionado antes do pedido, simula trepidação e verifica que a autorização só ocorre uma vez após soltura e nova pressão contínua.
