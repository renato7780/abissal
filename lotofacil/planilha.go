package main

import (
	"archive/zip"
	"encoding/xml"
	"errors"
	"io"
	"sort"
	"strconv"
	"strings"
)

type textoXLSX struct {
	T []string `xml:"t"`
	R []struct {
		T string `xml:"t"`
	} `xml:"r"`
}

func (t textoXLSX) String() string {
	s := strings.Join(t.T, "")
	for _, r := range t.R {
		s += r.T
	}
	return s
}

func lerXML(f *zip.File, destino any) error {
	r, err := f.Open()
	if err != nil {
		return err
	}
	defer r.Close()
	return xml.NewDecoder(io.LimitReader(r, 256<<20)).Decode(destino)
}

// importar lê a planilha oficial da Caixa (Concurso, Data, Bola1 ... BolaN, ...) e
// descobre a loteria pela quantidade de colunas "Bola".
func importar(caminho string) (l loteria, h historico, err error) {
	h = historico{}
	z, err := zip.OpenReader(caminho)
	if err != nil {
		return l, nil, err
	}
	defer z.Close()
	var textos struct {
		SI []textoXLSX `xml:"si"`
	}
	var folhas []*zip.File
	for _, f := range z.File {
		if f.Name == "xl/sharedStrings.xml" {
			if err := lerXML(f, &textos); err != nil {
				return l, nil, err
			}
		} else if strings.HasPrefix(f.Name, "xl/worksheets/sheet") {
			folhas = append(folhas, f)
		}
	}
	if len(folhas) == 0 {
		return l, nil, errors.New("o arquivo não é uma planilha .xlsx")
	}
	sort.Slice(folhas, func(i, j int) bool { return folhas[i].Name < folhas[j].Name })
	var folha struct {
		Linhas []struct {
			C []struct {
				Tipo string    `xml:"t,attr"`
				V    string    `xml:"v"`
				IS   textoXLSX `xml:"is"`
			} `xml:"c"`
		} `xml:"sheetData>row"`
	}
	if err := lerXML(folhas[0], &folha); err != nil {
		return l, nil, err
	}
	for _, linha := range folha.Linhas {
		var v []string
		for _, c := range linha.C {
			s := c.V
			if c.Tipo == "s" {
				i, err := strconv.Atoi(c.V)
				if err != nil || i < 0 || i >= len(textos.SI) {
					return l, nil, errors.New("planilha danificada")
				}
				s = textos.SI[i].String()
			} else if c.Tipo == "inlineStr" {
				s = c.IS.String()
			}
			v = append(v, s)
		}
		if l.id == "" { // ainda no cabeçalho
			bolas := 0
			for _, s := range v {
				if strings.HasPrefix(strings.ToLower(strings.TrimSpace(s)), "bola") {
					bolas++
				}
			}
			for _, x := range loterias {
				if x.sorteadas == bolas && !x.milhar {
					l = x
				}
			}
			continue
		}
		if len(v) < 2+l.sorteadas {
			continue
		}
		n, err := strconv.Atoi(strings.TrimSpace(v[0]))
		if err != nil {
			continue
		}
		c, err := l.novoConcurso(n, v[1], v[2:2+l.sorteadas])
		if err != nil {
			return l, nil, err
		}
		h[n] = c
	}
	if len(h) == 0 {
		return l, nil, errors.New("a planilha não é da Lotofácil nem da Mega-Sena")
	}
	return l, h, nil
}
