# AM-032 • diagrama de conexões e bancada

A unidade emprestada funciona por micro-USB com a chave em ON e o suporte de bateria vazio. A foto frontal mostra a serigrafia AM-032 e a blindagem ESP32-WROOM-32D. A leitura da placa identificou o **chip ESP32-D0WD-V3, revisão 3.1**, cristal de 40 MHz e flash de 4 MB. Ainda não foi identificado um número de revisão separado da placa de circuito impresso.

```text
                Cabo micro-USB de dados
                          │
      ┌───────────────────┴─────────────────────────┐
      │ AM-032        USB                 Chave ON  │
      │           Alimentação + CP2102              │
      │                          │ UART             │
      │                   ESP32-WROOM-32D           │
      │                          │                  │
      │   Display ─── SDA ─── GPIO5                 │
      │   128 × 64 ── SCL ─── GPIO4                 │
      │   I²C 0x3C                                  │
      │   Boot ────────────── GPIO0 (ativo baixo)   │
      │   EN ──────────────── reinício              │
      │   Suporte de bateria vazio                  │
      └─────────────────────────────────────────────┘
                Nenhum fio nos headers
```

## Como os sinais foram verificados

| Elemento | Evidência | Uso |
|---|---|---|
| Alimentação | O operador observou LEDs vermelho e verde acesos. O chip respondeu, executou o teste e manteve o display ativo só com USB. | Chave ON, sem bateria. As cores não permitem inferir estado de carga. |
| USB/serial | O Windows enumerou CP2102 USB to UART Bridge Controller. Com o driver da Silicon Labs 11.5.0.417 assinado pela Microsoft, a porta abriu e o esptool identificou o ESP32. | Cabo de dados. A porta varia conforme o computador. |
| Display | As duas linhas ficaram altas no teste de polarização. Houve resposta repetida em 0x3C com SDA 5 e SCL 4. O operador leu o texto e confirmou a moldura nos quatro lados. | I²C a 100 kHz, endereço de 7 bits 0x3C, modo de quadro completo 128 × 64 compatível com SSD1306. Sem GPIO de reset dedicado no software. |
| Boot | GPIO0 em 1 solto e 0 pressionado, com quatro transições em dois gestos. | Um toque cancela. Pressão de 2 s confirma. |
| EN | A sequência Boot + EN permitiu entrar no carregador serial. | Apenas reinício, fora do consentimento. |

