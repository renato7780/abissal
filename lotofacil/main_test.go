package main

import (
	"archive/zip"
	"encoding/json"
	"fmt"
	"net/http"
	"net/http/httptest"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

func dezenas(n int) (d []string) {
	for i := 0; i < 15; i++ {
		d = append(d, fmt.Sprintf("%02d", (n+i)%25+1))
	}
	return
}

// servidor imita a Caixa em /c (até o concurso total) e o espelho em /e (atrasado em 2).
func servidor(t *testing.T, total int, caixaOK, espelhoOK bool) *int {
	pedidos := 0
	s := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		pedidos++
		if r.URL.Path == "/e" {
			if !espelhoOK {
				w.WriteHeader(500)
				return
			}
			var js []map[string]any
			for n := total - 2; n >= 1; n-- {
				js = append(js, map[string]any{"concurso": n, "data": "29/09/2003", "dezenas": dezenas(n)})
			}
			json.NewEncoder(w).Encode(js)
			return
		}
		n := total
		fmt.Sscanf(r.URL.Path, "/c/%d", &n)
		if !caixaOK {
			w.WriteHeader(403)
			return
		}
		json.NewEncoder(w).Encode(map[string]any{"numero": n, "dataApuracao": "29/09/2003", "listaDezenas": dezenas(n)})
	}))
	t.Cleanup(s.Close)
	caixa, espelho, espera = s.URL+"/c", s.URL+"/e", 0
	return &pedidos
}

func TestAtualizar(t *testing.T) {
	for _, c := range []struct {
		nome               string
		caixaOK, espelhoOK bool
		quer               int
	}{{"tudo no ar", true, true, 80}, {"sem espelho", true, false, 80}, {"sem Caixa", false, true, 78}} {
		t.Run(c.nome, func(t *testing.T) {
			servidor(t, 80, c.caixaOK, c.espelhoOK)
			h := historico{}
			if err := atualizar(h); err != nil || len(h) != c.quer {
				t.Fatalf("len=%d err=%v", len(h), err)
			}
		})
	}
	servidor(t, 80, false, false)
	if atualizar(historico{}) == nil {
		t.Fatal("esperava erro sem nenhuma fonte")
	}
}

func TestRodarGuardaEUsaOffline(t *testing.T) {
	pasta := t.TempDir()
	servidor(t, 80, true, true)
	if err := rodar(pasta, "", false); err != nil {
		t.Fatal(err)
	}
	pedidos := servidor(t, 80, true, true)
	if err := rodar(pasta, "", false); err != nil || *pedidos != 1 {
		t.Fatalf("segunda execução fez %d pedidos, err=%v", *pedidos, err)
	}
	servidor(t, 80, false, false)
	if err := rodar(pasta, "", false); err != nil {
		t.Fatal("offline deveria usar o histórico salvo:", err)
	}
	html, _ := os.ReadFile(filepath.Join(pasta, "palpites.html"))
	if !strings.Contains(string(html), "\n80,29/09/2003,6 7 8 9 10 ") {
		t.Fatal("dados não foram embutidos na página")
	}
}

func TestDezenasInvalidas(t *testing.T) {
	d := dezenas(1)
	d[0] = d[1]
	if _, err := novoConcurso(1, "29/09/2003", d); err == nil {
		t.Fatal("aceitou dezena repetida")
	}
	if _, err := novoConcurso(1, "29/09/2003", dezenas(1)[:14]); err == nil {
		t.Fatal("aceitou 14 dezenas")
	}
}

func TestPlanilha(t *testing.T) {
	caminho := filepath.Join(t.TempDir(), "p.xlsx")
	f, _ := os.Create(caminho)
	z := zip.NewWriter(f)
	w, _ := z.Create("xl/sharedStrings.xml")
	fmt.Fprint(w, `<sst xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main"><si><t>Concurso</t></si><si><r><t>29/09/</t></r><r><t>2003</t></r></si></sst>`)
	w, _ = z.Create("xl/worksheets/sheet1.xml")
	fmt.Fprint(w, `<worksheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main"><sheetData><row><c t="s"><v>0</v></c></row><row><c><v>1</v></c><c t="s"><v>1</v></c>`)
	for i, d := range dezenas(1) {
		if i%2 == 0 {
			fmt.Fprintf(w, `<c><v>%s</v></c>`, d)
		} else {
			fmt.Fprintf(w, `<c t="inlineStr"><is><t>%s</t></is></c>`, d)
		}
	}
	fmt.Fprint(w, `<c><v>5</v></c></row></sheetData></worksheet>`)
	z.Close()
	f.Close()
	h := historico{}
	if err := importar(caminho, h); err != nil || len(h) != 1 || h[1].dezenas[0] != 2 {
		t.Fatalf("%v %v", h, err)
	}
}
