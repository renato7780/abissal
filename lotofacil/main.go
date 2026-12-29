// Palpites das Loterias (Lotofácil, Mega-Sena e Jogo do Bicho): abre a tela na hora com o
// histórico salvo e, enquanto isso, baixa os resultados que faltam.
//
//	PalpitesLoterias.exe                 atualiza pela internet e abre
//	PalpitesLoterias.exe planilha.xlsx   importa a planilha da Caixa e abre
package main

import (
	_ "embed"
	"encoding/json"
	"errors"
	"flag"
	"fmt"
	"io"
	"net/http"
	"net/url"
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
	faixas             int // faixas de prêmio, da maior para a menor; 0 não guarda prêmios
	// milhar: em vez de dezenas, guarda só os 4 últimos algarismos do 1º prêmio.
	milhar bool
}

var (
	lotofacil = loteria{"lotofacil", "Lotofácil", "resultados.csv", 15, 25, 5, false}
	megasena  = loteria{"megasena", "Mega-Sena", "megasena.csv", 6, 60, 3, false}
	// O jogo do bicho usa o 1º prêmio da Loteria Federal na extração "Federal".
	federal  = loteria{"federal", "Jogo do Bicho", "federal.csv", 1, 0, 0, true}
	loterias = []loteria{lotofacil, megasena, federal}
)

// errSemResultado marca extrações que as fontes trazem zeradas.
var errSemResultado = errors.New("sem resultado na fonte")

// Variáveis para que os testes usem um servidor local.
var (
	caixa   = "https://servicebus2.caixa.gov.br/portaldeloterias/api/"
	espelho = "https://loteriascaixa-api.herokuapp.com/api/" // histórico inteiro de uma vez
	espera  = time.Second
	cliente = &http.Client{Timeout: 60 * time.Second}
)

// informar mostra o andamento; rodar o liga também à tela.
var informar = func(msg string) { fmt.Println(msg) }

type concurso struct {
	n       int
	data    string
	dezenas []int
	premios []premio // vazio enquanto a apuração não sai
}

// premio é uma faixa: quantos ganharam e quanto cada um recebeu.
type premio struct {
	ganhadores int
	valor      float64
}

