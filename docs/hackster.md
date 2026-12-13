# NetGuard32 • o que um ESP32 consegue observar e mapear em um ciclo Wi-Fi?

*Uma placa com display mede a conexão até o gateway, escuta anúncios de serviços, varre IPs e portas TCP da sub-rede local e só envia o relatório com autorização pelo botão.*

**Ivo Lopes da Silva Neto** · CESAR School · AV2 de Algoritmos e Estruturas de Dados

## O que uma impressora anuncia e o que fica silencioso?

Uma impressora pode se apresentar espontaneamente na rede por mDNS. Mas muitos outros dispositivos — roteadores, câmeras, servidores SSH ou interfaces web locais — não enviam anúncios multicast durante um minuto de escuta passiva.

Na bancada, uma janela de coleta terminou com “Sem anúncios em 60 s”, embora houvesse vários equipamentos ligados na rede. Essa experiência motivou combinar três observações no NetGuard32: escuta passiva mDNS/DNS-SD por 60 s, diagnóstico contínuo de sinal (RSSI) e ICMP Echo até o gateway, e uma varredura ativa da sub-rede local para descobrir hosts ativos (via ICMP Echo e tabela ARP) e portas TCP abertas.

## O que é necessário

- Uma AM-032 com ESP32-WROOM-32D, display integrado de 128 × 64 e cabo micro-USB de dados.
- Uma rede de teste autorizada. A unidade ensaiada funcionou por USB com a chave em ON e sem bateria.
- VS Code e PlatformIO para preparar o firmware C++ com ESP-IDF.
- Para o envio opcional, um botão utilizável, serviço SMTP com TLS implícito e AUTH PLAIN, CA confiável e uma fonte de hora autorizada.

O computador sai do processo após a configuração e a gravação. A placa faz as medições, a varredura, os cálculos e a transmissão. O operador decide se autoriza o envio.

## Preparar a placa

Abra o [projeto](https://github.com/ivo-lopes/netguard32-cesarschool-2026.2) no VS Code. Copie o modelo de configuração para `include/config.local.hpp` e preencha a rede local (e, se desejar, ajuste `config::scan` com limites e portas TCP). Deixe os parâmetros do e-mail vazios se quiser testar só a coleta e a varredura local pela serial e pelo display. Execute `pio run -e netguard32` e confira o [guia de gravação](../README.md) antes de substituir qualquer firmware.

## Como funciona a escuta passiva e o diagnóstico do enlace

Durante 60 s, o ESP32 lê o sinal recebido do ponto de acesso a cada segundo e dispara [ICMP Echo](https://docs.espressif.com/projects/esp-idf/en/v5.5.3/esp32/api-reference/protocols/icmp_echo.html) para o gateway local a cada dois segundos. Em paralelo, ingressa no grupo multicast IPv4 mDNS (`224.0.0.251:5353`) via socket do [lwIP](https://docs.espressif.com/projects/esp-idf/en/v5.5.3/esp32/api-guides/lwip.html), validando respostas DNS-SD e descartando perguntas, transmissões próprias, dados inválidos e despedidas.

## Como funciona a varredura ativa de IPs e portas

Ao concluir o minuto passivo, a placa usa o IPv4 e a máscara da interface para planejar até 254 alvos da sub-rede (`/24` local, excluindo o próprio ESP32). Como o lwIP embarcado mantém por padrão uma tabela ARP pequena (`ARP_TABLE_SIZE = 10`), a sondagem ICMP Echo (`SOCK_RAW`) envia pacotes em lotes de 6 endereços e consulta `etharp_find_addr` ao final de cada lote. Assim, mesmo um equipamento cujo firewall bloqueie ping entra na lista quando responde ao ARP (`arp`), enquanto equipamentos que respondem ao ping registram também `icmp` e o RTT em milissegundos.

Com os hosts ativos ordenados em RAM (até 64), o ESP32 testa as 20 portas TCP padrão (`21, 22, 23, 53, 80, 139, 443, 445, 515, 554, 631, 1883, 3306, 3389, 5000, 8000, 8008, 8080, 8443, 9100`) usando até 8 sockets não bloqueantes simultâneos com `select()` e encerramento rápido com `SO_LINGER` (`RST`) para não esgotar os PCBs TCP.

## Estruturas de dados sem alocação dinâmica

Para manter o uso de memória previsível em um microcontrolador de 320 KiB de RAM:

- As origens mDNS ficam em um vetor fixo de 64 posições ordenado por primeira aparição, com busca linear **O(k)**.
- Os hosts ativos (`scan.hosts[64]`) e suas portas abertas (`openPorts[24]`) ficam em vetores fixos **ordenados por chave crescente**, usando **busca binária** (`lowerBoundHost` / `lowerBoundPort`) e inserção ordenada, além de busca binária estática para mapear números de porta para nomes de serviço (`http`, `https`, `ssh`, `dns`, `ipp`, `rtsp`, `jetdirect`).

## Da tela e serial ao anexo

Durante a varredura, o OLED mostra a barra de IPs sondados e depois a barra de portas TCP por host. Ao final, o resumo completo com IPs, meios de descoberta, RTT e portas abertas é impresso na saída serial e exibido em sequência no OLED junto aos resumos de mDNS e enlace.

Com a interface validada, o operador lê o destinatário. Um toque cancela. Manter o botão pressionado por dois segundos autoriza uma única tentativa. O pedido expira em 30 segundos. A placa sincroniza o relógio, valida o servidor TLS e envia `netguard32.json` em blocos Base64.

## O que foi verificado

A compilação para ESP32 (modelo público e configuração privada) e os testes locais em C++ e Python (incluindo AddressSanitizer e UndefinedBehaviorSanitizer) passaram, cobrindo o [JSON fictício](netguard32.json) e o teste de limite máximo com 64 origens mDNS e 64 hosts × 20 portas TCP abertas (`42.476` bytes UTF-8).

Na bancada, a unidade AM-032 em `COM5` foi gravada e verificada com sucesso (`789.088` bytes de aplicativo em `0x010000..0x0D0FFF`). Em ciclo real completo na rede local, a placa associou ao Wi-Fi, concluiu a janela de 60 s sem anúncios mDNS, varreu `253/253` IPs em `15,145 s`, identificou `11` hosts ativos (alguns descobertos apenas via ARP) e `10` portas TCP abertas, exibiu o relatório no OLED e na serial e concluiu o envio autorizado com `Aceito pelo SMTP` em `117,93 s`.
