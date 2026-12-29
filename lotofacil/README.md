# Palpites das Loterias

Programa para Windows que monta palpites com as dezenas que mais saíram na Lotofácil e na Mega-Sena, e com as milhares que mais saíram no 1º prêmio do Jogo do Bicho (extração Federal, que usa a Loteria Federal).

## Usar

Abra `PalpitesLoterias.exe`. Ele abre em uma janela própria (usa o Edge ou o Chrome do computador) e baixa os resultados que faltam. O menu à esquerda troca de loteria e de tela. Em **Ganhadores** ficam todos os concursos, com o número de ganhadores e o valor de cada faixa. Clique nas dezenas do volante para montar o seu jogo. Sem internet, usa o histórico da última vez.

O programa não tem assinatura paga. Se o Windows mostrar "O Windows protegeu o computador", clique em **Mais informações** e em **Executar assim mesmo**.

**Salvar em PDF** grava o palpite ou os jogos gerados na pasta de downloads do navegador. **Pesquisar em todos os concursos** mostra quando as dezenas escolhidas já saíram.

Se o download falhar, baixe a planilha de resultados da Lotofácil ou da Mega-Sena no site da Caixa e arraste o arquivo para cima do programa.

O histórico fica em `%APPDATA%\PalpitesLotofacil`.

## O que ele faz e o que não faz

O palpite são as dezenas mais frequentes no período escolhido. No empate, vale a que saiu mais recentemente. A própria página testa o método nos concursos passados e compara com jogos ao acaso.

Os sorteios são aleatórios e independentes: frequência passada não aumenta a chance de ganhar. Um jogo de 15 dezenas tem 1 chance em 3.268.760 de fazer 15 acertos na Lotofácil, e um de 6 dezenas tem 1 em 50.063.860 de acertar a sena, seja qual for a combinação.

## Compilar

    go test ./...
    GOOS=windows GOARCH=amd64 go build -trimpath -ldflags "-s -w -H windowsgui" -o PalpitesLoterias.exe .

O ícone está em `icone_windows_amd64.syso`, gerado de `icone.ico` com `rsrc -ico icone.ico -arch amd64 -o icone_windows_amd64.syso` (github.com/akavel/rsrc). A fonte Figtree, embutida na página, usa a SIL Open Font License 1.1.
