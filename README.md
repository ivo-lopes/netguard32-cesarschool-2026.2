# NetGuard32

**O que a minha estação Wi-Fi consegue observar e mapear em um ciclo?**

AV2 de Algoritmos e Estruturas de Dados · CESAR School · 2026.2

Autor **Ivo Lopes da Silva Neto**

Uma impressora pode divulgar um serviço mesmo quando ninguém está imprimindo, e outros equipamentos silenciosos em mDNS podem responder na sub-rede local com portas TCP abertas. O NetGuard32 combina três frentes em um único ciclo na placa: escuta passiva mDNS/DNS-SD durante 60 s, medição de sinal (RSSI) e ICMP Echo até o gateway local, e varredura ativa de IPs (ICMP Echo + ARP) e portas TCP na sub-rede associada.

O projeto roda em C++ na ANTS MAKE AM-032. Em um único ciclo por USB, o ESP32 mostra os dados da estação, acompanha 60 s de atividade passiva, varre os IPs e portas configuradas da sub-rede, exibe os resumos no OLED e na saída serial e monta um relatório JSON. O operador decide pelo botão Boot se envia uma cópia por e-mail.

[Guia da AV2](docs/av2.md) · [Diagrama e pinagem](docs/conexoes.md) · [JSON fictício](docs/netguard32.json) · [Artigo para Hackster.io](docs/hackster.md) · [Roteiro de vídeo](docs/roteiro.md)

## Estado da validação

| Etapa | Evidência |
|---|---|
| Versão deste repositório | Compilada para o ESP32 com o modelo público e com configuração privada. Suíte em C++ e Python aprovada em execução normal e com sanitizadores (incluindo varredura de IPs/portas). |
| AM-032 em bancada | Versão atual gravada e verificada em `COM5` (`45.904` bytes de RAM estática, `789.088` bytes de aplicativo em `0x010000..0x0D0FFF`). Em ciclo completo com Wi-Fi local, a janela de 60 s concluiu sem anúncios mDNS, a varredura sondou `253/253` IPs em `15,145 s` encontrando `11` hosts ativos e `10` portas TCP abertas (exibidos na serial e no OLED), e o envio confirmado por Boot recebeu `Aceito pelo SMTP`. |
| Identificação física | A revisão da placa de circuito impresso e o modelo exato do controlador do display continuam sem confirmação independente. |

## Ciclo de uso

1. Com a placa configurada e autorizada, ligue por USB. O ESP32 usa somente o modo estação e tenta uma associação com o SSID local. Sem IPv4 em 20 s, ou em caso de erro, informa a falha e encerra. Não tenta outras redes.
2. O display habilitado mostra SSID, canal, RSSI da estação e proteção do ponto associado, depois IPv4, máscara, gateway e DNS principal. Há destaque para aberta e WEP. Se o modo não for conhecido, aparece “Desconhecido”.
3. A barra acompanha os 60 s da janela passiva. A cada segundo, a placa mostra tempo, RSSI, origens de anúncios e o andamento do teste do gateway.
4. Ao concluir a janela de 60 s, o ESP32 inicia a varredura ativa da sub-rede local (limitada a até `/24`, `254` IPs candidatos, excluindo o próprio IP). Os endereços são sondados em lotes de 6 alvos via ICMP Echo bruto com consulta à tabela ARP do lwIP (`etharp_find_addr`), incorporando também origens da própria sub-rede vistas no mDNS. Em seguida, para cada host ativo (até 64), o firmware testa as portas TCP configuradas (padrão de 20 portas comuns) com conexões não bloqueantes (`select()` e `SO_LINGER`), exibindo o progresso no OLED e imprimindo o resumo com IPs, meios de descoberta, RTT e portas/serviços na serial.
5. Em sequência, o OLED exibe por 5 s cada resumo disponível: anúncios mDNS (“Sem anúncios em 60 s”, “Coleta incompleta” ou “64+”), diagnóstico de enlace/gateway, totais da varredura ativa e os primeiros hosts ativos com suas portas abertas.
6. Com configuração completa, rede disponível, display funcional e botão validado, confira o destinatário na tela. Solte o botão antes de decidir. Um toque curto cancela. Uma pressão contínua por 2 s confirma. O filtro de trepidação usa 35 ms. O prazo é 30 s desde o pedido, mesmo com o botão já pressionado. Reiniciar descarta o consentimento.
7. Após a decisão, falha ou expiração, a estação é desligada e a tarefa termina. Uma nova janela exige reinicialização. Não há interface web nem histórico persistente.

## Hardware e pinagem

