# Monitoramento integrado de máquinas

Projeto de monitoramento que reúne um dashboard web e um firmware para
simulação de sensores no Wokwi. O dashboard apresenta corrente, vibração, ruído,
temperatura, estado geral, índice de risco e tendência recebidos do Firebase.

[link do projeto wokwi](https://wokwi.com/projects/482243908760800257)

## Acessar e executar o dashboard web

O dashboard é feito em HTML, CSS e JavaScript. Não é necessário instalar
dependências; é preciso ter o Python instalado para iniciar um servidor local.

1. Abra um terminal na pasta do projeto.
2. Entre na pasta do dashboard:

   ```powershell
   cd "dashboard-firebase"
   ```

3. Inicie o servidor HTTP:

   ```powershell
   py -m http.server 8000
   ```

   Se o comando `py` não estiver disponível, tente `python -m http.server 8000`.
4. No navegador, acesse <http://localhost:8000>.
5. Para encerrar o servidor, volte ao terminal e pressione `Ctrl+C`.

O dashboard consulta o Realtime Database do Firebase automaticamente a cada
cinco segundos. Para exibir dados, o banco precisa conter uma leitura em
`/monitoramento.json` e permitir a leitura desse caminho. O firmware da
simulação Wokwi envia os dados ao Firebase; consulte o
[README da estrutura Wokwi](./estrutura%20wokwi/README.md) para detalhes.

Se a página indicar erro de conexão ou permissão, confirme que o servidor local
está em execução, que o computador tem acesso à internet e que as regras do
Realtime Database permitem a leitura. Se ainda não houver uma leitura enviada,
execute a simulação do firmware no Wokwi.

## Estrutura do projeto

- [`dashboard-firebase/`](./dashboard-firebase/): arquivos do dashboard web.
- [`estrutura wokwi/`](./estrutura%20wokwi/): firmware, diagrama e modelos de
  sensores para a simulação no Wokwi.

Para instruções específicas do dashboard, consulte o
[README do dashboard](./dashboard-firebase/README.md).