As pistas iniciais para SDA e SCL vieram de um [projeto com AM-032](https://github.com/eng-software/TreinamentoESP32_SMP3011). A ligação foi testada nesta unidade. A confirmação visual do quadro e a resposta ao [driver U8g2](https://github.com/olikraus/u8g2/wiki/u8g2setupc) permitem usar esse perfil. O código exato do circuito integrado sob o painel continua sem identificação independente. O [ACK do barramento](https://docs.espressif.com/projects/esp-idf/en/v5.5.3/esp32/api-reference/peripherals/i2c.html) sozinho não identifica o componente nem detecta uma tela eletricamente presente com pixels apagados. Confira o destinatário antes de confirmar.

## Diagnóstico isolado em RAM

Uma imagem de bancada de 110.416 bytes compilada com ESP-IDF em modo de RAM pura foi executada com [esptool load-ram](https://docs.espressif.com/projects/esptool/en/latest/esp32/esptool/advanced-commands.html). Ela exercitou a interface e a lógica de consentimento sem acesso à rede ou à flash. O monitor registrou 61 amostras em 45 s, sem reinício detectado nesse intervalo. O operador confirmou os contadores na tela.

| Gesto | Medição | Resultado |
|---|---|---|
| Toque em Boot | 150 ms | Um cancelamento |
| Boot mantido | 5.440 ms até soltar | Uma confirmação aos 2.000 ms |

O diagnóstico desaparece com o reset. Não há menu ou modo de teste no firmware do projeto.

## Preservação e gravação em 13/12/2026

Após autorização para guardar o original e deixar o NetGuard32 instalado, foram lidos os 4.194.304 bytes da flash. Duas leituras contínuas falharam na comunicação serial. A cópia em 32 blocos de 128 KiB funcionou com uma confirmação de recepção por pacote. Foram verificados os blocos, o conteúdo integral em comparação com a placa e o SHA-256 do arquivo salvo. O backup privado fica fora do repositório.

O PlatformIO gerou as imagens no WSL. O esptool 4.11.0 rodou no Windows, onde a porta estava disponível. A gravação usou DIO, 40 MHz, flash de 4 MB e apenas os setores das três imagens. A verificação independente com `verify_flash` confirmou os três conteúdos.

| Imagem | Início | Tamanho gravado |
|---|---|---|
| Carregador | `0x1000` | 18.128 bytes |
| Tabela de partições | `0x8000` | 3.072 bytes |
| Aplicativo | `0x10000` | 771.168 bytes |

Os tamanhos pertencem à compilação deste ensaio. Para outra compilação confira os artefatos gerados e o mapa de partições. Nenhuma imagem binária ou dado de rede integra o repositório público.

## Primeiro ciclo com o NetGuard32 instalado

O monitor acompanhou a porta serial sem guardar identificadores. O operador confirmou na tela o cronômetro, o resumo e o aviso final. Tempos aproximados contados no computador desde o comando de reset, incluindo o tempo de inicialização.

| Tempo | Evento |
|---|---|
| 0,96 s | Início da associação |
| 6,04 s | Wi-Fi conectado |
| 75,55 s | Janela concluída, sem anúncios válidos em 60 s |
| 80,58 s | Configuração SMTP pendente. Envio bloqueado. |

Um segundo ciclo após reset confirmou nova associação aos 3,10 s e conclusão da janela aos 72,57 s, também com “Sem anúncios em 60 s”. Esses resultados não comprovam se houve tráfego de serviço no restante da rede.

## Atualização para o ensaio SMTP

A segunda compilação usou uma configuração privada de SMTP, uma CA raiz e uma fonte de hora. O nome do servidor, a cadeia do certificado com a raiz isolada e o anúncio de AUTH PLAIN foram verificados pelo computador sem transmitir as credenciais. A placa é a única responsável pela autenticação e pelo envio após autorização presencial.

O esptool 5.7.0 atualizou somente o aplicativo de 772.512 bytes a partir de `0x10000`. A comparação durante a gravação e a conferência com `verify-flash` passaram. O conjunto de setores alterados permaneceu o mesmo. O PlatformIO informou 45.416 bytes de RAM estática e 772.103 bytes usados na partição de aplicativo.

O esptool identificou 40 MHz ao conectar diretamente ao carregador da ROM. Em uma reconexão ao programa auxiliar já em execução na RAM, a estimativa de frequência foi inconsistente. O resultado da comparação do aplicativo coincidiu e a placa voltou a se conectar ao Wi-Fi após reinício.

Na primeira janela após a atualização, a associação ocorreu aos 3,04 s e a placa indicou “Janela concluída” aos 72,62 s. Esse estado exige pelo menos uma mensagem válida. O firmware não imprime origens na serial, por isso não se atribui o anúncio a um equipamento específico. Sem confirmação dentro dos 30 s, a placa indicou “Tempo esgotado” aos 107,78 s. Nenhuma submissão SMTP foi iniciada nesse ciclo.

No ciclo seguinte, a janela foi concluída sem anúncios. Houve autorização pelo Boot e o cliente chegou à etapa de autenticação após sincronizar o relógio, validar a conexão TLS e negociar o mecanismo com o servidor. O servidor recusou a autenticação. Essa tentativa terminou antes dos comandos de remetente, destinatário e dados. A resposta não identifica a causa da recusa.

Depois que o operador habilitou o acesso externo no webmail do Titan, um novo ciclo iniciado por solicitação dele registrou os seguintes estados.

| Tempo após reset | Resultado |
|---|---|
| 3,10 s | Conexão Wi-Fi estabelecida |
| 72,57 s | Sem anúncios em 60 s |
| 90,45 s | Aceito pelo SMTP |

A confirmação presencial pelo Boot autorizou uma submissão. O firmware só mostra o aceite ao receber a resposta final 250 após o terminador de dados. Esse resultado verifica também o caminho de sincronização SNTP, a conexão TLS autenticada com validação do nome e a autenticação SMTP. O destinatário confirmou separadamente que recebeu o e-mail e abriu o anexo. O JSON informado contém duração de 60 s, janela concluída, zero mensagens válidas, zero origens, zero mensagens sem registro, limite não excedido e listas de dispositivos e avisos vazias. Esses valores correspondem ao estado observado na serial para o ciclo enviado. O teste não identifica a razão do silêncio.

A janela anterior com atividade e esta janela silenciosa pertencem a inicializações diferentes. O pedido da primeira expirou e as observações daquele ciclo foram descartadas. Nenhum dado foi transferido de um ciclo para o outro.

## Versão com diagnóstico do gateway

Esta etapa foi verificada por compilação para ESP32 e simulações no computador. A placa continua com a versão do ensaio SMTP anterior. Os valores do [exemplo fictício](netguard32.json) servem para repetir os testes locais.

Para completar a validação em bancada depois da atualização autorizada, siga esta sequência.

1. Confira o backup original, o mapa de partições e o tamanho do aplicativo gerado. Registre os setores efetivamente alterados para a restauração posterior. Uma nova compilação pode alcançar setores além da versão anterior.
2. Observe o RSSI e a razão de respostas durante o minuto. Registre apenas números agregados, sem fotografar a identificação da rede. Confira se o gateway ficou disponível, sem resposta ou com medição parcial.
3. Compare a tela de anúncios com a de diagnóstico. Uma resposta ICMP por si só deve deixar inalterada a contagem de origens mDNS.
4. Se decidir enviar, confirme pessoalmente pelo Boot. Compare as contagens no arquivo recebido com as telas. Verifique se o número de resultados de ICMP corresponde às tentativas concluídas e se as mensagens mDNS fecham com a soma de registros mais as mensagens sem espaço.
5. Caso cancele ou expire o prazo, confira o estado final e a ausência de nova tentativa. Só um reinício abre outra coleta.

## Conexão para manutenção autorizada

1. Use cabo de dados e confira a porta do CP2102. Se faltar o driver, consulte a [Silicon Labs](https://www.silabs.com/software-and-tools/usb-to-uart-bridge-vcp-drivers?tab=downloads) ou o [pacote usado no Windows desta bancada](https://www.catalog.update.microsoft.com/ScopedViewInline.aspx?updateid=32293688-4758-4334-98c0-7d634cf3c59e).
2. O reset automático entrou no modo de execução normal na primeira tentativa. Se isso ocorrer, mantenha Boot pressionado, pressione e solte EN, aguarde um segundo e solte Boot. Com a placa já no carregador, o esptool aceita a opção `--before no-reset`. Para executar o aplicativo, solte Boot e pressione EN.
3. Antes de substituir uma imagem, obtenha autorização e verifique uma cópia privada do original. Nunca apague toda a flash. Evite publicar fotos com códigos do módulo, dados de sessão ou cópias da memória.

A [folha de dados ESP32-WROOM-32D](https://www.espressif.com/sites/default/files/documentation/esp32-wroom-32d_esp32-wroom-32u_datasheet_en.pdf) e a [referência de boot da Espressif](https://docs.espressif.com/projects/esptool/en/latest/esp32/advanced-topics/boot-mode-selection.html) explicam a função especial de GPIO0 na partida. O controle de envio só lê essa entrada após a inicialização.