| Item | Situação |
|---|---|
| ANTS MAKE AM-032 | Modelo visível. Revisão da placa de circuito impresso ainda sem código independente. |
| ESP32-WROOM-32D | ESP32-D0WD-V3 revisão 3.1, cristal de 40 MHz, flash de 4 MB. [Perfil esp32dev](https://docs.platformio.org/en/latest/boards/espressif32/esp32dev.html) com partição de aplicativo de 1 MiB. |
| Micro-USB e CP2102 | Comunicação e alimentação por cabo de dados, com chave ON e suporte de bateria vazio. |
| Display integrado | I²C a 100 kHz, SDA GPIO5, SCL GPIO4, endereço 0x3C. Quadro 128 × 64 e perfil compatível com SSD1306 verificados visualmente. Modelo exato do controlador pendente. |
| Botões | Boot no GPIO0, ativo em nível baixo. EN reinicia a placa. |
| Conexões externas | Nenhum componente nos headers. |

A [pinagem da unidade testada](docs/conexoes.md) está em [src/board.cpp](src/board.cpp). Confira a revisão antes de usar outra unidade.

## Configurar no VS Code

Abra a pasta que contém `platformio.ini` e instale a extensão PlatformIO IDE. A compilação foi feita com PlatformIO Core 6.2.0, [Espressif 32 6.13.0](https://github.com/platformio/platform-espressif32/releases/tag/v6.13.0), ESP-IDF 5.5.3 e o componente [nixy4/u8g2 0.1.4](https://components.espressif.com/components/nixy4/u8g2). As versões estão em `platformio.ini`, `src/idf_component.yml` e `dependencies.lock`.

Crie os arquivos locais só se ainda não existirem. No terminal Bash da raiz do projeto use

```sh
umask 077
test -f include/config.local.hpp || cp include/config.example.hpp include/config.local.hpp
git check-ignore include/config.local.hpp
```

- Em `include/config.local.hpp`, preencha `ssid` e `password` da única rede de 2,4 GHz autorizada. Deixe a senha vazia apenas se a rede autorizada for aberta. SSID vazio impede a associação.
- No mesmo arquivo, configure `mail` na ordem do [modelo](include/config.example.hpp). Use host DNS, porta de submissão com TLS implícito, usuário, senha de aplicativo quando aplicável, remetente, destinatário, CA raiz PEM e servidor de hora aprovado. Confira os endereços locais antes de usar. Substitua quaisquer endereços fictícios. Uma CA multilinha pode ser uma string C++ `R"PEM(...)PEM"`. Obtenha os parâmetros com o provedor. A implementação requer AUTH PLAIN dentro de TLS e não implementa STARTTLS.
- Para personalizar a varredura ativa, ajuste `config::scan` (`ng::ScanConfig` em [include/config.example.hpp](include/config.example.hpp)): `enabled`, `maxHosts` (até 254), `icmpTimeoutMs`, `portTimeoutMs`, `concurrency` (1 a 8 sockets TCP simultâneos), `portCount` (até 24) e `ports`. Por padrão, `config::scan` varre até `/24` (`254` IPs) nas 20 portas TCP mais comuns (`21, 22, 23, 53, 80, 139, 443, 445, 515, 554, 631, 1883, 3306, 3389, 5000, 8000, 8008, 8080, 8443, 9100`).
- Não há seleção de botão ou controlador durante o uso. Falhas de comunicação com o painel ou ausência de botão funcional impedem o envio.

Se usar o Titan da HostGator, confira os [parâmetros para aplicativos externos](https://suporte.hostgator.com.br/hc/pt-br/articles/30813560087571-Como-enviar-e-receber-e-mails-Titan-por-aplicativos-externos) e a [permissão de acesso externo](https://suporte.hostgator.com.br/hc/pt-br/articles/30807156866067-Como-habilitar-o-e-mail-Titan-para-uso-externo) da caixa. A configuração privada desta bancada usa TLS implícito na porta 465. O arquivo público não contém dados da conta. Em caso de mudança da cadeia de certificação, confira a raiz de confiança atual antes de recompilar. Preserve a validação do certificado e do nome.

Ausência de SMTP não impede a coleta nem a varredura. O programa valida o tamanho do JSON congelado antes de pedir confirmação. Só depois de autorizada a tentativa, sincroniza o [relógio por SNTP](https://docs.espressif.com/projects/esp-idf/en/v5.5.3/esp32/api-reference/system/system_time.html) e estabelece [ESP-TLS com validação da cadeia e do nome](https://docs.espressif.com/projects/esp-idf/en/v5.5.3/esp32/api-reference/protocols/esp_tls.html). Falha de relógio, TLS ou autenticação interrompe o envio.

## Compilar e testar

No terminal do PlatformIO, execute os comandos abaixo. Faça a limpeza de compilação também ao criar ou remover um arquivo local (ou ao alterar `sdkconfig.defaults`). Ela só afeta a saída de compilação no computador.

```sh
pio run -e netguard32 -t clean
pio run -e netguard32
python3 tests/run.py
```

O teste usa Python 3 e G++ com C++17, sem placa, rede ou credenciais privadas. Os dados sintéticos e a mensagem MIME são criados em pasta temporária. O script confere o JSON do exemplo, decodifica o anexo e compara todos os bytes. A execução com sanitizadores em Linux pode ser repetida com

```sh
CXXFLAGS="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer" python3 tests/run.py
```

| Verificação local | Resultado obtido |
|---|---|
| A, A, B + varredura `/24` | Três mensagens mDNS (`D001` com `192.0.2.1` × 2 e `D002` com `192.0.2.2` × 1) e varredura de 253 IPs com 4 hosts ordenados (`192.0.2.1`, `192.0.2.2`, `192.0.2.10`, `192.0.2.254`) e 6 portas TCP abertas (`http`, `ipp`, `jetdirect`, `ssh`, `dns`). |
| Sub-redes e estados | Planejamento de `/24`, `/30`, `/16` truncada para `/24` local com gateway externo, limites personalizados, normalização de portas, busca binária de serviços e estados `desativada`, `subrede_invalida` e `parcial`. |
| Limite | 64 origens mDNS (66 mensagens associadas + 3 sem espaço) e 64 hosts ativos × 20 portas TCP abertas + 2 excedentes. O anexo decodificado contém 42.476 bytes UTF-8 dentro do limite de 64 KiB. |
| Diagnóstico simulado | Janela sem anúncios com 60 amostras de sinal e 28 respostas em 30 tentativas. Perda de 6,7% e RTT médio de 4 ms. |
| ICMP indisponível | Ausência de gateway, falha de inicialização, perda total, leitura de 0 ms e coleta parcial diferenciadas. |
| Filtros | Perguntas, própria origem, destino incorreto, registro de despedida e dados inválidos descartados. |
| Falhas | Silêncio, queda do Wi-Fi, receptor indisponível e interrupção após início diferenciados. |
| Operação simulada | Soltura prévia, trepidação, cancelamento, 30 s, falha do display, telas da varredura e confirmação única verificados. |
| SMTP simulado | Aceite final, recusas de autenticação, destinatário e dados, ausência de resposta e escrita interrompida testados sem rede. |

### Tamanho da versão atual

O PlatformIO informou os seguintes valores na compilação para `esp32dev`. O uso de RAM estática não inclui o pico de memória durante o TLS.

| Configuração | RAM estática | Aplicativo na flash |
|---|---|---|
| Modelo público, sem arquivo local | 45.904 bytes | 787.415 de 1.048.576 bytes |
| Privada da bancada | 45.904 bytes | 788.679 de 1.048.576 bytes |

O modelo público permite compilar e testar o projeto sem segredos. Com o SSID vazio a placa encerra o ciclo informando a pendência. Os [ensaios anteriores](docs/conexoes.md) registram separadamente os tamanhos das versões gravadas.

## Gravar somente após autorização

Não sobrescreva o firmware emprestado sem autorização explícita. Primeiro valide a placa e confirme a preservação e a restauração do original com o responsável. Confira a porta da unidade com `pio device list`. Com a porta correta, o perfil conferido e permissão de gravação, substitua `PORTA_DA_PLACA` e use

```sh
pio run -e netguard32 -t upload --upload-port PORTA_DA_PLACA
```

A gravação pode alterar carregador, tabela de partições e aplicativo. Não use apagamento total. Se o reset automático falhar, siga a [sequência manual Boot e EN](docs/conexoes.md). Ao concluir, solte Boot, pressione EN e siga o ciclo por USB.

## O que entra na medição

### Conexão do ESP32

- `wifi` descreve o ponto associado e a estação. Inclui proteção, canal, RSSI inicial, modo físico negociado quando disponível e tempo aproximado entre o pedido de conexão e a obtenção de IPv4.
- `diagnostico.sinal` registra até 60 leituras, uma por segundo. A série começa no segundo zero. Uma lacuna recebe `null`. A amplitude em dB é a diferença entre os valores máximo e mínimo de RSSI.
- `diagnostico.gateway` usa [ICMP Echo do ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/v5.5.3/esp32/api-reference/protocols/icmp_echo.html) apenas para o gateway IPv4 da interface, na mesma sub-rede. São até 30 tentativas, com intervalo de 2 s e prazo de resposta de 700 ms.

### Anúncios locais

O receptor usa o [socket UDP do lwIP no ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/v5.5.3/esp32/api-guides/lwip.html) com associação ao grupo IPv4 mDNS. Confere o destino com `IP_PKTINFO` e a porta de origem mDNS. Não emite perguntas. A opção de consultas mDNS do resolvedor também foi desativada.

- [mDNS](https://www.rfc-editor.org/rfc/rfc6762.html) e [DNS-SD](https://www.rfc-editor.org/rfc/rfc6763.html) são interpretados no próprio ESP32. Entram respostas multicast com uma declaração de serviço local válida em PTR, SRV ou TXT nas seções de resposta ou adicionais, classe IN e TTL positivo.
- Cada origem registrada em `dispositivos` inclui `id` (`D001` a `D064` por ordem da primeira observação), `ipv4` real da origem, categorias (`impressao`, `midia`), contagem de mensagens, bytes e intervalos.
- Quando o vetor de 64 origens enche, as origens conhecidas continuam recebendo atualizações e mensagens novas sem lugar incrementam `mensagens_sem_registro`.

### Varredura ativa de IPs e portas

Ao final da janela passiva, o módulo `scanner` lê o endereço IPv4, a máscara e o gateway da interface ativa (`localNetwork`) e planeja a faixa de varredura (`planSubnet`):

- **Faixa de IPs**: varre os endereços utilizáveis da sub-rede local excluindo o próprio ESP32, rede e broadcast. Em redes maiores que `/24` (ou com `maxHosts` menor), limita-se ao bloco `/24` local (`254` candidatos), garantindo a inclusão do gateway.
- **Descoberta de hosts**: envia pacotes ICMP Echo via socket raw (`IPPROTO_ICMP`) em lotes de 6 alvos — abaixo do tamanho da tabela ARP do lwIP (`ARP_TABLE_SIZE = 10`) — para detectar tanto respostas ICMP (`viaIcmp`, com RTT em ms) quanto resolução ARP bem-sucedida (`etharp_find_addr`, `viaArp`), mesmo quando o firewall do host bloqueia ping. Origens da sub-rede vistas por mDNS entram como `viaMdns`.
- **Varredura de portas TCP**: para cada host ativo (vetor ordenado de até `64` entradas), testa as portas configuradas (`ports`, até `24` portas normalizadas sem duplicatas) com até `8` sockets TCP não bloqueantes simultâneos (`connect` + `select()` + `SO_ERROR`) e encerramento imediato com `RST` (`SO_LINGER`) para evitar esgotamento de PCBs em `TIME_WAIT`. Conexões aceitas registram a porta aberta e o serviço associado via busca binária (`portService`). Conexões recusadas (`ECONNREFUSED`) ainda confirmam presença ativa (`viaTcp`).

**Limites.** Hosts com firewall que descarta pacotes silenciosamente (sem responder ARP, ICMP ou RST) ou em redes Wi-Fi com isolamento de clientes (*AP isolation*) podem não aparecer. O resultado reflete as portas TCP monitoradas no instante da varredura.

## Anexo e devolução da placa

O firmware faz uma primeira passagem para conferir a serialização, limitada a 64 KiB (`65536` bytes). Após consentimento, repete a serialização diretamente em Base64, em blocos de 57 bytes. Há um único anexo `netguard32.json`, MIME `application/json`, UTF-8. A indicação “Aceito pelo SMTP” exige resposta final 250 após os dados, conforme o [protocolo SMTP](https://www.rfc-editor.org/rfc/rfc5321.html).

O anexo inclui os endereços IPv4 observados/varridos, parâmetros da sub-rede (`estacao_ipv4`, `mascara_ipv4`, `gateway_ipv4`), meios de descoberta, RTT e portas TCP abertas/serviços. SSID, senhas, nomes de instância mDNS, nomes `.local` e conteúdo TXT ficam fora do relatório JSON. O projeto usa configuração Wi-Fi em RAM e não armazena histórico. Os segredos compilados podem permanecer no binário e na flash.

1. Revogue a senha de aplicativo usada na demonstração e rotacione as credenciais temporárias conforme combinado com o responsável.
2. Com autorização, restaure o firmware original e verifique as regiões modificadas. Uma imagem menor pode deixar dados nos setores restantes. Se necessário, providencie com o responsável a limpeza **apenas** dos setores de aplicação que receberam segredos, com mapa conferido, antes da restauração. Consulte as [operações de flash do esptool](https://docs.espressif.com/projects/esptool/en/latest/esp32/esptool/basic-commands.html). Nunca apague toda a flash.
3. Remova do projeto os arquivos `*.local.hpp` e eventuais cópias, certificados e exportações privadas. Elimine `.pio/` e quaisquer binários copiados. Verifique `git status --short --ignored` e o conteúdo dos arquivos que serão compartilhados. Não distribua a pasta de trabalho inteira, logs, backups da placa ou as fotos com identificadores.

## Compartilhar o código

Use o conteúdo versionado. Um ZIP feito diretamente da pasta de trabalho pode incluir a configuração privada e binários, mesmo com `.gitignore`. Confira o conteúdo do commit e gere uma cópia só dos arquivos rastreados.

```sh
git ls-files
git archive --format=zip --prefix=NetGuard32/ -o ../NetGuard32-AV2-publico.zip HEAD
```
