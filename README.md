# Volt

Volt é um sintetizador analógico virtual polifônico para Android, tocado por teclado MIDI USB com baixa latência. Além do motor analógico, tem um motor FM de 6 operadores compatível com o Yamaha DX7, que lê cartuchos `.syx`.

<p align="center">
  <img src="docs/screenshots/01-palco.png" alt="Volt: o PALCO com os cartões ao vivo à direita e o deck com o arranjador e o teclado embaixo" width="860">
</p>

## Telas

Tema escuro, em paisagem, com controles grandes para o dedo. Capturas do emulador Android.

A tela tem três faixas fixas:

- **Barra de cima**: o que vale em qualquer lugar (▶ da bateria, PÂNICO, MIDI e ⋮ com as configurações) e, à esquerda, o que é do módulo aberto: no PALCO o preset, no SOM o preset, a chave ANALÓGICO / FM e SALVAR, no RITMO o ritmo, o kit, BPM, swing, passos e REC.
- **Cartões ao vivo**, à direita: SOM, RITMO, ACOMP e MIX, cada um com o que está tocando agora (o preset, a parte e o compasso, o acorde, os medidores). Tocar num cartão abre o módulo dele; tocar de novo, ✕ ou voltar retorna ao PALCO. Arrastar o cartão para cima ou para baixo muda o volume daquele som; segurar o cartão silencia (MUDO). Os cartões também são alvos do MIDI Learn.
- **Deck**, embaixo: o ritmo, os botões do arranjador (INTRO, A, B, VIRADA, FINAL, SYNC), o modo do acompanhamento e o teclado. No celular ele tem três alturas, CHEIO (arpejador, segurar, oitava, bend, modulação e o teclado com velocity pela altura do toque), COMPACTO (oitava e teclado) e MÍNIMO (só o arranjador, com ⌨ para voltar): toque na alça ou arraste. Cada módulo lembra a sua altura. No tablet o deck fica sempre CHEIO.

Os módulos ocupam o meio da tela:

- **PALCO**, para tocar: oito macros (Brilho, Corpo, Ataque, Cauda, Calor, Movimento, Ritmo, Espaço) em volta de um retrato do som. No motor analógico cada macro move parâmetros de verdade; no FM ela é relativa ao que o preset tem, porque um patch de seis operadores não tem um único "brilho".
- **SOM**, para editar: uma faixa de famílias coloridas, cada uma com uma miniatura viva, e abaixo os cartões da família escolhida. No analógico: Fonte, Filtro, Amp · Voz, Movimento, Efeitos e Arp; no FM: Algoritmo, Operadores, Pitch · LFO, Efeitos e Arp. Os 263 parâmetros do motor estão num cartão ou na barra superior, a no máximo dois toques. Com o deck CHEIO no celular a área fica baixa, então as faixas encolhem e os cartões rolam.
- **RITMO**, **ACOMP** e **MIX**, descritos abaixo.

<table>
  <tr>
    <td width="50%"><img src="docs/screenshots/15-som.png" alt="Módulo SOM, família Algoritmo"><br><sub><b>SOM</b>: o editor com o deck CHEIO embaixo; o cartão SOM aceso mostra o módulo aberto.</sub></td>
    <td width="50%"><img src="docs/screenshots/16-tablet-ritmo.png" alt="RITMO num tablet"><br><sub><b>Tablet</b> (1280 × 800 dp): o RITMO mostra todas as trilhas e o deck fica sempre CHEIO.</sub></td>
  </tr>
</table>

Cada controle mostra o que faz com o som agora, com a representação que combina com ele: o nível de um oscilador brilha conforme o que soa, a afinação fina pulsa na velocidade do batimento, o corte do filtro mostra um ponteiro fantasma onde ele realmente está (depois do envelope e do LFO), os knobs de A, D, S e R acendem no estágio em que a nota está, o drive esquenta a cor, cada efeito tem seu desenho. As cores marcam a família; os seis operadores FM têm uma cor cada, igual no diagrama, nos blocos e nos knobs. O motor ainda não informa seu estado interno, então envelopes, LFOs, arpejador, ecos e cauda do reverb são reconstruídos na tela a partir das notas que chegam e dos parâmetros: é uma aproximação para desenhar, não uma medição do áudio.

