#!/usr/bin/env python3
"""
Executa os estudos de caso da Parte 3 do TP1.

Uso recomendado para o resultado final:
    python3 run_experiments.py --m 100000 --reps 10 --out-dir resultados

Uso rapido para testar se tudo compila e roda:
    python3 run_experiments.py --m 1000 --reps 1 --out-dir resultados_teste

Saidas principais:
    resultados.csv          tempos de todas as execucoes
    medias.csv              tempo medio por cenario
    tempo_medio.png         grafico de tempo medio
    ocupacao/*.csv          ocupacao do buffer em uma execucao representativa
    ocupacao/*.png          graficos de ocupacao do buffer
"""

from __future__ import annotations

import argparse
import csv
import math
import os
import statistics
import subprocess
import sys
from pathlib import Path
from typing import Dict, Iterable, List, Tuple

N_VALUES = [1, 10, 100, 1000]
COMBOS = [(1, 1), (1, 2), (1, 4), (1, 8), (2, 1), (4, 1), (8, 1)]


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Roda os estudos de caso do produtor-consumidor com semaforos.")
    parser.add_argument("--m", type=int, default=100000, help="total M de numeros por execucao")
    parser.add_argument("--reps", type=int, default=10, help="numero de repeticoes por cenario")
    parser.add_argument("--out-dir", default="resultados", help="diretorio de saida")
    parser.add_argument("--exe", default="./pc_semaforos", help="caminho do executavel pc_semaforos")
    parser.add_argument("--skip-build", action="store_true", help="nao chama make antes de executar")
    parser.add_argument("--max-points", type=int, default=5000, help="maximo de pontos nos graficos de ocupacao")
    parser.add_argument("--no-plots", action="store_true", help="nao gera PNGs; util se matplotlib nao estiver disponivel")
    return parser.parse_args()


def build_if_needed(skip_build: bool) -> None:
    if skip_build:
        return
    subprocess.run(["make"], check=True)


def parse_result_line(stdout: str) -> Dict[str, float]:
    for line in stdout.splitlines():
        if line.startswith("RESULT,"):
            parts = line.strip().split(",")
            if len(parts) != 9:
                raise ValueError(f"Linha RESULT inesperada: {line}")
            return {
                "N": int(parts[1]),
                "Np": int(parts[2]),
                "Nc": int(parts[3]),
                "M": int(parts[4]),
                "seconds": float(parts[5]),
                "produced": int(parts[6]),
                "consumed": int(parts[7]),
                "primes": int(parts[8]),
            }
    raise ValueError("A saida do programa nao contem linha RESULT. Saida recebida:\n" + stdout)


def run_one(exe: str, n: int, np_: int, nc: int, m: int, rep: int, occ_path: Path | None) -> Dict[str, float]:
    seed = 1234567 + n * 10000 + np_ * 1000 + nc * 100 + rep
    cmd = [exe, str(n), str(np_), str(nc), str(m), "--quiet", "--seed", str(seed)]
    if occ_path is not None:
        cmd += ["--occ", str(occ_path)]

    completed = subprocess.run(cmd, check=True, text=True, capture_output=True)
    result = parse_result_line(completed.stdout)
    result["rep"] = rep
    return result


def save_results_csv(path: Path, rows: List[Dict[str, float]]) -> None:
    fieldnames = ["N", "Np", "Nc", "M", "rep", "seconds", "produced", "consumed", "primes"]
    with path.open("w", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=fieldnames)
        writer.writeheader()
        for row in rows:
            writer.writerow({name: row[name] for name in fieldnames})


def compute_means(rows: List[Dict[str, float]]) -> List[Dict[str, float]]:
    grouped: Dict[Tuple[int, int, int], List[float]] = {}
    m_by_group: Dict[Tuple[int, int, int], int] = {}
    for row in rows:
        key = (int(row["N"]), int(row["Np"]), int(row["Nc"]))
        grouped.setdefault(key, []).append(float(row["seconds"]))
        m_by_group[key] = int(row["M"])

    means: List[Dict[str, float]] = []
    for key in sorted(grouped):
        values = grouped[key]
        mean = statistics.mean(values)
        stdev = statistics.stdev(values) if len(values) > 1 else 0.0
        n, np_, nc = key
        means.append({
            "N": n,
            "Np": np_,
            "Nc": nc,
            "M": m_by_group[key],
            "reps": len(values),
            "mean_seconds": mean,
            "stdev_seconds": stdev,
        })
    return means


