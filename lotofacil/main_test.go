package main

import (
	"archive/zip"
	"encoding/json"
	"errors"
	"fmt"
	"net/http"
	"net/http/httptest"
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"testing"
)

func dezenas(l loteria, n int) (d []string) {
	if l.milhar {
		return []string{fmt.Sprintf("0%05d", 10000+n), "000007", "000008", "000009", "000010"}
	}
	for i := 0; i < l.sorteadas; i++ {
		d = append(d, fmt.Sprintf("%02d", (n+i)%l.dezenas+1))
	}
	return
}

// rateio devolve as faixas fora de ordem: a maior sem ganhador e as outras com 10 a mais cada.
func rateio(l loteria, campo string) (r []map[string]any) {
	for f := l.faixas; f >= 1; f-- {
		r = append(r, map[string]any{"faixa": f, campo: (f - 1) * 10, "valorPremio": float64(f-1) * 2.5})
	}
	return
}

// servidor imita a Caixa em /c (até o concurso total) e o espelho em /e (atrasado em 2).
func servidor(t *testing.T, total int, caixaOK, espelhoOK bool) *int {
	pedidos := 0
	s := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		pedidos++
		p := strings.Split(r.URL.Path[1:], "/") // fonte, loteria, concurso
		l := lotofacil
		for _, x := range loterias {
			if p[1] == x.id {
				l = x
			}
		}
		if p[0] == "e" {
			if !espelhoOK {
				w.WriteHeader(500)
				return
			}
			var js []map[string]any
			for n := total - 2; n >= 1; n-- {
				js = append(js, map[string]any{"concurso": n, "data": "29/09/2003", "dezenas": dezenas(l, n), "premiacoes": rateio(l, "ganhadores")})
			}
			json.NewEncoder(w).Encode(js)
			return
		}
		if !caixaOK {
			w.WriteHeader(403)
			return
		}
		n := total
		if len(p) == 3 {
			n, _ = strconv.Atoi(p[2])
		}
		json.NewEncoder(w).Encode(map[string]any{"numero": n, "dataApuracao": "29/09/2003", "listaDezenas": dezenas(l, n), "listaRateioPremio": rateio(l, "numeroDeGanhadores")})
	}))
	t.Cleanup(s.Close)
	caixa, espelho, espera = s.URL+"/c/", s.URL+"/e/", 0
	return &pedidos
}

func TestAtualizar(t *testing.T) {
	for _, c := range []struct {
		nome               string
		caixaOK, espelhoOK bool
		quer               int
	}{{"tudo no ar", true, true, 80}, {"sem espelho", true, false, 80}, {"sem Caixa", false, true, 78}} {
		for _, l := range loterias {
			t.Run(c.nome+" "+l.nome, func(t *testing.T) {
				servidor(t, 80, c.caixaOK, c.espelhoOK)
				h := historico{}
				if err := l.atualizar(h); err != nil || len(h) != c.quer {
					t.Fatalf("len=%d err=%v", len(h), err)
				}
				if p := h[5].premios; l.faixas > 0 && (len(l.semPremios(h)) != 0 || p[0].ganhadores != 0 || p[1] != (premio{10, 2.5})) {
					t.Fatalf("sem prêmios: %v; concurso 5: %v", l.semPremios(h), p)
				}
			})
		}
	}
	servidor(t, 80, false, false)
	pasta := t.TempDir()
	if _, err := rodar(pasta, "", false); err == nil {
		t.Fatal("esperava erro sem nenhuma fonte")
	}
	if e, _ := os.ReadFile(filepath.Join(pasta, "estado.js")); !strings.Contains(string(e), `"pronto":true`) || !strings.Contains(string(e), "Verifique a internet") {
		t.Fatalf("a tela não receberia o erro: %s", e)
	}
}

func TestRodarGuardaEUsaOffline(t *testing.T) {
	pasta := t.TempDir()
	servidor(t, 80, true, true)
	if _, err := rodar(pasta, "", false); err != nil {
		t.Fatal(err)
	}
	pedidos := servidor(t, 80, true, true)
	if _, err := rodar(pasta, "", false); err != nil || *pedidos != len(loterias) {
		t.Fatalf("segunda execução fez %d pedidos, err=%v", *pedidos, err)
	}
	servidor(t, 80, false, false)
	if _, err := rodar(pasta, "", false); err != nil {
		t.Fatal("offline deveria usar o histórico salvo:", err)
	}
	b, _ := os.ReadFile(filepath.Join(pasta, "palpites.html"))
	html := string(b)
	for _, quer := range []string{"\n80,29/09/2003,6 7 8 9 10 11 12 13 14 15 16 17 18 19 20,0:0.00 10:2.50 20:5.00 30:7.50 40:10.00\n", "\n80,29/09/2003,21 22 23 24 25 26,0:0.00 10:2.50 20:5.00\n</script>"} {
		if !strings.Contains(html, quer) {
			t.Fatalf("faltou na página: %q", quer)
		}
	}
}