### Motor analógico

Três osciladores, quatro modelos de filtro, dois envelopes, dois LFOs, poly-mod e seis efeitos.

<table>
  <tr>
    <td width="50%"><img src="docs/screenshots/02-painel-fonte.png" alt="SOM, família Fonte"><br><sub><b>Fonte</b>: três osciladores, cada um com a própria forma de onda desenhada, e o mixer.</sub></td>
    <td width="50%"><img src="docs/screenshots/03-painel-filtro.png" alt="SOM, família Filtro"><br><sub><b>Filtro</b>: curva de resposta ao vivo com os harmônicos da nota, passa-altas e o envelope do filtro.</sub></td>
  </tr>
  <tr>
    <td width="50%"><img src="docs/screenshots/04-painel-efeitos.png" alt="SOM, família Efeitos com os efeitos ligados"><br><sub><b>Efeitos</b>: os seis de uma vez, cada um com o desenho do que faz com a onda.</sub></td>
    <td width="50%"><img src="docs/screenshots/05-browser.png" alt="Navegador de presets"><br><sub><b>Presets</b>: 64 de fábrica, os seus, favoritos, busca, importar e exportar.</sub></td>
  </tr>
</table>

### Motor FM compatível com o DX7

Seis operadores, 32 algoritmos, envelopes de 4 taxas e 4 níveis, escala de teclado, LFO e envelope de pitch, como no DX7. Os 256 sons dos cartuchos de fábrica estão no navegador, e qualquer cartucho `.syx` de 32 vozes pode ser importado ou exportado. Os efeitos, o arpejador e o MIDI são os mesmos do motor analógico.

<table>
  <tr>
    <td width="50%"><img src="docs/screenshots/07-fm-algo.png" alt="SOM, família Algoritmo"><br><sub><b>Algoritmo</b>: o diagrama com cada operador na sua cor, o laço de feedback, e os interruptores dos operadores. Tocar num operador abre a edição dele.</sub></td>
    <td width="50%"><img src="docs/screenshots/06-browser-dx7.png" alt="Navegador com o cartucho DX7 ROM1A"><br><sub><b>Cartuchos</b>: ROM1A a ROM4B, 32 vozes cada, com os nomes originais.</sub></td>
  </tr>
  <tr>
    <td width="50%"><img src="docs/screenshots/08-fm-operadores.png" alt="SOM, família Operadores"><br><sub><b>Operadores</b>: seis blocos com o envelope de cada um e, para o escolhido, frequência, envelope e escala de teclado.</sub></td>
    <td width="50%"><img src="docs/screenshots/10-fm-pitch.png" alt="SOM, família Pitch · LFO"><br><sub><b>Pitch · LFO</b>: envelope de pitch, LFO e o roteamento da roda, do aftertouch e do breath.</sub></td>
  </tr>
</table>

### Bateria eletrônica

O módulo **RITMO** tem a bateria, com um sequenciador de 16 trilhas e dez kits. Nenhuma amostra: cada peça é sintetizada na hora por um de 15 modelos (bumbo e caixa analógicos no estilo 808 e 909, tons, palmas, metais de seis osciladores quadrados para chimbal e prato, cowbell, aro, FM com dois pares de operadores e modelos modais de membrana e caixa com esteira). Uma etapa de "era digital" (taxa de amostragem, bits e compressão µ-law) aproxima o som das máquinas de 8 bits dos anos 80, e a bateria tem o próprio bus: saturação, compressor e uma sala com gate.

