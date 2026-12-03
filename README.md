# COOL Parallel Lexer X Parser

**Lexer por bloques y parser paralelo por clases para COOL, en C++17.**

Reimplementación concurrente del *front-end* (análisis léxico y sintáctico) de **COOL** (*Classroom Object-Oriented Language*). Sustituye el flujo secuencial de Flex/Bison, acoplado a variables globales, por un pipeline paralelo sin estado global mutable:

1. **Pre-escaneo de fronteras seguras:** divide el fuente en bloques sin cortar comentarios anidados `(* ... *)` ni cadenas literales.
2. **Tokenización concurrente por bloques** sobre un `ThreadPool`, con internamiento de cadenas protegido por `std::shared_mutex`.
3. **Cola acotada productor-consumidor** (`ConcurrentQueue`) que reensambla el flujo de tokens en su orden original.
4. **Parsing paralelo por clases:** un parser recursivo descendente independiente por clase, con reconstrucción determinista del AST y errores reportados en orden de archivo, línea y columna.

El diseño completo, las decisiones de sincronización y la evaluación experimental están en [`docs/REPORTE_TECNICO.md`](docs/REPORTE_TECNICO.md).

---

## Estructura del repositorio

```text
cool-parallel-frontend/
├── Makefile                  # Compilación (Linux / Windows con MinGW)
├── README.md                 # Compilación, uso y pruebas
├── docs/
│   └── REPORTE_TECNICO.md    # Diseño, sincronización y evaluación experimental
├── include/
│   ├── token.h               # Vocabulario léxico de COOL y definición de Symbol
│   ├── string_pool.h         # Tabla de internamiento de cadenas thread-safe
│   ├── token_queue.h         # Cola acotada productor-consumidor
│   ├── error_reporter.h      # Recolector concurrente y determinista de errores
│   ├── lexer.h               # Pre-escáner de bloques y tokenizador paralelo
│   ├── ast.h                 # Nodos del AST y serialización dump()
│   ├── parser.h              # Segmentador y parser recursivo descendente por clase
│   └── thread_pool.h         # Pool de hilos reutilizable con std::future
├── src/                      # Implementación de cada módulo y punto de entrada (main.cpp)
├── tests/
│   ├── valid_program.cl      # Programa válido con las construcciones principales de COOL
│   └── syntax_errors.cl      # Recuperación de errores y orden de reporte
└── scripts/
    └── benchmark.py          # Benchmark de escalabilidad y verificación de determinismo
```

---

## Requisitos

- Compilador **C++17** con soporte de hilos: `g++` ≥ 9 (Linux) o MinGW-w64 (Windows).
- `make` (en MinGW suele llamarse `mingw32-make`). Opcional: se puede compilar con `g++` directamente.
- **Python 3.8+**, solo para `scripts/benchmark.py`. Si `matplotlib` está instalado, el script también genera una gráfica de speedup.

## Compilación

**Con `make`** (Linux y Windows). Genera `cool_parser` en Linux y `cool_parser.exe` en Windows:

```bash
make
```

**Con `g++` directamente** (por ejemplo, en PowerShell o CMD):

```bash
g++ -std=c++17 -O3 -Wall -Wextra -Iinclude src/main.cpp src/string_pool.cpp src/lexer.cpp src/ast.cpp src/parser.cpp src/thread_pool.cpp -o cool_parser.exe -pthread
```

Para limpiar los artefactos: `make clean`. Para una prueba rápida: `make test`.

---

## Uso

```text
cool_parser <archivo.cl> [opciones]
```

| Opción | Descripción | Por defecto |
| :--- | :--- | :--- |
| `--threads <N>` | Número de hilos trabajadores (mínimo 1). | Núcleos lógicos de la CPU |
| `--block-size <B>` | Tamaño objetivo de bloque léxico en bytes (mínimo 256). | `4096` |
| `--sequential` | Ejecuta el pipeline secuencial (línea base para comparar). | Desactivado |
| `--dump-ast` | Imprime el AST serializado en formato COOL por `stdout`. | Desactivado |
| `--quiet` | Suprime el resumen de tiempos. | Desactivado |
| `-h`, `--help` | Muestra la ayuda. | — |

**Salidas y código de retorno**

- El AST (`--dump-ast`) va a `stdout`. Si se combina con el resumen de tiempos, el resumen se imprime por `stderr` para no contaminar el AST.
- Los errores léxicos y sintácticos van a `stderr`, ordenados por archivo, línea y columna, con el formato `"archivo", line L:C: [Fase error] mensaje`.
- Código de retorno `0` si el análisis fue exitoso; `1` si hubo errores de uso, de lectura del archivo o errores del programa analizado.

---

## Ejemplos

En Linux/macOS se usa `./cool_parser`; en Windows, `.\cool_parser.exe`.

**Análisis paralelo de un programa válido** (imprime el resumen de tiempos):

```bash
./cool_parser tests/valid_program.cl --threads 4
```

```text
=== COOL Parallel Front-End ===
Modo:           Paralelo
Hilos:          4
Bloques lex.:   1
Tokens totales: 197
Clases AST:     3
...
```

**Generar el AST serializado** (solo el AST, sin resumen de tiempos):

```bash
./cool_parser tests/valid_program.cl --dump-ast --quiet
```

**Recuperación de errores y orden determinista** (el archivo tiene un error en cada una de sus tres clases):

```bash
./cool_parser tests/syntax_errors.cl --threads 4
```

```text
"tests/syntax_errors.cl", line 2:21: [Syntax error] Unexpected token in expression (found ';')
"tests/syntax_errors.cl", line 8:24: [Syntax error] Expected parent class name after 'inherits' (found '{')
"tests/syntax_errors.cl", line 13:22: [Syntax error] Expected ')' after parenthesized expression (found ';')
```

**Comparar contra la línea base secuencial:**

```bash
./cool_parser tests/valid_program.cl --sequential
```

---

## Benchmark de escalabilidad

Compila el proyecto y, desde la raíz del repositorio, ejecuta:

```bash
python scripts/benchmark.py
```

El script genera programas COOL sintéticos de 500, 1500 y 3000 clases y, para cada escala:

1. Verifica que el AST (`--dump-ast`) en modo paralelo con 8 hilos tenga el mismo hash SHA-256 que el del modo secuencial.
2. Mide la mediana de 5 ejecuciones (más una de calentamiento) en modo secuencial y con 1, 2, 4 y 8 hilos.
3. Imprime una tabla Markdown con tiempos de lexer, parser y total, y el speedup respecto al modo secuencial.
4. Si `matplotlib` está disponible, guarda la gráfica en `docs/benchmark_results.png`.

La metodología y la interpretación de los resultados están en el [reporte técnico](docs/REPORTE_TECNICO.md#4-metodología-experimental).