def save_means_csv(path: Path, rows: List[Dict[str, float]]) -> None:
    fieldnames = ["N", "Np", "Nc", "M", "reps", "mean_seconds", "stdev_seconds"]
    with path.open("w", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=fieldnames)
        writer.writeheader()
        for row in rows:
            writer.writerow(row)


def plot_timing(path: Path, mean_rows: List[Dict[str, float]]) -> None:
    import matplotlib.pyplot as plt

    label_by_combo = [f"({np_},{nc})" for np_, nc in COMBOS]
    x = list(range(len(COMBOS)))
    lookup = {(int(r["N"]), int(r["Np"]), int(r["Nc"])): float(r["mean_seconds"]) for r in mean_rows}

    plt.figure(figsize=(10, 6))
    for n in N_VALUES:
        y = [lookup[(n, np_, nc)] for np_, nc in COMBOS]
        plt.plot(x, y, marker="o", label=f"N={n}")

    plt.xticks(x, label_by_combo)
    plt.xlabel("Threads (Np,Nc)")
    plt.ylabel("Tempo medio de execucao (s)")
    plt.title("Tempo medio do produtor-consumidor com semaforos")
    plt.grid(True, alpha=0.3)
    plt.legend(title="Tamanho do buffer")
    plt.tight_layout()
    plt.savefig(path, dpi=160)
    plt.close()


def read_occupancy_csv(path: Path) -> Tuple[List[int], List[int]]:
    xs: List[int] = []
    ys: List[int] = []
    with path.open(newline="") as f:
        reader = csv.DictReader(f)
        for row in reader:
            xs.append(int(row["operacao"]))
            ys.append(int(row["ocupacao"]))
    return xs, ys


def downsample(xs: List[int], ys: List[int], max_points: int) -> Tuple[List[int], List[int]]:
    if len(xs) <= max_points:
        return xs, ys
    step = max(1, math.ceil(len(xs) / max_points))
    return xs[::step], ys[::step]


def plot_occupancy(csv_path: Path, png_path: Path, title: str, max_points: int) -> None:
    import matplotlib.pyplot as plt

    xs, ys = read_occupancy_csv(csv_path)
    xs, ys = downsample(xs, ys, max_points)

    plt.figure(figsize=(10, 4))
    plt.plot(xs, ys, linewidth=1)
    plt.xlabel("Operacao no buffer")
    plt.ylabel("Ocupacao")
    plt.title(title)
    plt.grid(True, alpha=0.3)
    plt.tight_layout()
    plt.savefig(png_path, dpi=150)
    plt.close()


def main() -> int:
    args = parse_args()
    if args.m < 0 or args.reps <= 0:
        print("Erro: --m deve ser >= 0 e --reps deve ser > 0", file=sys.stderr)
        return 2

    out_dir = Path(args.out_dir)
    occ_dir = out_dir / "ocupacao"
    out_dir.mkdir(parents=True, exist_ok=True)
    occ_dir.mkdir(parents=True, exist_ok=True)

    build_if_needed(args.skip_build)

    rows: List[Dict[str, float]] = []
    total = len(N_VALUES) * len(COMBOS) * args.reps
    done = 0

    for n in N_VALUES:
        for np_, nc in COMBOS:
            for rep in range(1, args.reps + 1):
                occ_path = None
                if rep == 1:
                    occ_path = occ_dir / f"ocupacao_N{n}_Np{np_}_Nc{nc}.csv"
                row = run_one(args.exe, n, np_, nc, args.m, rep, occ_path)
                rows.append(row)
                done += 1
                print(f"[{done}/{total}] N={n} Np={np_} Nc={nc} rep={rep}: {row['seconds']:.6f}s")

    results_csv = out_dir / "resultados.csv"
    means_csv = out_dir / "medias.csv"
    timing_png = out_dir / "tempo_medio.png"

    save_results_csv(results_csv, rows)
    mean_rows = compute_means(rows)
    save_means_csv(means_csv, mean_rows)
    if not args.no_plots:
        plot_timing(timing_png, mean_rows)

        for csv_path in sorted(occ_dir.glob("ocupacao_*.csv")):
            png_path = csv_path.with_suffix(".png")
            stem = csv_path.stem.replace("ocupacao_", "").replace("_", " ")
            plot_occupancy(csv_path, png_path, f"Ocupacao do buffer - {stem}", args.max_points)
    else:
        print("Graficos pulados por causa de --no-plots.")

    print("\nArquivos gerados:")
    print(f"  {results_csv}")
    print(f"  {means_csv}")
    if not args.no_plots:
        print(f"  {timing_png}")
    print(f"  {occ_dir}/ocupacao_*.csv")
    if not args.no_plots:
        print(f"  {occ_dir}/ocupacao_*.png")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