- **Kits de fábrica**: Ritmo 808, Ritmo 909, Linn, DMX, Ritmo 707, Rock, Jazz baqueta, Jazz escovinha, Estúdio e Latino. São sons inspirados nessas máquinas e estilos, feitos do zero, sem amostras nem ROMs.
- **Sequenciador**: até 64 passos, cada trilha com o próprio comprimento (polirritmo), swing, velocity, acento, flam, ratchet (até 4x), probabilidade e microtiming por passo; mute e solo; a troca de padrão espera o fim do compasso.
- **Só as trilhas com notas**: no celular, quando as linhas não cabem, a grade mostra as trilhas que têm notas na parte, a selecionada e as que você tocou; **+ trilha** abre a lista das escondidas. As linhas não mudam enquanto o dedo está na grade.
- **Pads na tela e REC**: os pads tocam na hora; com REC ligado, o que você toca entra no passo mais próximo.
- **MIDI**: a bateria escuta o canal 10 (configurável) com o mapa General MIDI (36 bumbo, 38 caixa, 42 chimbal…). O arpejador do synth segue o BPM da bateria enquanto ela toca.

<table>
  <tr>
    <td width="50%"><img src="docs/screenshots/11-ritmo.png" alt="Módulo RITMO com a grade e os pads"><br><sub><b>RITMO</b>: PADRÕES ou PERCUSSÃO, as partes do ritmo, a grade e os pads. Quando as trilhas não cabem, a grade mostra só as que têm notas; "+ trilha" traz as outras.</sub></td>
    <td width="50%"><img src="docs/screenshots/12-bateria-peca.png" alt="Editor de uma peça da bateria"><br><sub><b>Peça</b>: modelo, afinação, decay, era e os parâmetros do modelo, com a forma de onda da última batida.</sub></td>
  </tr>
</table>

### Ritmos e arranjador

O seletor **RITMO** traz 40 ritmos de fábrica, 16 do Brasil (samba, samba-enredo, pagode, bossa nova, baião, xote, forró, xaxado, frevo, maracatu, ijexá, axé, samba-rock, sertanejo, sertanejo universitário, MPB balada) e 24 do resto do mundo (rock, pop, punk, shuffle, country, funk, disco, house, hip-hop, reggae, soul, gospel, salsa, cha-cha, bolero, tango, jazz…). Cada ritmo tem oito partes, como nos teclados arranjadores: **INTRO**, as variações **A** e **B**, quatro viradas (A→A, A→B, B→A, B→B) e **FINAL**. A troca de variação passa pela virada no fim do compasso; o FINAL para a bateria sozinho; com **SYNC** armado, a primeira nota que você toca dá a partida.

- **16 trilhas**: as 10 da bateria e 6 de percussão (surdo, tamborim, pandeiro, agogô, ganzá, cuíca, congas, bongô, timbales, clave e outras receitas), todas sintetizadas, com articulação por passo (tapa, platinela, abafado, aro…).
- **Cada ritmo traz o kit**, a menos que o cadeado do kit esteja fechado.
- **A grade edita a parte selecionada**; a primeira edição de um ritmo de fábrica cria uma cópia "Nome (meu)" em Meus ritmos, que dá para renomear, exportar e importar.
- **Os botões do arranjador** ficam no deck, visíveis em todos os módulos, e podem ser aprendidos pelo MIDI Learn.

### Acompanhamento harmônico

Além da bateria, cada ritmo traz um arranjo de **baixo**, **acorde** e **pad**, tocados por três camadas do synth com presets do próprio Volt. O modo fica no deck (MAN / AUTO / SPLIT) e no módulo **ACOMP**:

