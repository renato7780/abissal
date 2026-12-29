# Abissal

Sintetizador VST3 de sub-bass, monofônico, com 32 presets em 7 categorias (Sub puro, 808, Reese, Wobble, FM, Pluck e Pesado).

## Instalar

1. No GitHub, abra **Actions**, clique na última execução de "Gerar VST3" e baixe `Abissal-Windows` ou `Abissal-Mac`.
2. Descompacte e copie `Abissal.vst3` para:
   - Windows: `C:\Program Files\Common Files\VST3`
   - Mac: `/Library/Audio/Plug-Ins/VST3`
3. No Live, abra **Preferências > Plug-Ins**, ative as pastas de sistema VST3 e clique em **Rescan**.

O plugin não tem assinatura paga. Se o Mac bloquear, rode no Terminal:
`sudo xattr -dr com.apple.quarantine /Library/Audio/Plug-Ins/VST3/Abissal.vst3`

## Usar

- Toque entre C0 e C2 (numeração do Live). É ali que fica o sub.
- Notas sobrepostas deslizam de uma para a outra, no tempo definido em **Glide**.
- **Sub limpo** soma um seno sem saturação nem filtro, para manter o grave firme em sons sujos.
- **Sortear** cria um som novo. O wobble segue o BPM do Live, e a mod wheel aumenta a profundidade.
- Duplo clique em um knob volta ao valor padrão.

## Compilar

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release

`AbissalTests <pasta>` roda os testes e grava um WAV de demonstração. `AbissalTests --calibrar` calcula o ganho que nivela os presets.

## Licença do JUCE

O plugin usa o [JUCE 9](https://juce.com/get-juce/), oferecido sob AGPLv3 ou licença comercial. Verifique qual se aplica antes de distribuir ou vender.
