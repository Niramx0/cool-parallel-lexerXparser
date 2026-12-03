# COOL Parallel Front-End (Lexer por Bloques y Parser Paralelo por Clases)

Reimplementación y extensión concurrente en **C++17** del *front-end* (análisis léxico y sintáctico) para **COOL (*Classroom Object-Oriented Language*)**.

El proyecto sustituye el flujo secuencial tradicional acoplado a variables globales de Flex/Bison por una arquitectura paralela sin dependencias globales:
1. **Pre-escaneo de fronteras seguras** fuera de comentarios anidados `(* ... *)` y cadenas literales.
2. **Tokenización concurrente por bloques** sobre un `ThreadPool` con internamiento de cadenas protegido por `std::shared_mutex`.
3. **Cola acotada productor-consumidor** (`ConcurrentQueue`) para ensamblar el flujo ordenado de tokens.
4. **Parsing paralelo por clases** mediante un parser recursivo descendente aislado por clase con reconstrucción determinista del AST y reporte de errores ordenado por línea.

---

## Estructura del Repositorio

```text
cool-parallel-frontend/
├── Makefile                  # Compilación multiplataforma (Windows / Linux)
├── README.md                 # Instrucciones de compilación, uso y pruebas
├── docs/
│   └── REPORTE_TECNICO.md    # Diseño arquitectónico, sincronización y análisis
├── include/
│   ├── token.h               # Vocabulario léxico de COOL y definición de Symbol
│   ├── string_pool.h         # Tabla de internamiento de cadenas thread-safe
│   ├── token_queue.h         # Cola acotada productor-consumidor
│   ├── error_reporter.h      # Recolector concurrente y determinista de errores
│   ├── lexer.h               # Pre-escáner de bloques y tokenizador paralelo
│   ├── ast.h                 # Nodos del AST de COOL y serialización dump()
│   ├── parser.h              # Segmentador y parser recursivo descendente por clase
│   └── thread_pool.h         # Pool de hilos reutilizable con std::future
├── src/                      # Implementación de cada módulo y punto de entrada
├── tests/
│   ├── valid_program.cl      # Programa de prueba con todas las construcciones de COOL
│   └── syntax_errors.cl      # Prueba de recuperación y ordenamiento de errores
└── scripts/
    └── benchmark.py          # Generador de pruebas de escala y medición de Speedup

Requisitos y Compilación
Compilador C++17 con soporte de hilos (g++ >= 9 o MinGW-w64 en Windows).

Python 3.8+ (opcional, únicamente para ejecutar scripts/benchmark.py).

Compilación en Windows (PowerShell / CMD): g++ -std=c++17 -O3 -Wall -Wextra -Iinclude src/main.cpp src/string_pool.cpp src/lexer.cpp src/ast.cpp src/parser.cpp src/thread_pool.cpp -o cool_parser.exe -pthread

Instrucciones de Ejecución:

Uso: cool_parser <archivo.cl> [opciones]

Opciones:
  --threads <N>      Número de hilos trabajadores (por defecto: núcleos físicos/lógicos)
  --block-size <B>   Tamaño objetivo de bloque léxico en bytes (por defecto: 4096)
  --sequential       Ejecuta el pipeline secuencial (línea base)
  --dump-ast         Imprime el AST serializado en formato estándar de COOL
  --quiet            Suprime el resumen de tiempos en consola

Ejemplos de prueba:

Ejecución paralela sobre un programa válido:
.\cool_parser.exe tests/valid_program.cl --threads 4

Generación del AST compatible con el analizador semántico (semant):
.\cool_parser.exe tests/valid_program.cl --dump-ast --quiet

Validación de recuperación y orden determinista de errores sintácticos:
.\cool_parser.exe tests/syntax_errors.cl --threads 4

Ejecución del benchmark de escalabilidad (500, 1.500 y 3.000 clases):
python scripts/benchmark.py