- **MANUAL**: só a bateria acompanha; o teclado inteiro toca o synth.
- **AUTO**: o harmonizador ouve a melodia, descobre o tom (ou usa o tom travado no cadeado) e escolhe os acordes nos tempos de troca do ritmo.
- **SPLIT**: abaixo do ponto de divisão (F#3 por padrão; **APRENDER SPLIT** muda) a mão esquerda faz os acordes, dedilhados em qualquer inversão ou com atalhos de 1 dedo; acima, a melodia toca o synth. Com **MEMÓRIA**, o acorde continua depois de soltar.

O módulo **ACOMP** tem duas páginas: **CAMADAS** (o modo, o acorde, o tom travado ou o ponto de divisão, e o som, o nível, o mudo e a oitava de cada camada, com a trava de timbres) e **HARMONIA** (as trilhas BAI/ACO/PAD de cada parte: graus, aproximações, ligaduras). O acorde aparece também no cartão ACOMP e no deck, e os comandos podem ser aprendidos pelo MIDI Learn.

O módulo **MIX** tem os volumes do INSTRUMENTO, da BATERIA e do ACOMP (e do baixo, do acorde e do pad), em dB, com mudo e medidor, guardados na sessão e independentes do preset, do kit e do ritmo; cada fader pode ser aprendido pelo MIDI Learn. No celular os faders ficam deitados, um por linha; no tablet, em pé.

<table>
  <tr>
    <td width="50%"><img src="docs/screenshots/13-acomp.png" alt="Módulo ACOMP, página CAMADAS"><br><sub><b>ACOMP</b>: o modo e o acorde em cima, as três camadas e a trava de timbres.</sub></td>
    <td width="50%"><img src="docs/screenshots/14-mix.png" alt="Módulo MIX no celular"><br><sub><b>MIX</b>: os três buses e as três camadas; toque duplo volta ao padrão.</sub></td>
  </tr>
</table>

## Estado

Versão 1.5.0. Motor analógico (planos 1 a 5): motor C++ de 16 vozes (3 osciladores, filtro Ladder / Roland 12 dB / Roland 24 dB / Prophet, 2 envelopes, 2 LFOs, poly-mod, modos poly/mono/legato/unison), saída de áudio Oboe de baixa latência, entrada MIDI USB com mapa de controladores de fábrica, a tela de toque (PALCO para tocar e SOM para editar, com famílias coloridas, knobs, desenhos e envelopes ao vivo), presets (64 de fábrica nivelados por medição, os seus, navegador, favoritos, importar/exportar, sessão restaurada), MIDI Learn, seis efeitos (distorção, phaser, flanger, chorus, delay, reverb), arpejador, teclado deslizante na tela e polifonia que cai sozinha quando o celular não acompanha (com teto manual de 8, 12 ou 16 vozes em ⋮). Há ainda ícone, "Sobre o Volt" e exportação de log.

Motor FM de 6 operadores compatível com o DX7 (plano 6; núcleo msfa, extraído do Dexed pelo projeto Synth_Dexed), com os 32 algoritmos, o editor completo (famílias ALGORITMO · OPERADORES · PITCH · LFO), leitura e gravação de `.syx` (cartucho de 32 vozes e voz única) e aftertouch e breath vindos do MIDI. O que foi verificado: testes no PC (as 256 vozes dos cartuchos de fábrica soam, sem NaN e sem aperto do limitador, e a saída do motor coincide com a do msfa chamado direto), as telas e a importação e exportação de `.syx` no emulador, e o build do GitHub Actions a partir de um clone novo. No aparelho (Galaxy S25 Ultra com um Yamaha CK61), o autor testou e relatou que está funcionando; **não houve avaliação voz por voz, nem medição de CPU do FM no celular**.

Bateria eletrônica (versão 1.2.0): 12 modelos sintetizados, 8 kits de fábrica, sequenciador de 12 trilhas com REC e pads, canal MIDI 10 e bus próprio. Verificado por testes no PC (cada peça de cada kit soa e morre, níveis do groove dentro de uma janela, nenhuma alocação no áudio, 3,5 % de um núcleo com 12 vozes por semicolcheia) e pela tela no emulador. No Galaxy S25 Ultra a tela funciona e a bateria tocando usa 4 % da carga do motor, sem estouros. **Os kits foram nivelados por medição; ninguém ainda os ouviu com atenção, e os pads, o REC e o MIDI não foram testados no aparelho** (veja os passos 37 a 47 de `docs/DEVICE-TEST.md`). Para ouvir no PC: `.\tools\render-presets.ps1 -Drums`.

Arranjador de ritmos (versão 1.3.0): 40 ritmos com intro, variações A/B, viradas e final, 6 trilhas de percussão e três modelos novos (pandeiro, chocalho, cuíca). Verificado por testes no PC (318 do motor, 366 da JVM; os 40 ritmos renderizam sem estourar; o pior caso usa 5,9 % de um núcleo) e no emulador com a geometria do S25 Ultra (intro, viradas, final, sync, trava de kit, cópia "(meu)"). No Galaxy S25 Ultra (via adb) o arranjador fez intro, virada, final e sync, e o Samba com 6 percussões usa 4 % da carga do motor, sem estouros. **Ninguém ouviu os ritmos ainda** (passos 48 a 60 de `docs/DEVICE-TEST.md`). Para ouvir no PC: `.\tools\render-presets.ps1 -Ritmos`.

Acompanhamento harmônico (versão 1.4.0): baixo, acorde e pad em três camadas do synth, nos modos MANUAL, AUTO (harmonizador tonal) e SPLIT (acordes na mão esquerda), com as trilhas tonais nos 40 ritmos. Verificado por testes no PC (404 do motor, inclusive ponta a ponta pelo motor; o AUTO acerta pelo menos 80 % dos acordes das melodias de teste entre 92 e 137 BPM; as três camadas cheias somam até 4,6 % de um núcleo sobre o synth com a bateria) e no emulador com a geometria do S25 Ultra. No Galaxy S25 Ultra (via adb) o SPLIT leu o acorde e deu a partida, e o Samba com as três camadas usa 4 % da carga do motor, sem estouros. **Ninguém ouviu ainda** (passos 61 a 72 de `docs/DEVICE-TEST.md`). Para ouvir no PC: `.\tools\render-presets.ps1 -Ritmos` e `-Harmonizador`.

Tela reorganizada (versão 1.5.0): barra de cima global, cartões ao vivo, deck com o arranjador e o teclado em três alturas, os módulos PALCO, SOM, RITMO, ACOMP e MIX, e layout de tablet. Verificado por 509 testes da JVM e no emulador, com a geometria de um celular (914 × 411 dp e ~830 dp de largura) e de um tablet (1280 × 800 dp): os quatro módulos abrem pelos cartões, a alça muda a altura do deck, arrastar o cartão muda o volume, segurar silencia, o "+ trilha" traz uma trilha escondida. **Não foi visto num celular de verdade nem num tablet de verdade** (passos 75 a 86 de `docs/DEVICE-TEST.md`).

O que foi e o que não foi testado: o motor e os 64 presets são medidos por testes no PC (soam, não geram NaN, liberam as vozes, nível dentro de uma janela); a tela foi vista no emulador. **No aparelho, só foram ouvidos os 10 primeiros presets e o caminho CK61 → som (plano 1).** Os outros 54 presets, os efeitos, o arpejador, o teclado na tela, o MIDI Learn e a polifonia sob carga ainda não foram avaliados no celular: veja `docs/DEVICE-TEST.md`, `docs/PRESET-REVIEW.md` e `docs/NOTES.md`.

## Ouvir os presets no PC

```powershell
.\tools\render-presets.ps1           # gera build\render\*.wav e abre build\render\index.html, com um player por preset
.\tools\render-presets.ps1 -Stress   # custo de CPU de cada preset com 16 notas
```

Anote o veredito de cada um em `docs/PRESET-REVIEW.md`.

## Versão de release

```powershell
.\tools\make-keystore.ps1            # uma vez: o keytool pede as senhas
# crie keystore.properties na raiz (modelo no topo do script; o arquivo não vai para o git)
.\gradlew.bat :app:assembleRelease    # app\build\outputs\apk\release\app-release.apk
```

**Faça backup do `.jks` e das senhas**: sem eles nenhuma versão futura consegue atualizar o app instalado. Sem `keystore.properties` o Gradle gera `app-release-unsigned.apk`, que o Android não instala. O debug usa outro id (`com.criapix.volt.debug`, "Volt dev") e convive com o release.

### Release automática (GitHub Actions)

O workflow [Release APK](.github/workflows/release.yml) compila, roda os testes Kotlin, assina o APK e o publica numa Release do GitHub, com o arquivo `.sha256` ao lado.

```powershell
# uma vez, depois de criar a chave e o keystore.properties (acima):
.\tools\set-release-secrets.ps1      # guarda a chave e as senhas nos segredos do repositório (as senhas não aparecem na tela)

# a cada versão: suba versionName e versionCode em app\build.gradle.kts, faça o commit e crie a tag igual à versão
git tag v1.1.0
git push origin v1.1.0              # o Actions publica a release com volt-1.1.0.apk
```

A tag precisa ser igual ao `versionName` (`v1.1.0` para `"1.1.0"`); se não for, o workflow falha antes de compilar. Tags com hífen (`v1.2.0-rc1`) viram pré-lançamento. Em **Actions → Release APK → Run workflow** há uma compilação de teste que guarda o APK só como artefato, sem criar release (sem os segredos ela sai **sem assinatura**, só para conferir o build).

## Compilar (Windows, PowerShell)

```powershell
git submodule update --init          # sst-filters, sst-basic-blocks, sst-effects, fmt, simde
. .\tools\env.ps1                    # MSVC do VS 2022 Build Tools, JAVA_HOME, ANDROID_HOME
.\tools\test-engine.ps1              # compila e roda os testes do motor no PC
.\gradlew.bat :app:testDebugUnitTest :app:assembleDebug
```

O APK de debug sai em `app\build\outputs\apk\debug\app-debug.apk`.

## Teclado MIDI

Conecte o teclado por cabo USB (celular como host) antes ou depois de abrir o app; a tela mostra "MIDI: N conectado(s)" e a última mensagem recebida. Mapa de fábrica: modulação (CC 1), volume (CC 7), sustain (CC 64), ressonância (CC 71), cutoff (CC 74), release (CC 72), ataque (CC 73) e decay (CC 75) do envelope de amplitude, reverb (CC 91), chorus (CC 93) e phaser (CC 95; mexer acima de zero liga o efeito), pitch bend, e CC 120/123 como pânico.

**MIDI Learn.** Toque no botão MIDI da barra superior: o app entra no modo aprender (botão laranja "APRENDER"). Toque num controle da tela (knob, seletor, botão, ◀ ▶ ou Pânico) e depois mexa num controle do teclado; a associação vale na hora e fica salva. Notas só podem ser associadas a ações (preset anterior, próximo, pânico). Uma associação aprendida vale mais que o mapa de fábrica. A **captura suave** evita saltos: depois de trocar de preset, o controle só assume o parâmetro quando passa pelo valor atual (a tela diz até onde levá-lo); dá para desligá-la. O **Program Change** carrega o preset na posição correspondente da biblioteca. O mapa (lista de associações, canal Omni ou 1–16, captura suave, última mensagem) fica em ⋮ → Controle MIDI, ou em "Mapa…" no modo aprender.

## Presets

Os presets do usuário ficam dentro do app (pasta privada); use **Exportar** no navegador de presets para fazer backup e **Importar** para trazê-los de volta. Um preset é um arquivo JSON com `name`, `category` e `params`, que mapeia o nome permanente de cada parâmetro ao seu valor real (Hz, segundos, semitons); o que faltar assume o padrão do motor. Os presets de fábrica são somente leitura: para alterar um, salve como novo.

## Cartuchos do DX7

Os 8 cartuchos de fábrica do DX7 (ROM1A a ROM4B, 256 vozes) são dados da Yamaha e **não fazem parte deste repositório**. Para tê-los no navegador de presets, coloque os seus `rom1a.syx` … `rom4b.syx` (ou qualquer banco `.syx` de 32 vozes) em `app/src/main/assets/dx7/` antes de compilar: cada arquivo vira uma prateleira "DX7 NOME". Sem eles o app funciona do mesmo jeito, e **Importar** aceita qualquer `.syx` em tempo de execução. Os testes que dependem dos cartuchos são pulados quando a pasta está vazia. Detalhes em [docs/DX7-CARTUCHOS.md](docs/DX7-CARTUCHOS.md).

## Licença

GPL-3.0-or-later (arquivo `LICENSE`). Bibliotecas de terceiros, em `third_party/`:
- Oboe: Apache 2.0
- sst-filters: GPL-3
- sst-basic-blocks: GPL-3
- sst-effects: GPL-3
- fmt: MIT
- simde: MIT
- Synth_Dexed (núcleo msfa do motor FM): arquivos usados sob Apache 2.0; o projeto como um todo é GPL-3

Design: [docs/plans/2026-11-11-volt-design.md](docs/plans/2026-11-11-volt-design.md)
