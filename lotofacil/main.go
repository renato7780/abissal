// Palpites das Loterias (Lotofácil e Mega-Sena): baixa os resultados que faltam, monta a página com o
// histórico embutido e a abre no navegador.
//
//	PalpitesLoterias.exe                 atualiza pela internet e abre
//	PalpitesLoterias.exe planilha.xlsx   importa a planilha da Caixa e abre
package main

import (
	"bufio"
	_ "embed"
	"encoding/json"
	"errors"
	"flag"
	"fmt"
	"io"
	"net/http"
	"os"
	"os/exec"
	"path/filepath"
	"runtime"
	"sort"
	"strconv"
	"strings"
	"time"
)

//go:embed index.html
var pagina string

// loteria descreve um jogo. O id é o nome usado nas APIs e na página.
type loteria struct {
	id, nome, arquivo  string
	sorteadas, dezenas int // quantas saem e quantas há no volante
}

var (
	lotofacil = loteria{"lotofacil", "Lotofácil", "resultados.csv", 15, 25}
	megasena  = loteria{"megasena", "Mega-Sena", "megasena.csv", 6, 60}
	loterias  = []loteria{lotofacil, megasena}
)

// Variáveis para que os testes usem um servidor local.
var (
	caixa   = "https://servicebus2.caixa.gov.br/portaldeloterias/api/"
	espelho = "https://loteriascaixa-api.herokuapp.com/api/" // histórico inteiro de uma vez
	espera  = time.Second
	cliente = &http.Client{Timeout: 60 * time.Second}
)

type concurso struct {
	n       int
	data    string
	dezenas []int
}

type historico map[int]concurso

func (l loteria) novoConcurso(n int, data string, dezenas []string) (concurso, error) {
	c := concurso{n: n, data: strings.TrimSpace(data)}
	if n < 1 {
		return c, fmt.Errorf("número de concurso inválido: %d", n)
	}
	if _, err := time.Parse("02/01/2006", c.data); err != nil {
		return c, fmt.Errorf("concurso %d: data inválida %q", n, data)
	}
	visto := map[int]bool{}
	for _, t := range dezenas {
		d, err := strconv.Atoi(strings.TrimSpace(t))
		if err != nil || d < 1 || d > l.dezenas || visto[d] {
			return c, fmt.Errorf("concurso %d: dezena inválida %q", n, t)
		}
		visto[d] = true
		c.dezenas = append(c.dezenas, d)
	}
	if len(c.dezenas) != l.sorteadas {
		return c, fmt.Errorf("concurso %d: %d dezenas, esperava %d", n, len(c.dezenas), l.sorteadas)
	}
	sort.Ints(c.dezenas)
	return c, nil
}

func (h historico) numeros() []int {
	ns := make([]int, 0, len(h))
	for n := range h {
		ns = append(ns, n)
	}
	sort.Ints(ns)
	return ns
}

// texto grava uma linha por concurso: número,data,dezenas separadas por espaço.
func (h historico) texto() string {
	var b strings.Builder
	for _, n := range h.numeros() {
		c := h[n]
		fmt.Fprintf(&b, "%d,%s,%s\n", c.n, c.data, strings.Trim(fmt.Sprint(c.dezenas), "[]"))
	}
	return b.String()
}

func (l loteria) lerHistorico(texto string) (historico, error) {
	h := historico{}
	for _, linha := range strings.Split(texto, "\n") {
		if linha = strings.TrimSpace(linha); linha == "" {
			continue
		}
		p := strings.Split(linha, ",")
		if len(p) != 3 {
			return nil, fmt.Errorf("linha inválida: %q", linha)
		}
		n, _ := strconv.Atoi(p[0])
		c, err := l.novoConcurso(n, p[1], strings.Fields(p[2]))
		if err != nil {
			return nil, err
		}
		h[n] = c
	}
	return h, nil
}

