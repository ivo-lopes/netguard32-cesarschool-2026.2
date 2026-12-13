# Demonstração do NetGuard32 · 1 min 50 s

**Preparação.** Use uma rede autorizada e a AM-032 por USB. Confira qual versão está na placa. A tela do gateway pertence à atualização descrita no [guia de bancada](conexoes.md). Se ainda estiver com a versão anterior, apresente esse diagnóstico somente no exemplo simulado, com a legenda correspondente.

Enquadre o display e o Boot. Oculte SSID, endereços, códigos da placa e destinatário também nos quadros de transição. Confira o destinatário pessoalmente antes de autorizar. Não filme o arquivo de configuração, o terminal, a caixa de entrada ou os cabeçalhos do e-mail.

| Tempo | Imagem | Fala sugerida |
|---|---|---|
| 0–10 s | Título, cabo micro-USB e associação. Corte a espera inicial, se necessário. | “Sou Ivo Lopes da Silva Neto, da CESAR School. O NetGuard32 mede minha conexão Wi-Fi e mostra quais serviços chegam espontaneamente ao ESP32.” |
| 10–19 s | Mostre a proteção e o RSSI com os dados privados cobertos. | “O sinal pertence à conexão da placa com o ponto de acesso.” |
| 19–39 s | Comece a filmar a janela de 60 s sem cortes. Deixe tempo e barra legíveis. | “A barra acompanha o minuto de coleta. A placa lê o sinal a cada segundo e mede o tempo de ida e volta até o gateway a cada dois segundos.” |
| 39–59 s | Mostre a contagem. Se já houver um serviço próprio de impressão ou mídia com mDNS habilitado, ligue-o durante a janela. | “A primeira mensagem de uma origem cria um registro. Uma busca linear compara até 64 posições. Quando a origem se repete, atualizamos os contadores e as funções declaradas.” |
| 59–79 s | Mantenha a tela visível até o fim do minuto. Faça pausas na fala. | “Uma mensagem com várias funções conta uma vez. O gateway responder ao teste não aumenta o total de origens de anúncios.” |
| 79–84 s | Filme o primeiro resumo. | “Esta contagem representa origens observadas neste minuto. Pode haver outros equipamentos silenciosos.” |
| 84–89 s | Mostre o segundo resumo, se disponível. | “Aqui vemos as respostas do gateway, o tempo médio de ida e volta e a faixa do sinal.” |
| 89–97 s | Com o endereço coberto no vídeo, mostre o gesto realmente escolhido. | “Um toque em Boot cancela. Segurar por dois segundos autoriza uma única tentativa. Sem resposta por 30 segundos, o pedido expira.” |
| 97–110 s | Corte a espera de transmissão. Mostre o estado final e o trecho de JSON correspondente. | “Cada registro pertence só a esta coleta. Para começar outra, é preciso reiniciar a placa.” |

## Escolha o desfecho observado

- **Sem anúncios.** Filme “Sem anúncios em 60 s”. Se o anexo chegou, mostre a lista vazia e os dados disponíveis em `diagnostico`. Uma janela silenciosa não demonstra que a rede estava vazia.
- **Com origens.** Leia o número exibido. Em “64+”, explique que as 64 posições foram ocupadas e as mensagens das demais origens só entraram no contador sem registro.
- **Aceite e chegada confirmados.** Filme “Aceito pelo SMTP”. Abra somente o anexo da coleta de demonstração. Destaque o resumo e, quando existirem, os IDs, categorias, bytes e tempos de um ou dois registros. A média é nula para uma única mensagem.
- **Cancelamento, bloqueio ou entrega pendente.** Mostre o estado real. Use [o arquivo de teste](netguard32.json) com a legenda “Exemplo fictício A, A, B”. Mostre D001 com duas mensagens e D002 com uma. Mantenha a legenda enquanto o exemplo estiver na tela.
- **Coleta incompleta.** Identifique a interrupção. Um receptor que falhou não produz um zero válido. Sem display ou botão funcional, documente a pendência e encerre a demonstração.
