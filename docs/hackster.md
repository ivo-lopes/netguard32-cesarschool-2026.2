# NetGuard32 • o que um ESP32 consegue observar em um minuto de Wi-Fi?

*Uma placa com display mede a conexão até o gateway, conta anúncios de serviços e só envia o relatório com autorização pelo botão.*

**Ivo Lopes da Silva Neto** · CESAR School · AV2 de Algoritmos e Estruturas de Dados

## O que uma impressora anuncia?

Uma impressora pode se apresentar espontaneamente na rede. Se outro equipamento também anunciar um serviço de mídia, quantas mensagens o ESP32 receberá? E quantas origens diferentes elas representarão?

Na bancada, uma janela de coleta terminou com anúncios. O pedido de envio expirou. Na tentativa seguinte, o e-mail chegou com uma lista vazia. O que mudou? Cada reinício começa uma janela independente. Durante o segundo minuto, nenhum anúncio válido chegou à estação.

Essa experiência motivou duas medições no NetGuard32. A primeira mostra quais funções ficam visíveis espontaneamente na rede local. A segunda acompanha a conexão do próprio ESP32. Assim, mesmo quando a lista de anúncios está vazia, há como verificar a variação do sinal e saber se o gateway respondeu.

## O que é necessário

- Uma AM-032 com ESP32-WROOM-32D, display integrado de 128 × 64 e cabo micro-USB de dados.
- Uma rede de teste autorizada. A unidade ensaiada funcionou por USB com a chave em ON e sem bateria.
- VS Code e PlatformIO para preparar o firmware C++ com ESP-IDF.
- Para o envio opcional, um botão utilizável, serviço SMTP com TLS implícito e AUTH PLAIN, CA confiável e uma fonte de hora autorizada.

O computador sai do processo após a configuração e a gravação. A placa faz a leitura, os cálculos e a transmissão. O operador decide se autoriza o envio.

## Preparar a placa