func baixar(url string, destino any) (err error) {
	for tentativa := 0; tentativa < 3; tentativa++ {
		if tentativa > 0 {
			time.Sleep(espera * time.Duration(tentativa))
		}
		if err = baixarUma(url, destino); err == nil {
			return nil
		}
	}
	return err
}

func baixarUma(url string, destino any) error {
	req, err := http.NewRequest("GET", url, nil)
	if err != nil {
		return err
	}
	req.Header.Set("User-Agent", "Mozilla/5.0")
	req.Header.Set("Accept", "application/json")
	r, err := cliente.Do(req)
	if err != nil {
		return err
	}
	defer r.Body.Close()
	if r.StatusCode != http.StatusOK {
		return fmt.Errorf("o site respondeu %s", r.Status)
	}
	return json.NewDecoder(io.LimitReader(r.Body, 64<<20)).Decode(destino)
}

func (l loteria) daCaixa(url string) (concurso, error) {
	var j struct {
		Numero       int      `json:"numero"`
		DataApuracao string   `json:"dataApuracao"`
		ListaDezenas []string `json:"listaDezenas"`
	}
	if err := baixar(url, &j); err != nil {
		return concurso{}, err
	}
	return l.novoConcurso(j.Numero, j.DataApuracao, j.ListaDezenas)
}

func (l loteria) doEspelho(h historico) error {
	var js []struct {
		Concurso int      `json:"concurso"`
		Data     string   `json:"data"`
		Dezenas  []string `json:"dezenas"`
	}
	if err := baixar(espelho+l.id, &js); err != nil {
		return err
	}
	for _, j := range js {
		c, err := l.novoConcurso(j.Concurso, j.Data, j.Dezenas)
		if err != nil {
			continue // o que vier errado é buscado depois na Caixa
		}
		if _, tem := h[c.n]; !tem {
			h[c.n] = c
		}
	}
	return nil
}

func (h historico) faltam(ate int) (ns []int) {
	for n := 1; n < ate; n++ {
		if _, tem := h[n]; !tem {
			ns = append(ns, n)
		}
	}
	return ns
}

// atualizar completa h. Mesmo com erro, o que já foi baixado fica em h.
func (l loteria) atualizar(h historico) error {
	ultimo, erroCaixa := l.daCaixa(caixa + l.id)
	if erroCaixa != nil {
		fmt.Println("A Caixa não respondeu. Tentando a fonte alternativa...")
		if err := l.doEspelho(h); err != nil {
			return errors.Join(erroCaixa, err)
		}
		return nil
	}
	if len(h.faltam(ultimo.n)) > 50 {
		fmt.Println("Baixando o histórico completo...")
		if err := l.doEspelho(h); err != nil {
			fmt.Println("Fonte alternativa fora do ar. Baixando um a um da Caixa, pode demorar.")
		}
	}
	h[ultimo.n] = ultimo // a Caixa prevalece
	faltam := h.faltam(ultimo.n)
	for i, n := range faltam {
		c, err := l.daCaixa(fmt.Sprintf("%s%s/%d", caixa, l.id, n))
		if err != nil {
			return fmt.Errorf("parou no concurso %d: %w", n, err)
		}
		h[c.n] = c
		if (i+1)%50 == 0 {
			fmt.Printf("  %d de %d\n", i+1, len(faltam))
		}
	}
	return nil
}

func montarPagina(hs map[string]historico) (string, error) {
	html := pagina
	for _, l := range loterias {
		abre := fmt.Sprintf(`<script id="dados-%s" type="text/plain">`, l.id)
		if strings.Count(html, abre) != 1 {
			return "", errors.New("bloco de dados não encontrado na página")
		}
		html = strings.Replace(html, abre, abre+"\n"+hs[l.id].texto(), 1)
	}
	return html, nil
}

// gravar troca o arquivo só depois de escrito por inteiro.
func gravar(caminho, texto string) error {
	tmp := caminho + ".tmp"
	if err := os.WriteFile(tmp, []byte(texto), 0o644); err != nil {
		return err
	}
	return os.Rename(tmp, caminho)
}

