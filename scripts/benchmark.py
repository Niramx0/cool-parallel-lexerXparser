import hashlib
import os
import platform
import re
import statistics
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT_DIR = Path(__file__).resolve().parent.parent
EXE_NAME = "cool_parser.exe" if platform.system() == "Windows" else "cool_parser"
EXECUTABLE = ROOT_DIR / EXE_NAME


def generate_cool_program(num_classes: int, output_path: Path) -> None:
    """Genera un programa COOL sintetico valido con comentarios anidados y expresiones complejas."""
    lines = [
        "(* Benchmark sintetico generado automaticamente",
        "   (* Comentario anidado para validar el pre-escaner paralelo *) *)",
        "",
    ]

    for i in range(num_classes):
        parent = "Object" if i == 0 else f"ClaseBase{(i - 1) % 25}"
        lines.append(f"class ClaseBase{i} inherits {parent} {{")
        lines.append(f"    attr_a_{i} : Int <- {i * 3 + 1};")
        lines.append(f'    attr_b_{i} : String <- "Clase_{i}\\nTest";')
        lines.append(f"    calcular_{i}(x : Int, y : Int) : Int {{")
        lines.append(f"        let temp : Int <- x * 2 + y - {i % 17},")
        lines.append("            acum : Int <- 0")
        lines.append("        in {")
        lines.append("            while acum < 10 loop")
        lines.append("                acum <- acum + 1")
        lines.append("            pool;")
        lines.append("            if temp <= 50 then")
        lines.append(f"                temp + attr_a_{i}")
        lines.append("            else")
        lines.append("                temp * 2 - acum")
        lines.append("            fi;")
        lines.append("        }")
        lines.append("    };")
        lines.append("};")
        lines.append("")

    lines.append("class Main inherits IO {")
    lines.append("    main() : Object {")
    lines.append('        out_string("Benchmark completado\\n")')
    lines.append("    };")
    lines.append("};")

    output_path.write_text("\n".join(lines), encoding="utf-8")


def run_compiler(cl_file: Path, sequential: bool = False, threads: int = 1, dump_ast: bool = False) -> dict:
    cmd = [str(EXECUTABLE), str(cl_file)]
    if sequential:
        cmd.append("--sequential")
    else:
        cmd.extend(["--threads", str(threads)])
    if dump_ast:
        cmd.extend(["--dump-ast", "--quiet"])

    proc = subprocess.run(cmd, capture_output=True, text=True, check=True)
    if dump_ast:
        return {"ast_hash": hashlib.sha256(proc.stdout.encode("utf-8")).hexdigest()}

    out = proc.stdout
    lex_ms = float(re.search(r"Tiempo Lexer:\s+([\d.]+)\s+ms", out).group(1))
    parse_ms = float(re.search(r"Tiempo Parser:\s+([\d.]+)\s+ms", out).group(1))
    total_ms = float(re.search(r"Tiempo Total:\s+([\d.]+)\s+ms", out).group(1))
    tokens = int(re.search(r"Tokens totales:\s+(\d+)", out).group(1))
    classes = int(re.search(r"Clases AST:\s+(\d+)", out).group(1))

    return {
        "lex_ms": lex_ms,
        "parse_ms": parse_ms,
        "total_ms": total_ms,
        "tokens": tokens,
        "classes": classes,
    }


def benchmark_config(cl_file: Path, sequential: bool, threads: int, runs: int = 5) -> dict:
    # Ejecucion de calentamiento
    run_compiler(cl_file, sequential=sequential, threads=threads)

    lex_times, parse_times, total_times = [], [], []
    meta = {}
    for _ in range(runs):
        res = run_compiler(cl_file, sequential=sequential, threads=threads)
        lex_times.append(res["lex_ms"])
        parse_times.append(res["parse_ms"])
        total_times.append(res["total_ms"])
        meta = res

    return {
        "lex_ms": statistics.median(lex_times),
        "parse_ms": statistics.median(parse_times),
        "total_ms": statistics.median(total_times),
        "tokens": meta["tokens"],
        "classes": meta["classes"],
    }


