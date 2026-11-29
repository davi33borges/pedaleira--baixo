# SonarBass

Pedaleira digital para contrabaixo no Android. O baixo entra por uma placa de áudio USB, passa pela
cadeia de efeitos e sai processado, com o menor atraso possível (Oboe, C++).

**Efeitos (prioridades 1 e 2):** afinador, noise gate, compressor (limpo/óptico/FET), octaver,
overdrive/bass drive/fuzz, EQ paramétrico de 5 bandas, preamp/amp (vintage/moderno/valvulado),
caixa (1x15, 4x10, 8x10, 2x10) ou IR próprio (.wav), chorus, delay com tap tempo e reverb (sala, hall, plate, spring).

- Cada efeito tem todos os controles, liga/desliga suave, volume de saída e pode mudar de lugar na cadeia
- Blend limpo/processado e preservação dos graves nos efeitos de distorção, modulação e octave
- Presets com nome, troca rápida de preset, tap tempo
- Controle opcional por MIDI (USB ou Bluetooth): liga/desliga, knobs, presets, tap, afinador
- Escolha da placa de entrada e saída, canal da placa, ganho, latência e uso da CPU na tela

Cada envio para `main` gera o APK (`SonarBass.apk`) na página Releases.
