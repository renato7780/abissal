# Caderneta de fiado

App web para celular, em um único arquivo (`index.html`), sem compilação.

- Aberto direto no navegador, guarda os dados no `localStorage` daquele aparelho.
- Publicado como artifact no Claude, usa o banco de dados do artifact (`db`) e a mesma conta vê os dados em qualquer aparelho.
- Em **Ajustes**, "Baixar cópia" e "Trazer cópia" passam os dados de um lugar para o outro.

Valores ficam em centavos. Pagamentos abatem primeiro as compras mais antigas, e é daí que saem os dias em aberto.