func abrir(caminho string) error {
	switch runtime.GOOS {
	case "windows":
		return exec.Command("rundll32", "url.dll,FileProtocolHandler", caminho).Start()
	case "darwin":
		return exec.Command("open", caminho).Start()
	}
	return exec.Command("xdg-open", caminho).Start()
}

// carregar lê o histórico salvo, completa com a planilha (se for deste jogo) ou
// com a internet, e salva. Com erro, devolve o que houver.
func (l loteria) carregar(pasta string, importados historico) (historico, error) {
	base := filepath.Join(pasta, l.arquivo)
	h := historico{}
	if t, err := os.ReadFile(base); err == nil {
		if h, err = l.lerHistorico(string(t)); err != nil {
			fmt.Println("O histórico salvo está danificado e será baixado de novo.")
			h = historico{}
		}
	}
	antes := len(h)
	var erro error
	if importados != nil {
		for n, c := range importados {
			h[n] = c
		}
	} else {
		erro = l.atualizar(h)
	}
	if len(h) == 0 {
		return h, erro
	}
	if err := gravar(base, h.texto()); err != nil {
		return h, err
	}
	ns := h.numeros()
	ultimo := h[ns[len(ns)-1]]
	fmt.Printf("%d concursos na base (%d novos). Último: %d, de %s.\n", len(h), len(h)-antes, ultimo.n, ultimo.data)
	if f := len(h.faltam(ultimo.n)); f > 0 {
		fmt.Printf("Atenção: faltam %d concursos. Abra o programa de novo para completar.\n", f)
	}
	return h, erro
}

func rodar(pasta, planilha string, abrirPagina bool) error {
	if err := os.MkdirAll(pasta, 0o755); err != nil {
		return err
	}
	var daPlanilha loteria
	var importados historico
	if planilha != "" {
		var err error
		if daPlanilha, importados, err = importar(planilha); err != nil {
			return fmt.Errorf("não consegui ler a planilha: %w", err)
		}
	}
	hs, total := map[string]historico{}, 0
	var erros error
	for _, l := range loterias {
		fmt.Printf("%s: buscando resultados...\n", l.nome)
		var novos historico
		if l == daPlanilha {
			novos = importados
		}
		h, err := l.carregar(pasta, novos)
		if err != nil {
			fmt.Println("Atualização incompleta:", err)
			erros = errors.Join(erros, err)
		}
		hs[l.id] = h
		total += len(h)
		fmt.Println()
	}
	if total == 0 {
		return fmt.Errorf("não consegui baixar os resultados: %w\n\nVerifique a internet, ou baixe a planilha de resultados no site da Caixa\ne arraste o arquivo para cima deste programa", erros)
	}
	html, err := montarPagina(hs)
	if err != nil {
		return err
	}
	destino := filepath.Join(pasta, "palpites.html")
	if err := gravar(destino, html); err != nil {
		return err
	}
	if abrirPagina {
		return abrir(destino)
	}
	return nil
}

func main() {
	padrao, err := os.UserConfigDir()
	if err != nil {
		padrao = "."
	}
	// A pasta mantém o nome da primeira versão para não perder os dados já salvos.
	pasta := flag.String("pasta", filepath.Join(padrao, "PalpitesLotofacil"), "onde guardar o histórico e a página")
	semAbrir := flag.Bool("sem-abrir", false, "não abre o navegador")
	flag.Parse()
	fmt.Print("Palpites das Loterias\n\n")
	if err := rodar(*pasta, flag.Arg(0), !*semAbrir); err != nil {
		fmt.Println("\nErro:", err)
		if !*semAbrir {
			fmt.Print("\nAperte Enter para fechar.")
			bufio.NewReader(os.Stdin).ReadString('\n')
		}
		os.Exit(1)
	}
}
