# Dashboard Firebase

Página estática em HTML, CSS e JavaScript que consulta o caminho
`/monitoramento.json` do Realtime Database a cada cinco segundos. Mostra
corrente, vibração, ruído, temperatura, estados individuais, risco e tendência.

## Executar

Abra um terminal nesta pasta e inicie um servidor local:

```powershell
py -m http.server 8000
```

Depois, acesse <http://localhost:8000>.

O Firebase precisa permitir leitura pública neste caminho. Se a página mostrar
erro de permissão, revise as regras de leitura do Realtime Database. O firmware
grava apenas a leitura mais recente em `/monitoramento.json`.