Abra o [projeto](https://github.com/ivo-lopes/netguard32-cesarschool-2026.2) no VS Code. Copie o modelo de configuração para `include/config.local.hpp` e preencha a rede local. Deixe os parâmetros do e-mail vazios se quiser testar só a coleta. Execute `pio run -e netguard32` e confira o [guia de gravação](../README.md) antes de substituir qualquer firmware. Na unidade utilizada, os componentes já estão ligados na placa.

## O que medir se nenhum serviço se apresentar?

A cada segundo, o ESP32 lê o sinal recebido do ponto de acesso. A cada dois segundos, usa [ICMP Echo](https://docs.espressif.com/projects/esp-idf/en/v5.5.3/esp32/api-reference/protocols/icmp_echo.html) para medir o tempo de ida e volta até o gateway local. Duas sequências de tamanho fixo comportam 60 leituras de sinal e até 30 resultados de ICMP.

No [exemplo fictício](netguard32.json), o sinal variou de −59 a −55 dBm. Das 30 tentativas, 28 tiveram resposta, com média de 4 ms. Os pedidos 9 e 10 ficaram sem resposta. Isso representa 6,7% das tentativas. A perda pode refletir a forma como o gateway trata ICMP. O teste não mede a velocidade de acesso à Internet.

## Como funciona a escuta

Serviços que usam [DNS-SD](https://www.rfc-editor.org/rfc/rfc6763.html) podem ser anunciados por [mDNS](https://www.rfc-editor.org/rfc/rfc6762.html). O ESP32 ingressa no grupo multicast IPv4 pelo socket do [lwIP](https://docs.espressif.com/projects/esp-idf/en/v5.5.3/esp32/api-guides/lwip.html). Ele verifica o destino de cada datagrama e descarta perguntas, transmissões próprias, dados inválidos e registros de despedida.

Um anúncio pode mencionar duas funções. O programa acumula as categorias reconhecidas e soma apenas uma mensagem. Para serviço sem categoria inequívoca, preserva a observação com a lista de categorias vazia. Nomes, endereços e conteúdo TXT ficam fora do relatório.

## Por que um vetor?

Com limite de 64 origens, uma busca linear faz no máximo 64 comparações de chaves por mensagem válida. O custo é O(k), com k limitado a 64. A primeira aparição define o lugar no vetor e o ID do relatório. Esse detalhe já deixa a lista ordenada por primeira observação.

Considere a sequência fictícia A, A, B usada no teste local.

| Instante | Origem | Funções reconhecidas na mensagem | Estado do vetor |
|---|---|---|---|
| 2 s | A | Impressão | D001 com 1 mensagem |
| 42 s | A | Impressão e mídia | D001 com 2 mensagens |
| 42,5 s | B | Nenhuma categoria conhecida | D001 com 2, D002 com 1 |

A janela termina em 60 s. D001 tem duas mensagens, um intervalo de 40 s entre elas e 18 s desde a última. Para D002, o intervalo observado é zero. Não há par de mensagens para calcular uma média. O [JSON fictício completo](netguard32.json) mostra esse campo como `null`.

Se o vetor estiver cheio, mensagens de origens conhecidas ainda atualizam seus registros. As demais entram em um contador separado. A tela usa “64+” porque o programa não sabe quantas origens diferentes estão além do limite.

## Da tela ao anexo

A barra indica tempo decorrido. Ao final, as chaves temporárias são zeradas e a lista fica congelada. Se nada chegou durante uma janela válida, o resultado é “Sem anúncios em 60 s”. Um receptor que falhou gera um aviso de coleta incompleta. A segunda tela resume o sinal e o desempenho até o gateway.

Com a interface validada, o operador lê o destinatário. Um toque cancela. Manter o botão pressionado por dois segundos autoriza uma única tentativa. O pedido expira em 30 segundos. A placa sincroniza o relógio, valida o servidor TLS e envia o JSON em blocos. O aceite pelo SMTP confirma apenas que o servidor recebeu a submissão.

## O que foi verificado

A compilação para ESP32 e os testes em computador passaram. No teste de limite, o leitor MIME recuperou os 64 registros e conferiu todas as 69 mensagens, incluindo três sem espaço no vetor. Os dados foram simulados.

Na bancada, o computador reconheceu o conversor CP2102 e o ESP32 respondeu com 4 MB de flash. Testamos um quadro de 128 × 64 no display I²C com SDA no GPIO5 e SCL no GPIO4. Em um diagnóstico temporário em RAM, o Boot no GPIO0 registrou um toque de 150 ms e uma única confirmação aos dois segundos. EN ficou reservado para reiniciar. O [diagrama de conexões](conexoes.md) registra os testes e os limites da identificação. Veja também as [instruções de configuração e compilação](../README.md).

Na versão anterior ao diagnóstico do gateway, preservamos o firmware original, gravamos o NetGuard32 com autorização e verificamos as três imagens na placa. O ESP32 conectou ao Wi-Fi e completou a primeira janela sem receber anúncios válidos. Após configurar o servidor e atualizar o aplicativo, outra janela registrou anúncios válidos. No teste de expiração, a placa encerrou o pedido em 30 segundos sem transmitir e-mail.

O primeiro envio autorizado parou na autenticação. Depois que o operador habilitou o acesso externo da conta no webmail, iniciou outra coleta e confirmou pelo Boot. A tela mostrou “Aceito pelo SMTP”. O destinatário abriu o anexo e confirmou a lista vazia. A atividade registrada em outro minuto não passou para esse relatório. Uma lista vazia também é um resultado útil quando o receptor opera durante os 60 segundos.

A versão que acrescenta o diagnóstico do gateway compilou para a AM-032 e passou nos testes com dados simulados. Falta observar essas novas medições na placa e conferir os campos adicionais de um anexo real.

Uma origem pode representar vários aparelhos, e um aparelho pode ficar em silêncio. O RSSI informa como o ESP32 recebe o sinal do ponto de acesso. Nenhum desses números revela quantos clientes estão conectados.
