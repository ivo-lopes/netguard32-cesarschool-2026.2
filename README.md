# NetGuard32

**O que a minha estação Wi-Fi consegue observar em 60 segundos?**

AV2 de Algoritmos e Estruturas de Dados · CESAR School · 2026.2

Autor **Ivo Lopes da Silva Neto**

Uma impressora pode divulgar um serviço mesmo quando ninguém está imprimindo. Quem administra uma rede precisa saber quais funções ficam visíveis para uma estação comum. O NetGuard32 registra esses anúncios sem guardar nomes nem exportar os endereços das origens. Em paralelo, mede a qualidade da própria conexão até o gateway local.

O projeto roda em C++ na ANTS MAKE AM-032. Em um único ciclo por USB, o ESP32 mostra os dados da estação, acompanha 60 segundos de atividade e monta um relatório JSON. O operador decide pelo botão Boot se envia uma cópia por e-mail.

[Guia da AV2](docs/av2.md) · [Diagrama e pinagem](docs/conexoes.md) · [JSON fictício](docs/netguard32.json) · [Artigo para Hackster.io](docs/hackster.md) · [Roteiro de vídeo](docs/roteiro.md)

## Estado da validação

| Etapa | Evidência |
|---|---|
| Versão deste repositório | Compilada para o ESP32 com o modelo público e com configuração privada. Suíte em C++ e Python aprovada em execução normal e com sanitizadores. |
| AM-032 em bancada | Na versão anterior, o operador confirmou display, Boot e cronômetro. Houve janelas com e sem anúncios, expiração sem envio e [recebimento de um anexo real](docs/conexoes.md). |
| Pendente na placa | Gravar e validar a versão com série de RSSI, ICMP e segunda tela de resumo. Conferir esses novos campos no anexo de uma tentativa autorizada. |
| Identificação física | A revisão da placa de circuito impresso e o modelo exato do controlador do display continuam sem confirmação independente. |

## Ciclo de uso

1. Com a placa configurada e autorizada, ligue por USB. O ESP32 usa somente o modo estação e tenta uma associação com o SSID local. Sem IPv4 em 20 s, ou em caso de erro, informa a falha e encerra. Não tenta outras redes.
2. O display habilitado mostra SSID, canal, RSSI da estação e proteção do ponto associado, depois IPv4, máscara, gateway e DNS principal. Há destaque para aberta e WEP. Se o modo não for conhecido, aparece “Desconhecido”. Os dados de rede ficam na tela local. A saída serial contém apenas estados gerais.
3. A barra acompanha os 60 s da janela. A cada segundo, a placa mostra tempo, RSSI, origens de anúncios e o andamento do teste do gateway. O primeiro resumo informa proteção, sinal, origens e condição da coleta. “Sem anúncios em 60 s” é um resultado válido. “Coleta incompleta” sinaliza falha. “64+” indica contagem parcial. Se a janela iniciou, o segundo resumo mostra respostas, perda, tempo médio de ida e volta e faixa de sinal. Cada resumo dura 5 s.
4. Com configuração completa, rede disponível, display funcional e botão validado, confira o destinatário na tela. Solte o botão antes de decidir. Um toque curto cancela. Uma pressão contínua por 2 s confirma. O filtro de trepidação usa 35 ms. O prazo é 30 s desde o pedido, mesmo com o botão já pressionado. Reiniciar descarta o consentimento.
5. Após a decisão, falha ou expiração, a estação é desligada e a tarefa termina. Uma nova janela exige reinicialização. O computador só é necessário para preparar a placa. Não há serviço auxiliar, interface web, histórico ou consulta ativa de serviços.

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
- Não há seleção de botão ou controlador durante o uso. Falhas de comunicação com o painel ou ausência de botão funcional impedem o envio.

