# Sistemas Distribuidos - TP1

Este pacote contem uma solucao em C para o Trabalho Pratico 1.

## Arquivos

- `pipe_prod_cons.c`: Parte 2, produtor-consumidor com `pipe()` anonimo e `fork()`.
- `pc_semaforos.c`: Parte 3, produtor-consumidor multithreaded com buffer compartilhado e semaforos POSIX.
- `run_experiments.py`: script para rodar os estudos de caso, calcular medias e gerar graficos.
- `Makefile`: compilacao dos dois programas.
- `relatorio_modelo.md`: modelo de relatorio com os pontos que devem ser preenchidos.

## Dependencias

No Linux/WSL:

```bash
sudo apt update
sudo apt install build-essential python3 python3-pip
python3 -m pip install matplotlib
```

## Compilar

```bash
make
```

## Parte 2 - Pipes

Exemplo:

```bash
./pipe_prod_cons 20
```

O processo pai e o produtor. Ele gera 20 numeros crescentes, envia cada numero pelo pipe com mensagem fixa de 20 bytes e, ao final, envia `0` como sentinela. O filho e o consumidor. Ele le o pipe e imprime se cada numero e primo.

## Parte 3 - Semaforos

Exemplo pequeno, imprimindo cada resultado:

```bash
./pc_semaforos 10 2 2 30 --print
```

Exemplo sem imprimir cada numero, melhor para medir tempo:

```bash
./pc_semaforos 100 4 1 100000 --quiet --occ ocupacao.csv
```

Parametros:

```text
./pc_semaforos <N> <Np> <Nc> [M] [opcoes]
```

- `N`: tamanho do buffer compartilhado.
- `Np`: quantidade de threads produtoras.
- `Nc`: quantidade de threads consumidoras.
- `M`: total de numeros a processar. Padrao: 100000.
- `--quiet`: nao imprime cada numero; recomendado para os tempos do estudo de caso.
- `--print`: imprime cada verificacao de primalidade.
- `--occ arquivo.csv`: salva a ocupacao do buffer apos cada operacao.

## Rodar o estudo de caso completo

O estudo final pedido no enunciado usa `M = 100000`, 4 tamanhos de buffer, 7 combinacoes de threads e 10 repeticoes:

```bash
python3 run_experiments.py --m 100000 --reps 10 --out-dir resultados
```

Isso gera:

- `resultados/resultados.csv`: todas as execucoes.
- `resultados/medias.csv`: medias e desvios por cenario.
- `resultados/tempo_medio.png`: grafico de tempo medio.
- `resultados/ocupacao/*.csv`: ocupacao do buffer para uma execucao representativa de cada cenario.
- `resultados/ocupacao/*.png`: graficos de ocupacao correspondentes.

Para testar rapidamente antes do experimento final:

```bash
python3 run_experiments.py --m 1000 --reps 1 --out-dir resultados_teste
```

## Observacao sobre impressao e medicao

O consumidor tem suporte a impressao no terminal, conforme o enunciado. Para o estudo de tempo, o script usa `--quiet`, porque imprimir 100000 linhas por execucao distorce muito o tempo medido e torna o experimento lento. Para demonstrar o funcionamento, use `--print` com um valor pequeno de `M`.
