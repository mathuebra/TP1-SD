# Relatorio - Trabalho Pratico 1 - Sistemas Distribuidos

**Aluno(s):** Matheus Monteiro Huebra Perdigão  
**Repositorio:** preencher com a URL do codigo-fonte

## 1. Objetivo

O trabalho teve como objetivo implementar e testar mecanismos de comunicacao entre processos e threads. Foram desenvolvidas duas solucoes: uma usando `pipe()` anonimo com `fork()` e outra usando threads, memoria compartilhada e semaforos POSIX.

## 2. Parte 2 - Produtor-consumidor com pipes

A solucao cria um pipe anonimo e, em seguida, chama `fork()`. O processo pai atua como produtor e o processo filho atua como consumidor. O produtor fecha a ponta de leitura do pipe e o consumidor fecha a ponta de escrita. Cada numero e enviado como uma mensagem de tamanho fixo de 20 bytes, evitando problemas de representacao binaria e leituras parciais.

O produtor inicia em `N0 = 1` e, a cada iteracao, incrementa o valor por um `delta` aleatorio em `[1,100]`. Depois de gerar a quantidade de numeros informada na linha de comando, envia o valor `0`, usado como sentinela de termino. O consumidor le uma mensagem por vez, converte a string para inteiro e testa se o numero e primo por divisao tentativa.

Exemplo de execucao:

```bash
./pipe_prod_cons 10
```

Cole aqui uma saida curta do programa.

## 3. Parte 3 - Produtor-consumidor com semaforos

A solucao multithreaded usa um vetor circular como buffer compartilhado de tamanho `N`. O acesso ao vetor e protegido por um mutex, enquanto dois semaforos contadores coordenam a disponibilidade de espacos livres e itens ocupados:

- `empty_slots`: inicializado com `N`, bloqueia produtores quando o buffer esta cheio.
- `full_slots`: inicializado com `0`, bloqueia consumidores quando o buffer esta vazio.

As threads produtoras geram numeros aleatorios entre `1` e `10^7` e inserem no buffer. As consumidoras retiram valores do buffer, liberam a posicao e testam primalidade. O programa produz exatamente `M` itens reais. Depois que todos os produtores terminam, sao inseridas sentinelas `0`, uma para cada consumidor, para encerrar as threads consumidoras sem deadlock.

A ocupacao do buffer e armazenada em um vetor apos cada operacao de insercao ou remocao. Quando a opcao `--occ` e usada, esse vetor e salvo em CSV para gerar os graficos.

## 4. Metodologia dos testes

Os testes foram executados com `M = 100000`, conforme o enunciado. Para cada tamanho de buffer `N in {1, 10, 100, 1000}` e para cada combinacao `(Np,Nc) in {(1,1),(1,2),(1,4),(1,8),(2,1),(4,1),(8,1)}`, o programa foi executado 10 vezes. O tempo medio foi calculado a partir dessas repeticoes.

Comando usado:

```bash
python3 run_experiments.py --m 100000 --reps 10 --out-dir resultados
```

A opcao `--quiet` e usada automaticamente pelo script para evitar que a impressao de 100000 linhas por execucao distorca o tempo de processamento.

## 5. Resultados

Inserir aqui o grafico `resultados/tempo_medio.png`.

Inserir uma tabela resumida com os dados de `resultados/medias.csv`.

Inserir os graficos representativos de ocupacao do buffer gerados em `resultados/ocupacao/*.png`. Caso nao caibam todos em 5 paginas, agrupe os principais padroes e cite que os arquivos completos estao no repositorio.

## 6. Analise

Pontos esperados na analise:

- Quando `N = 1`, o buffer tem comportamento muito restritivo: produtores e consumidores alternam com alta sincronizacao, aumentando o custo de bloqueio.
- Buffers maiores tendem a reduzir bloqueios, pois permitem rajadas de producao ou consumo.
- Em cenarios com um produtor e varios consumidores, pode haver consumidores ociosos quando a producao nao acompanha a demanda.
- Em cenarios com varios produtores e um consumidor, o consumidor pode se tornar gargalo e o buffer tende a ficar mais cheio.
- A verificacao de primalidade tem custo computacional relevante; por isso, mais consumidores podem melhorar o desempenho ate o limite imposto por sincronizacao e pelo numero de nucleos disponiveis.
- A partir de certo ponto, mais threads podem piorar ou estabilizar o desempenho por causa de disputa pelo mutex, escalonamento e custo de troca de contexto.

## 7. Conclusao

A implementacao com pipe demonstrou comunicacao entre processos por troca de mensagens e termino por sentinela. A implementacao com semaforos demonstrou coordenacao correta entre multiplos produtores e consumidores usando memoria compartilhada, com bloqueio quando o buffer esta cheio ou vazio. Os resultados devem ser interpretados considerando a relacao entre tamanho do buffer, quantidade de produtores, quantidade de consumidores, custo de primalidade e sobrecarga de sincronizacao.