Se usar o Titan da HostGator, confira os [parâmetros para aplicativos externos](https://suporte.hostgator.com.br/hc/pt-br/articles/30813560087571-Como-enviar-e-receber-e-mails-Titan-por-aplicativos-externos) e a [permissão de acesso externo](https://suporte.hostgator.com.br/hc/pt-br/articles/30807156866067-Como-habilitar-o-e-mail-Titan-para-uso-externo) da caixa. A configuração privada desta bancada usa TLS implícito na porta 465. O arquivo público não contém dados da conta. Em caso de mudança da cadeia de certificação, confira a raiz de confiança atual antes de recompilar. Preserve a validação do certificado e do nome.

Ausência de SMTP não impede a coleta. O programa valida o tamanho do JSON congelado antes de pedir confirmação. Só depois de autorizada a tentativa, sincroniza o [relógio por SNTP](https://docs.espressif.com/projects/esp-idf/en/v5.5.3/esp32/api-reference/system/system_time.html) e estabelece [ESP-TLS com validação da cadeia e do nome](https://docs.espressif.com/projects/esp-idf/en/v5.5.3/esp32/api-reference/protocols/esp_tls.html). Falha de relógio, TLS ou autenticação interrompe o envio.

## Compilar e testar

No terminal do PlatformIO, execute os comandos abaixo. Faça a limpeza de compilação também ao criar ou remover um arquivo local. Ela só afeta a saída de compilação no computador.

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
| A, A, B | Três mensagens, D001 com duas, D002 com uma. Categorias únicas, bytes e tempos conferidos. |
| Limite | 64 objetos, 66 mensagens associadas e 3 sem espaço. O anexo decodificado contém 18.407 bytes UTF-8 com as medições simuladas do enlace. |
| Diagnóstico simulado | Janela sem anúncios com 60 amostras de sinal e 28 respostas em 30 tentativas. Perda de 6,7% e RTT médio de 4 ms. |
| ICMP indisponível | Ausência de gateway, falha de inicialização, perda total, leitura de 0 ms e coleta parcial diferenciadas. |
| Filtros | Perguntas, própria origem, destino incorreto, registro de despedida e dados inválidos descartados. |
| Falhas | Silêncio, queda do Wi-Fi, receptor indisponível e interrupção após início diferenciados. |
| Operação simulada | Soltura prévia, trepidação, cancelamento, 30 s, falha do display e confirmação única verificados. |
| SMTP simulado | Aceite final, recusas de autenticação, destinatário e dados, ausência de resposta e escrita interrompida testados sem rede. |

### Tamanho da versão atual

O PlatformIO informou os seguintes valores na compilação para `esp32dev`. O uso de RAM estática não inclui o pico de memória durante o TLS.

| Configuração | RAM estática | Aplicativo na flash |
|---|---|---|
| Modelo público, sem arquivo local | 45.544 bytes | 776.763 de 1.048.576 bytes |
| Privada da bancada | 45.544 bytes | 778.011 de 1.048.576 bytes |

O modelo público permite compilar e testar o projeto sem segredos. Com o SSID vazio a placa encerra o ciclo informando a pendência. Os [ensaios anteriores](docs/conexoes.md) registram separadamente os tamanhos das versões gravadas.

## Gravar somente após autorização

Não sobrescreva o firmware emprestado sem autorização explícita. Primeiro valide a placa e confirme a preservação e a restauração do original com o responsável. Confira a porta da unidade com `pio device list`. Com a porta correta, o perfil conferido e permissão de gravação, substitua `PORTA_DA_PLACA` e use

```sh
pio run -e netguard32 -t upload --upload-port PORTA_DA_PLACA
```

A gravação pode alterar carregador, tabela de partições e aplicativo. Não use apagamento total. Se o reset automático falhar, siga a [sequência manual Boot e EN](docs/conexoes.md). Ao concluir, solte Boot, pressione EN e siga o ciclo por USB. A [demonstração](docs/roteiro.md) prevê uma janela sem anúncios.

## O que entra na medição

### Conexão do ESP32

- `wifi` descreve o ponto associado e a estação. Inclui proteção, canal, RSSI inicial, modo físico negociado quando disponível e tempo aproximado entre o pedido de conexão e a obtenção de IPv4.
- `diagnostico.sinal` registra até 60 leituras, uma por segundo. A série começa no segundo zero. Uma lacuna recebe `null`. A amplitude em dB é a diferença entre os valores máximo e mínimo de RSSI.
- `diagnostico.gateway` usa [ICMP Echo do ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/v5.5.3/esp32/api-reference/protocols/icmp_echo.html) apenas para o gateway IPv4 da interface, na mesma sub-rede. São até 30 tentativas, com intervalo de 2 s e prazo de resposta de 700 ms. O destino vem da própria conexão. Não há varredura de faixas de IP, portas ou serviços.
- Em `resultados`, cada sequência concluída tem um tempo de ida e volta (RTT) em ms ou `null` se não houve resposta válida no prazo. Um RTT de 0 ms é válido na resolução usada. Tentativas sem medição concluída ficam de fora. Sem tentativas concluídas, a perda é `null`. Com tentativas e nenhuma resposta, ela é 100% e o RTT agregado é `null`. A variação média usa diferenças absolutas entre respostas de sequências consecutivas.
- O gateway pode limitar as respostas. A perda local de respostas ICMP, por si só, não comprova queda de Internet. O estado do diagnóstico é independente da contagem de anúncios.

### Anúncios locais

O receptor usa o [socket UDP do lwIP no ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/v5.5.3/esp32/api-guides/lwip.html) com associação ao grupo IPv4 mDNS. Confere o destino com `IP_PKTINFO` e a porta de origem mDNS. Não emite perguntas. A opção de consultas mDNS do resolvedor também foi desativada. A associação Wi-Fi, DHCP e participação no grupo multicast fazem parte da conectividade normal.

- [mDNS](https://www.rfc-editor.org/rfc/rfc6762.html) e [DNS-SD](https://www.rfc-editor.org/rfc/rfc6763.html) são interpretados no próprio ESP32. Entram respostas multicast com uma declaração de serviço local válida em PTR, SRV ou TXT nas seções de resposta ou adicionais, classe IN e TTL positivo. A interpretação de TXT usa o tipo de serviço do nome e apenas os comprimentos do conteúdo. O buffer de recepção comporta 9.000 bytes e é limpo após cada leitura.
- Uma mensagem com várias funções entra uma vez. Retransmissões recebidas são mensagens distintas. `bytes_mdns` soma o tamanho integral das cargas UDP aceitas, sem cabeçalhos IP e UDP. A categoria pode ser `impressao`, `midia`, ambas ou nenhuma. Um tipo de serviço sem classificação ainda conta. Categorias descrevem funções anunciadas.
- A chave temporária é o IPv4 de origem. A busca linear custa **O(k)** por mensagem aceita, com **k ≤ 64**. O vetor de estruturas tem capacidade fixa. A posição de inserção gera D001 a D064 e preserva a ordem da primeira observação. As chaves são zeradas ao congelar o relatório. Nenhum ID tem significado entre ciclos.
- Quando o vetor enche, as origens conhecidas continuam recebendo atualizações. Cada mensagem nova sem lugar incrementa `mensagens_sem_registro`. Não se estima o número de excedentes. O campo `limite_excedido` é independente de `janela_concluida`.

O tempo é contado em milissegundos desde o início da janela, de 0 até antes de 60.000. Para cada origem, o intervalo observado é a última observação menos a primeira. A média é esse intervalo dividido pelo número de mensagens menos um, arredondado ao milissegundo. Para uma mensagem, o intervalo é zero e a média é `null`. O tempo desde a última observação usa a duração efetiva da coleta.

Uma janela válida silenciosa tem lista vazia e total zero. Em caso de falha, `avisos` traz a causa. A janela é incompleta e preserva as observações anteriores. Se o receptor nunca iniciou, a lista é vazia e a duração e os contadores indisponíveis valem `null`. Com medições disponíveis, a quantidade de objetos é `origens_registradas` e a soma dos contadores individuais mais as mensagens sem registro é o total válido.

**Limites.** O RSSI e a proteção pertencem à conexão do próprio ESP32. Uma origem pode anunciar em nome de outras, trocar de endereço ou ficar silenciosa. A rede pode filtrar multicast, perder datagramas ou operar serviços somente em IPv6. A janela não mede tempo conectado, presença atual, total de clientes, tipo físico ou segurança geral da rede.

### Por que uma rede ocupada pode produzir uma lista vazia?

O protocolo [mDNS, seção 8.3](https://www.rfc-editor.org/rfc/rfc6762.html#section-8.3) prevê anúncios quando um serviço entra em operação e proíbe repetições periódicas de rotina. Um aparelho que já estava conectado pode passar o minuto inteiro sem anunciar. Mesmo com serviços ativos, o ponto de acesso pode restringir multicast. Uma lista vazia não distingue falta de anúncios, filtragem da rede e ausência de registros de serviço que atendam aos critérios do receptor.

Uma resposta do gateway não cria uma entrada em `dispositivos`. Para uma demonstração controlada, ligue um serviço próprio com DNS-SD já habilitado quando a barra estiver avançando. Confirme o envio **nesse mesmo ciclo** se quiser guardar o resultado. Cada reinício abre uma nova janela.

## Anexo e devolução da placa

O firmware faz uma primeira passagem para conferir a serialização, limitada a 32 KiB. Após consentimento, repete a serialização da lista congelada diretamente em Base64, em blocos de 57 bytes. Há um único anexo `netguard32.json`, MIME `application/json`, UTF-8. Falha de geração ou escrita impede o terminador de dados. A indicação “Aceito pelo SMTP” exige resposta final 250 após os dados, conforme o [protocolo SMTP](https://www.rfc-editor.org/rfc/rfc5321.html). Se a resposta final se perder, o aceite fica desconhecido. Não há reenvio automático nem garantia de entrega na caixa de entrada.

O anexo não inclui nomes, endereços, portas, SSID ou conteúdo TXT. O envelope e os cabeçalhos de e-mail necessariamente identificam remetente e destinatário. O projeto usa configuração Wi-Fi em RAM e não armazena histórico. Os segredos compilados podem permanecer no binário e na flash.

1. Revogue a senha de aplicativo usada na demonstração e rotacione as credenciais temporárias conforme combinado com o responsável.
2. Com autorização, restaure o firmware original e verifique as regiões modificadas. Uma imagem menor pode deixar dados nos setores restantes. Se necessário, providencie com o responsável a limpeza **apenas** dos setores de aplicação que receberam segredos, com mapa conferido, antes da restauração. Consulte as [operações de flash do esptool](https://docs.espressif.com/projects/esptool/en/latest/esp32/esptool/basic-commands.html). Nunca apague toda a flash.
3. Remova do projeto os arquivos `*.local.hpp` e eventuais cópias, certificados e exportações privadas. Elimine `.pio/` e quaisquer binários copiados. Verifique `git status --short --ignored` e o conteúdo dos arquivos que serão compartilhados. Não distribua a pasta de trabalho inteira, logs, backups da placa ou as fotos com identificadores.

## Compartilhar o código

Use o conteúdo versionado. Um ZIP feito diretamente da pasta de trabalho pode incluir a configuração privada e binários, mesmo com `.gitignore`. Confira o conteúdo do commit e gere uma cópia só dos arquivos rastreados.

```sh
git ls-files
git archive --format=zip --prefix=NetGuard32/ -o ../NetGuard32-AV2-publico.zip HEAD
```