func TestDezenasInvalidas(t *testing.T) {
	for _, l := range []loteria{lotofacil, megasena} {
		d := dezenas(l, 1)
		if _, err := l.novoConcurso(1, "29/09/2003", d[1:]); err == nil {
			t.Fatal("aceitou dezena a menos")
		}
		d[0] = d[1]
		if _, err := l.novoConcurso(1, "29/09/2003", d); err == nil {
			t.Fatal("aceitou dezena repetida")
		}
		d[0] = strconv.Itoa(l.dezenas + 1)
		if _, err := l.novoConcurso(1, "29/09/2003", d); err == nil {
			t.Fatal("aceitou dezena fora do volante")
		}
	}
}

func planilhaDe(t *testing.T, l loteria) string {
	caminho := filepath.Join(t.TempDir(), "p.xlsx")
	f, _ := os.Create(caminho)
	z := zip.NewWriter(f)
	w, _ := z.Create("xl/sharedStrings.xml")
	fmt.Fprint(w, `<sst xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main"><si><t>Bola</t></si><si><r><t>29/09/</t></r><r><t>2003</t></r></si></sst>`)
	w, _ = z.Create("xl/worksheets/sheet1.xml")
	fmt.Fprint(w, `<worksheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main"><sheetData><row>`)
	fmt.Fprint(w, strings.Repeat(`<c t="s"><v>0</v></c>`, l.sorteadas), `</row><row><c><v>1</v></c><c t="s"><v>1</v></c>`)
	for i, d := range dezenas(l, 1) {
		if i%2 == 0 {
			fmt.Fprintf(w, `<c><v>%s</v></c>`, d)
		} else {
			fmt.Fprintf(w, `<c t="inlineStr"><is><t>%s</t></is></c>`, d)
		}
	}
	fmt.Fprint(w, `<c><v>5</v></c></row></sheetData></worksheet>`)
	z.Close()
	f.Close()
	return caminho
}

func TestPlanilha(t *testing.T) {
	for _, l := range []loteria{lotofacil, megasena} {
		achada, h, err := importar(planilhaDe(t, l))
		if err != nil || achada != l || len(h) != 1 || h[1].dezenas[0] != 2 {
			t.Fatalf("%s: %v %v %v", l.nome, achada, h, err)
		}
	}
	if _, _, err := importar(planilhaDe(t, loteria{sorteadas: 5, dezenas: 80})); err == nil {
		t.Fatal("aceitou planilha da Quina")
	}
	// Sem internet, a planilha de um jogo basta para abrir a página.
	servidor(t, 80, false, false)
	if _, err := rodar(t.TempDir(), planilhaDe(t, megasena), false); err != nil {
		t.Fatal(err)
	}
}

func TestCompletaPremiosDaVersaoAnterior(t *testing.T) {
	for _, espelhoOK := range []bool{true, false} {
		servidor(t, 80, true, espelhoOK)
		texto := ""
		for n := 1; n <= 80; n++ {
			texto += fmt.Sprintf("%d,29/09/2003,%s\n", n, strings.Join(dezenas(megasena, n), " "))
		}
		h, err := megasena.lerHistorico(texto)
		if err != nil {
			t.Fatal(err)
		}
		if err := megasena.atualizar(h); err != nil {
			t.Fatal(err)
		}
		quer := 0
		if !espelhoOK {
			quer = 30 // sem a fonte alternativa, completa só os recentes
		}
		if n := len(megasena.semPremios(h)); n > quer {
			t.Fatalf("espelho=%v: %d concursos sem prêmios", espelhoOK, n)
		}
		de, err := megasena.lerHistorico(megasena.texto(h))
		if err != nil || megasena.texto(de) != megasena.texto(h) {
			t.Fatal("o histórico não sobrevive a gravar e ler:", err)
		}
	}
}

func TestApuracaoPendente(t *testing.T) {
	if c := megasena.comPremios(concurso{}, make([]premio, 3)); c.premios != nil {
		t.Fatal("aceitou apuração zerada")
	}
}

func TestMilharDoPrimeiroPremio(t *testing.T) {
	for bilhete, quer := range map[string]int{"033701": 3701, "030000": 0, "005349": 5349, "0042": 42} {
		if c, err := federal.novoConcurso(1, "23/12/2026", []string{bilhete, "079844"}); err != nil || c.dezenas[0] != quer {
			t.Fatalf("%s: %v %v", bilhete, c.dezenas, err)
		}
	}
	if _, err := federal.novoConcurso(1, "23/12/2026", []string{"000000"}); !errors.Is(err, errSemResultado) {
		t.Fatal("aceitou extração zerada:", err)
	}
	h, err := federal.lerHistorico("7,23/12/2026,0042\n9,24/09/2011,0000\n")
	if err != nil || federal.texto(h) != "7,23/12/2026,0042\n9,24/09/2011,0000\n" {
		t.Fatalf("%q %v", federal.texto(h), err)
	}
}
