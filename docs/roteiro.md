# Demonstração do NetGuard32 · 2 min 10 s

**Preparação.** Use uma rede autorizada e a AM-032 por USB com a versão atual gravada (`COM5` / `0x010000..0x0D0FFF`). Enquadre o display e o botão `Boot`. Oculte SSID, senhas, endereços privados da rede e destinatário nos trechos públicos do vídeo. Confira o destinatário pessoalmente antes de autorizar.

| Tempo | Imagem | Fala sugerida |
|---|---|---|
| 0–10 s | Título, cabo micro-USB e associação Wi-Fi. Corte a espera inicial, se necessário. | “Sou Ivo Lopes da Silva Neto, da CESAR School. O NetGuard32 combina escuta passiva mDNS, diagnóstico do gateway e varredura ativa de IPs e portas TCP direto no ESP32.” |
| 10–18 s | Mostre a proteção e o RSSI com dados sensíveis cobertos. | “Primeiro a placa verifica a proteção da rede, o sinal e o endereço IPv4 recebido.” |
| 18–38 s | Comece a janela passiva de 60 s no OLED. Deixe tempo e barra legíveis. | “Durante 60 segundos, o ESP32 lê o RSSI a cada segundo, mede o RTT ICMP até o gateway a cada dois segundos e escuta anúncios mDNS sem emitir perguntas.” |
| 38–55 s | Mostre a transição para `Varrendo sub-rede` e `Portas ...` no OLED. | “Ao fim do minuto, ele planeja até 254 IPs da sub-rede local e sonda em lotes de 6 alvos via ICMP Echo e tabela ARP do lwIP. Em seguida, testa 20 portas TCP comuns com sockets não bloqueantes.” |
| 55–75 s | Mostre os quatro resumos de 5 s no OLED (mDNS, gateway, varredura e lista de IPs/portas) e a saída serial (com IPs cobertos se necessário). | “Os hosts ativos e portas abertas ficam em vetores fixos ordenados com busca binária, sem alocação dinâmica. Hosts silenciosos no mDNS e no ping ainda aparecem pelo ARP e pelas portas TCP abertas.” |
| 75–90 s | Com o endereço coberto no vídeo, mostre o gesto no botão Boot. | “Um toque cancela. Segurar por dois segundos autoriza uma única tentativa de envio SMTP; sem resposta em 30 segundos, o pedido expira.” |
| 90–130 s | Corte a espera TLS/SMTP, mostre `Aceito pelo SMTP` e o JSON recebido (ou o [exemplo fictício](netguard32.json) com legenda). | “No JSON `netguard32.json` ficam registrados o diagnóstico do enlace, os dispositivos mDNS e a seção `varredura` com IPs, descoberta, RTT, portas abertas e serviços. Para nova coleta, basta reiniciar.” |

## Escolha o desfecho observado

- **Sem anúncios mDNS, com hosts na varredura.** Destaque como “Sem anúncios em 60 s” convive com dezenas de hosts ativos descobertos por ARP/ICMP e portas TCP abertas na seção `varredura`.
- **Com origens mDNS e hosts.** Mostre a correlação entre `dispositivos` (escuta passiva) e `varredura.hosts` (sondagem ativa com portas e serviços).
- **Aceite e chegada confirmados.** Filme “Aceito pelo SMTP” e abra somente o anexo da coleta de demonstração (ou use [o arquivo de teste](netguard32.json) com a legenda “Exemplo fictício A, A, B + varredura /24”).
- **Cancelamento ou expiração.** Mostre o estado real no OLED e o resumo impresso anteriormente na serial.