def try_generate_plot(results: list, output_png: Path) -> None:
    try:
        import matplotlib.pyplot as plt
    except ImportError:
        print("\n[Nota] matplotlib no instalado; se omite la generacion de grafica PNG.")
        return

    scales = sorted(list({r["scale"] for r in results}))
    fig, ax = plt.subplots(figsize=(8, 4.8))

    for scale in scales:
        subset = [r for r in results if r["scale"] == scale and r["mode"] != "Secuencial"]
        threads = [r["threads"] for r in subset]
        speedups = [r["speedup"] for r in subset]
        ax.plot(threads, speedups, marker="o", linewidth=2, label=f"{scale} clases")

    ax.set_title("Speedup del Front-End Paralelo de COOL vs. Ejecucion Secuencial")
    ax.set_xlabel("Numero de hilos trabajadores")
    ax.set_ylabel("Aceleracion (Speedup = T_seq / T_par)")
    ax.grid(True, linestyle="--", alpha=0.5)
    ax.legend()
    fig.tight_layout()
    fig.savefig(output_png, dpi=150)
    print(f"\nGrafica guardada en: {output_png}")


def main() -> None:
    if not EXECUTABLE.exists():
        print(f"Error: No se encontro {EXECUTABLE}. Compila el proyecto primero.")
        sys.exit(1)

    scales = [500, 1500, 3000]
    thread_counts = [1, 2, 4, 8]
    all_results = []

    with tempfile.TemporaryDirectory() as tmpdir:
        tmp_path = Path(tmpdir)

        for num_classes in scales:
            cl_file = tmp_path / f"bench_{num_classes}.cl"
            generate_cool_program(num_classes, cl_file)
            file_kb = cl_file.stat().st_size / 1024.0

            # Verificacion de determinismo del AST (Secuencial vs 8 hilos)
            seq_hash = run_compiler(cl_file, sequential=True, dump_ast=True)["ast_hash"]
            par_hash = run_compiler(cl_file, sequential=False, threads=8, dump_ast=True)["ast_hash"]
            assert seq_hash == par_hash, f"Mismatch en AST para {num_classes} clases!"

            seq_stats = benchmark_config(cl_file, sequential=True, threads=1)
            print(f"\n### Escala: {num_classes} clases ({file_kb:.1f} KB, {seq_stats['tokens']} tokens) | AST SHA-256: OK")
            print("| Modo / Hilos | Lexer (ms) | Parser (ms) | Total (ms) | Speedup |")
            print("| :--- | :---: | :---: | :---: | :---: |")
            print(
                f"| Secuencial | {seq_stats['lex_ms']:.2f} | {seq_stats['parse_ms']:.2f} "
                f"| {seq_stats['total_ms']:.2f} | 1.00x |"
            )

            all_results.append({
                "scale": num_classes,
                "mode": "Secuencial",
                "threads": 1,
                "speedup": 1.0,
                **seq_stats,
            })

            for t in thread_counts:
                par_stats = benchmark_config(cl_file, sequential=False, threads=t)
                speedup = seq_stats["total_ms"] / par_stats["total_ms"] if par_stats["total_ms"] > 0 else 0.0
                print(
                    f"| Paralelo ({t} hilos) | {par_stats['lex_ms']:.2f} | {par_stats['parse_ms']:.2f} "
                    f"| {par_stats['total_ms']:.2f} | {speedup:.2f}x |"
                )
                all_results.append({
                    "scale": num_classes,
                    "mode": "Paralelo",
                    "threads": t,
                    "speedup": speedup,
                    **par_stats,
                })

    try_generate_plot(all_results, ROOT_DIR / "docs" / "benchmark_results.png")


if __name__ == "__main__":
    main()