// comPremios guarda as faixas só se a apuração estiver completa: logo depois do
// sorteio, elas ainda vêm vazias ou zeradas.
func (l loteria) comPremios(c concurso, ps []premio) concurso {
	soma := 0
	for _, p := range ps {
		if p.ganhadores < 0 || p.valor < 0 {
			return c
		}
		soma += p.ganhadores
	}
	if len(ps) == l.faixas && soma > 0 {
		c.premios = ps
	}
	return c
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
	if l.milhar {
		if len(dezenas) == 0 {
			return c, fmt.Errorf("concurso %d: %w", n, errSemResultado)
		}
		bilhete := strings.TrimSpace(dezenas[0])
		if len(bilhete) > 4 && strings.Trim(bilhete, "0") == "" {
			return c, fmt.Errorf("concurso %d: %w", n, errSemResultado)
		}
		x, err := strconv.ParseUint(bilhete, 10, 32)
		if err != nil || len(bilhete) < 4 {
			return c, fmt.Errorf("concurso %d: bilhete inválido %q", n, bilhete)
		}
		c.dezenas = []int{int(x % 10000)}
		return c, nil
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

// texto grava uma linha por concurso: número,data,dezenas,prêmios. Dezenas e
// prêmios (ganhadores:valor, da maior faixa para a menor) vão separados por espaço.
func (l loteria) texto(h historico) string {
	var b strings.Builder
	for _, n := range h.numeros() {
		c := h[n]
		var ps []string
		for _, p := range c.premios {
			ps = append(ps, fmt.Sprintf("%d:%.2f", p.ganhadores, p.valor))
		}
		if l.milhar {
			fmt.Fprintf(&b, "%d,%s,%04d\n", c.n, c.data, c.dezenas[0])
			continue
		}
		fmt.Fprintf(&b, "%d,%s,%s,%s\n", c.n, c.data, strings.Trim(fmt.Sprint(c.dezenas), "[]"), strings.Join(ps, " "))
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
		if len(p) != 3 && len(p) != 4 { // até a versão anterior não havia prêmios
			return nil, fmt.Errorf("linha inválida: %q", linha)
		}
		n, _ := strconv.Atoi(p[0])
		c, err := l.novoConcurso(n, p[1], strings.Fields(p[2]))
		if err != nil {
			return nil, err
		}
		if len(p) == 4 {
			var ps []premio
			for _, t := range strings.Fields(p[3]) {
				var x premio
				if _, err := fmt.Sscanf(t, "%d:%f", &x.ganhadores, &x.valor); err != nil {
					return nil, fmt.Errorf("prêmio inválido: %q", t)
				}
				ps = append(ps, x)
			}
			c = l.comPremios(c, ps)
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
		Rateio       []struct {
			Faixa      int     `json:"faixa"`
			Ganhadores int     `json:"numeroDeGanhadores"`
			Valor      float64 `json:"valorPremio"`
		} `json:"listaRateioPremio"`
	}
	if err := baixar(url, &j); err != nil {
		return concurso{}, err
	}
	c, err := l.novoConcurso(j.Numero, j.DataApuracao, j.ListaDezenas)
	sort.Slice(j.Rateio, func(a, b int) bool { return j.Rateio[a].Faixa < j.Rateio[b].Faixa })
	var ps []premio
	for _, x := range j.Rateio {
		ps = append(ps, premio{x.Ganhadores, x.Valor})
	}
	return l.comPremios(c, ps), err
}

func (l loteria) doEspelho(h historico) error {
	var js []struct {
		Concurso int      `json:"concurso"`
		Data     string   `json:"data"`
		Dezenas  []string `json:"dezenas"`
		Premios  []struct {
			Faixa      int     `json:"faixa"`
			Ganhadores int     `json:"ganhadores"`
			Valor      float64 `json:"valorPremio"`
		} `json:"premiacoes"`
	}
	if err := baixar(espelho+l.id, &js); err != nil {
		return err
	}
	for _, j := range js {
		c, err := l.novoConcurso(j.Concurso, j.Data, j.Dezenas)
		if err != nil {
			continue // o que vier errado é buscado depois na Caixa
		}
		sort.Slice(j.Premios, func(a, b int) bool { return j.Premios[a].Faixa < j.Premios[b].Faixa })
		var ps []premio
		for _, x := range j.Premios {
			ps = append(ps, premio{x.Ganhadores, x.Valor})
		}
		c = l.comPremios(c, ps)
		if antigo, tem := h[c.n]; !tem {
			h[c.n] = c
		} else if antigo.premios == nil {
			antigo.premios = c.premios
			h[c.n] = antigo
		}
	}
	return nil
}

func (h historico) faltam(de, ate int) (ns []int) {
	for n := max(1, de); n < ate; n++ {
		if _, tem := h[n]; !tem {
			ns = append(ns, n)
		}
	}
	return ns
}

func (l loteria) semPremios(h historico) (ns []int) {
	if l.faixas == 0 {
		return nil
	}
	for _, n := range h.numeros() {
		if h[n].premios == nil {
			ns = append(ns, n)
		}
	}
	return ns
}

// atualizar completa h. Mesmo com erro, o que já foi baixado fica em h.
func (l loteria) atualizar(h historico) error {
	ultimo, erroCaixa := l.daCaixa(caixa + l.id)
	if erroCaixa != nil {
		informar("A Caixa não respondeu. Tentando a fonte alternativa...")
		if err := l.doEspelho(h); err != nil {
			return errors.Join(erroCaixa, err)
		}
		return nil
	}
	inicio := 1
	if ns := h.numeros(); l.milhar && len(ns) > 0 {
		inicio = ns[len(ns)-1] - 50 // há extrações antigas que nenhuma fonte tem
	}
	if len(h.faltam(inicio, ultimo.n))+len(l.semPremios(h)) > 50 {
		informar("Baixando o histórico completo...")
		if err := l.doEspelho(h); err != nil {
			informar("Fonte alternativa fora do ar. Baixando um a um da Caixa, pode demorar.")
		}
	}
	if ultimo.premios == nil {
		ultimo.premios = h[ultimo.n].premios
	}
	h[ultimo.n] = ultimo // a Caixa prevalece
	faltam := h.faltam(inicio, ultimo.n)
	for i, n := range faltam {
		c, err := l.daCaixa(fmt.Sprintf("%s%s/%d", caixa, l.id, n))
		if errors.Is(err, errSemResultado) {
			continue
		}
		if err != nil {
			return fmt.Errorf("parou no concurso %d: %w", n, err)
		}
		h[c.n] = c
		if (i+1)%50 == 0 {
			informar(fmt.Sprintf("%s: %d de %d concursos.", l.nome, i+1, len(faltam)))
		}
	}
	// Prêmios de concursos antigos vêm da fonte alternativa; um a um, só os recentes.
	pendentes := l.semPremios(h)
	if len(pendentes) > 50 {
		pendentes = pendentes[len(pendentes)-50:]
	}
	for _, n := range pendentes {
		if n == ultimo.n {
			continue // acabou de ser lido: a apuração ainda não saiu
		}
		c, err := l.daCaixa(fmt.Sprintf("%s%s/%d", caixa, l.id, n))
		if err != nil {
			return fmt.Errorf("prêmios do concurso %d: %w", n, err)
		}
		h[n] = c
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
		html = strings.Replace(html, abre, abre+"\n"+l.texto(hs[l.id]), 1)
	}
	return html, nil
}

// gravar troca o arquivo só depois de escrito por inteiro.
func gravar(caminho, texto string) error {
	tmp := caminho + ".tmp"
	if err := os.WriteFile(tmp, []byte(texto), 0o644); err != nil {
		return err
	}
	var err error
	for i := 0; i < 10; i++ { // no Windows, a troca falha enquanto o navegador lê o arquivo
		if err = os.Rename(tmp, caminho); err == nil {
			return nil
		}
		time.Sleep(50 * time.Millisecond)
	}
	return err
}

// abrir mostra a página em uma janela própria (modo aplicativo do Edge ou do
// Chrome) ou, sem eles, no navegador padrão.
func abrir(caminho string) error {
	caminho, err := filepath.Abs(caminho)
	if err != nil {
		return err
	}
	switch runtime.GOOS {
	case "windows":
		pagina := (&url.URL{Scheme: "file", Path: "/" + filepath.ToSlash(caminho)}).String()
		for _, exe := range []string{`Microsoft\Edge\Application\msedge.exe`, `Google\Chrome\Application\chrome.exe`} {
			for _, raiz := range []string{"ProgramFiles(x86)", "ProgramFiles", "LocalAppData"} {
				p := filepath.Join(os.Getenv(raiz), exe)
				if _, err := os.Stat(p); err != nil {
					continue
				}
				if exec.Command(p, "--app="+pagina, "--window-size=1180,820").Start() == nil {
					return nil
				}
			}
		}
		return exec.Command("rundll32", "url.dll,FileProtocolHandler", caminho).Start()
	case "darwin":
		return exec.Command("open", caminho).Start()
	}
	return exec.Command("xdg-open", caminho).Start()
}

// estado é o que a página lê em estado.js para acompanhar a atualização.
type estado struct {
	ID     string `json:"id"`
	Pronto bool   `json:"pronto"`
	Msg    string `json:"msg"`
	Erro   string `json:"erro,omitempty"`
	Total  int    `json:"total"`
	// Premios conta os concursos com prêmios, para a tela saber se há algo novo.
	Premios int `json:"premios"`
}

func (e estado) gravar(pasta string) error {
	j, err := json.Marshal(e)
	if err != nil {
		return err
	}
	return gravar(filepath.Join(pasta, "estado.js"), "receberEstado("+string(j)+")\n")
}

func (l loteria) lerSalvo(pasta string) historico {
	t, err := os.ReadFile(filepath.Join(pasta, l.arquivo))
	if err != nil {
		return historico{}
	}
	h, err := l.lerHistorico(string(t))
	if err != nil {
		return historico{} // danificado: será baixado de novo
	}
	return h
}

// completar junta a h a planilha (se for deste jogo) ou a internet, e salva.
func (l loteria) completar(pasta string, h, importados historico) error {
	antes := len(h)
	var erro error
	if importados != nil {
		for n, c := range importados {
			c.premios = h[n].premios // a planilha é lida só pelas dezenas
			h[n] = c
		}
	} else {
		erro = l.atualizar(h)
	}
	if len(h) == 0 {
		return erro
	}
	if err := gravar(filepath.Join(pasta, l.arquivo), l.texto(h)); err != nil {
		return err
	}
	ns := h.numeros()
	ultimo := h[ns[len(ns)-1]]
	fmt.Printf("%d concursos na base (%d novos). Último: %d, de %s.\n", len(h), len(h)-antes, ultimo.n, ultimo.data)
	if f := len(h.faltam(1, ultimo.n)); f > 0 && erro == nil && !l.milhar {
		erro = fmt.Errorf("faltam %d concursos", f)
	}
	return erro
}

// rodar devolve se a janela chegou a abrir: daí em diante, os erros aparecem nela.
func rodar(pasta, planilha string, abrirPagina bool) (naTela bool, err error) {
	if err := os.MkdirAll(pasta, 0o755); err != nil {
		return false, err
	}
	hs := map[string]historico{}
	for _, l := range loterias {
		hs[l.id] = l.lerSalvo(pasta)
	}
	destino := filepath.Join(pasta, "palpites.html")
	publicar := func() error {
		html, err := montarPagina(hs)
		if err != nil {
			return err
		}
		return gravar(destino, html)
	}
	e := estado{ID: strconv.FormatInt(time.Now().UnixNano(), 36), Msg: "Buscando resultados novos."}
	if err := publicar(); err != nil {
		return false, err
	}
	if err := e.gravar(pasta); err != nil {
		return false, err
	}
	antigo := informar
	defer func() { informar = antigo }()
	informar = func(msg string) {
		antigo(msg)
		e.Msg = msg
		e.gravar(pasta) // só andamento: se falhar, a próxima mensagem corrige
	}
	if abrirPagina {
		if err := abrir(destino); err != nil {
			return false, err
		}
		naTela = true
	}

	var falhas []string
	var daPlanilha loteria
	var importados historico
	if planilha != "" {
		if daPlanilha, importados, err = importar(planilha); err != nil {
			fmt.Println("Planilha:", err)
			falhas = append(falhas, "Não consegui ler a planilha.")
			err = nil
		}
	}
	for _, l := range loterias {
		informar(l.nome + ": buscando resultados.")
		var novos historico
		if importados != nil && l == daPlanilha {
			novos = importados
		}
		if err := l.completar(pasta, hs[l.id], novos); err != nil {
			fmt.Println("Atualização incompleta:", err)
			falhas = append(falhas, l.nome+": não consegui atualizar tudo.")
		}
		e.Total += len(hs[l.id])
		if l.faixas > 0 {
			e.Premios += len(hs[l.id]) - len(l.semPremios(hs[l.id]))
		}
	}
	if e.Total == 0 {
		err = errors.New("Verifique a internet e abra o programa de novo. Se continuar, baixe a planilha de resultados no site da Caixa e arraste o arquivo para cima do programa.")
		falhas = []string{err.Error()}
	} else if erro := publicar(); erro != nil {
		err = erro
		falhas = append(falhas, "Não consegui salvar a tela.")
	}
	e.Pronto, e.Msg, e.Erro = true, "Resultados atualizados.", strings.Join(falhas, " ")
	return naTela, errors.Join(err, e.gravar(pasta))
}

func main() {
	padrao, err := os.UserConfigDir()
	if err != nil {
		padrao = "."
	}
	// A pasta mantém o nome da primeira versão para não perder os dados já salvos.
	pasta := flag.String("pasta", filepath.Join(padrao, "PalpitesLotofacil"), "onde guardar o histórico e a página")
	semAbrir := flag.Bool("sem-abrir", false, "não abre a janela")
	flag.Parse()
	if naTela, err := rodar(*pasta, flag.Arg(0), !*semAbrir); err != nil {
		fmt.Println("Erro:", err)
		if !naTela && !*semAbrir {
			avisar(err.Error())
		}
		os.Exit(1)
	}
}
