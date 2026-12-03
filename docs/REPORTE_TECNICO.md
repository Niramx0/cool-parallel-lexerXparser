# Reporte Técnico: Front-End Paralelo para el Lenguaje COOL

## Resumen

Este proyecto reimplementa en C++17 el análisis léxico y sintáctico de **COOL** como un pipeline concurrente: el fuente se divide en bloques seguros que se tokenizan en paralelo, y cada clase se parsea como una tarea independiente. El diseño garantiza resultados deterministas (mismo AST y mismos mensajes de error, en el mismo orden, que la ejecución secuencial) y evita todo estado global mutable.

---

## 1. Motivación y limitaciones del enfoque secuencial

En la arquitectura clásica de Flex y Bison utilizada en el curso de Compiladores, el análisis léxico y sintáctico es estrictamente secuencial y depende de estado global mutable (`yytext`, `yyleng`, `curr_lineno`, `yylval` y las tablas globales `idtable` y `stringtable`, sin sincronización). Esto impide aprovechar procesadores multinúcleo al analizar proyectos con decenas o cientos de clases.

COOL tiene dos propiedades estructurales que lo hacen adecuado para paralelizar el *front-end*:

1. **Separación léxica estricta entre tipos e identificadores.** Los identificadores de tipo empiezan con mayúscula (`TYPEID`) y los de objeto con minúscula (`OBJECTID`), por lo que el parser no necesita retroalimentar al lexer (no hay *Lexer Hack*).
2. **Gramática de nivel superior plana.** Un programa es una lista secuencial de declaraciones `class`, sin clases anidadas ni espacios de nombres. La sintaxis interna de cada clase es independiente de las demás.

---

## 2. Arquitectura del pipeline concurrente

El sistema combina paralelismo de datos con un esquema productor-consumidor, en cuatro etapas:

```text
[Archivo .cl]
     │
     ▼
(1) Pre-escaneo lineal O(N) ──► Bloques con fronteras seguras
     │                          (fuera de cadenas y comentarios)
     ▼
(2) Lexer paralelo por bloques (ThreadPool) ──► StringPool (std::shared_mutex)
     │
     ▼
(3) ConcurrentQueue<TokenBlock> (cola acotada) ──► Flujo de tokens reordenado por bloque
     │
     ▼
(4) Segmentación por clase ──► Parser paralelo por clases (ThreadPool)
     │
     ▼
[ProgramNode (AST determinista)] + [ErrorReporter (errores ordenados)]
```

| Etapa | Componente | Hilos |
| :--- | :--- | :--- |
| 1 | `Lexer::find_safe_blocks` | Secuencial |
| 2 | `Lexer::tokenize_block`, `StringPool` | N trabajadores |
| 3 | `ConcurrentQueue<TokenBlock>` | N productores, 1 consumidor (hilo principal) |
| 4 | `Parser::segment_classes` | Secuencial |
| 4 | `Parser::parse_class_slice` | N trabajadores |

---

## 3. Decisiones técnicas y manejo de riesgos de concurrencia

### 3.1 Tokenización por bloques y comentarios anidados `(* ... *)`

Dividir el fuente en particiones rígidas de tamaño fijo (por ejemplo, cada 4 KB) rompe el análisis léxico de COOL por dos motivos:

- Un bloque puede empezar dentro de un comentario multilínea abierto en un bloque anterior (incluidos los anidados, como `(* ... (* ... *) ... *)`) o dentro de una cadena literal `"..."`.
- Un trabajador que empieza a mitad del archivo no conoce su línea ni su columna iniciales.

**Solución (`Lexer::find_safe_blocks`).** Antes de lanzar los hilos, un pre-escaneo lineal recorre los bytes del archivo sin construir tokens ni copiar texto. Mantiene solo el estado léxico mínimo (`NORMAL`, `LINE_COMMENT`, `BLOCK_COMMENT`, `STRING`), un contador de profundidad de comentarios (`comment_depth`) y los contadores `line` y `col`. Los cortes (`SourceBlock`) se emiten únicamente sobre espacios en blanco cuando el estado es `NORMAL` (es decir, fuera de comentarios y cadenas) y el bloque actual ya alcanzó el tamaño objetivo. Cada bloque recibe su `(start_line, start_col)` exacto, así que un trabajador puede tokenizarlo sin conocer nada de los anteriores.

Como los cortes solo ocurren con el estado en `NORMAL`, un comentario o una cadena nunca queda partido entre dos bloques; los bloques pueden, por tanto, superar el tamaño objetivo cuando contienen comentarios largos.

### 3.2 Internamiento de cadenas thread-safe (`StringPool`)

Igual que `Entry*` en el `stringtab.h` del compilador de referencia, cada lexema único se almacena una sola vez, y los tokens lo referencian mediante `using Symbol = const std::string*`. Comparar dos símbolos es comparar dos punteros, en tiempo $O(1)$.

- **Contenedor.** Se usa `std::unordered_set<std::string>` porque el estándar de C++ garantiza que las referencias y punteros a sus elementos siguen siendo válidos aunque ocurra un *rehash* (solo se invalidan los iteradores). Por eso un `Symbol` obtenido antes de una inserción posterior sigue siendo válido.
- **Sincronización.** `intern()` aplica una doble verificación sobre `std::shared_mutex`. Primero busca bajo `std::shared_lock`, de modo que muchos hilos del lexer consultan en paralelo las cadenas ya existentes. Solo si la cadena no está adquiere un `std::unique_lock` e inserta. Si dos hilos fallan la búsqueda a la vez con la misma cadena, `insert` devuelve la entrada ya existente al segundo, así que nunca se duplican símbolos.

### 3.3 Cola acotada productor-consumidor (`ConcurrentQueue<T>`)

Para desacoplar la producción de bloques tokenizados de su ensamblado y limitar el uso de memoria, se implementó una cola acotada (capacidad por defecto: 64 elementos) sobre `std::deque`, protegida por un `std::mutex` y dos variables de condición (`not_full_` y `not_empty_`). `push()` bloquea al productor cuando la cola está llena; `pop()` bloquea al consumidor cuando está vacía. No hay espera activa (*busy-waiting*).

El cierre es limpio: un hilo coordinador espera los `std::future` de todas las tareas de tokenización y entonces llama a `close()`. Este método despierta a todos los hilos en espera, y `pop()` devuelve `std::nullopt` cuando la cola está cerrada y vacía.

Los bloques llegan a la cola en orden arbitrario, según termine cada trabajador. El consumidor (el hilo principal) los coloca en `ordered_blocks[block_index]` y, al final, los concatena en orden. Así el flujo global de tokens es idéntico al de una tokenización secuencial.

### 3.4 Parsing paralelo por clases y determinismo

`Parser::segment_classes()` recorre el vector de tokens siguiendo la profundidad de llaves `{ ... }` para delimitar cada declaración `class ... ;` como un rango `ClassTokenSlice`. Si encuentra tokens que no pertenecen a una clase en el nivel superior, reporta un error y avanza hasta el siguiente `class`; si una clase omite su `}` o su `;`, un nuevo `class` en profundidad 0 inicia otro segmento.

Cada segmento se envía como tarea independiente al `ThreadPool`. Allí, un `ClassParser` recursivo descendente (con un nivel de función por nivel de precedencia de expresiones) construye el subárbol `ClassNode` con propiedad exclusiva (`std::unique_ptr`). Los parsers solo leen el vector de tokens, que es inmutable durante esta etapa, y escriben únicamente en sus propios nodos y en el `ErrorReporter` (protegido por mutex).

**Recuperación de errores en dos niveles:**

- *Por característica:* ante un error dentro de un atributo o método, el parser lanza una excepción interna (`ParsePanic`), sincroniza en el siguiente `;` de profundidad 0 (o en el `}` que cierra la clase) y sigue analizando el resto de la clase.
- *Por clase:* si el error impide continuar con la clase completa, esa clase se descarta (devuelve `nullptr`) sin afectar a las demás.

**El determinismo se garantiza en dos frentes:**

- **Integridad del AST.** Los `std::future<ClassPtr>` se recolectan en el orden exacto de aparición de las clases en el fuente, de modo que el AST no depende del orden en que terminen los hilos. El benchmark lo verifica comparando el hash SHA-256 de la salida de `--dump-ast` entre la ejecución secuencial y la paralela.
- **Orden de diagnósticos (`ErrorReporter`).** Los trabajadores terminan según la planificación del sistema operativo, así que los errores se almacenan con `(filename, line, column)` y se ordenan por esa clave antes de imprimirse. La salida de errores es la misma en cada ejecución.

---

## 4. Metodología experimental

El script `scripts/benchmark.py` automatiza las pruebas de carga:

- **Entradas.** Programas COOL sintéticos y válidos de 500, 1500 y 3000 clases. Cada clase tiene dos atributos y un método con `let`, `while` e `if`; las clases forman una jerarquía de herencia, y el archivo comienza con un comentario anidado para ejercitar el pre-escáner.
- **Configuraciones.** Modo secuencial (`--sequential`) y modo paralelo con 1, 2, 4 y 8 hilos.
- **Estadística.** Una ejecución de calentamiento descartada, seguida de 5 ejecuciones; se reporta la **mediana** de cada tiempo.
- **Métrica.** $\text{Speedup} = T_{\text{total, secuencial}} / T_{\text{total, paralelo}}$. Un valor mayor que 1.00× indica que el modo paralelo es más rápido.
- **Verificación de determinismo.** Para cada escala se compara el SHA-256 de `--dump-ast` entre el modo secuencial y el paralelo con 8 hilos.

**Qué incluyen los tiempos.** Se miden con `std::chrono::high_resolution_clock` dentro del propio programa. *Lexer* abarca el pre-escaneo, la creación y destrucción del `ThreadPool`, la tokenización y el reensamblado de tokens. *Parser* abarca la segmentación por clases, la creación y destrucción de su propio `ThreadPool` y el parsing. La lectura del archivo desde disco no se mide.

---

## 5. Resultados

El benchmark confirmó que el AST de la ejecución paralela con 8 hilos coincide con el de la ejecución secuencial (**AST SHA-256: OK**).

### Escala: 500 clases (241.9 KB, 41520 tokens)

| Modo / Hilos | Lexer (ms) | Parser (ms) | Total (ms) | Speedup |
| :--- | :---: | :---: | :---: | :---: |
| Secuencial | 8.22 | 2.84 | 11.06 | 1.00x |
| Paralelo (1 hilo) | 11.39 | 5.45 | 18.39 | 0.60x |

> **Pendiente:** esta tabla está incompleta. Faltan las filas de 2, 4 y 8 hilos, y las escalas de 1500 y 3000 clases. Se completan pegando aquí la salida de `python scripts/benchmark.py`, junto con el entorno de medición (CPU, número de núcleos y sistema operativo).

---

## 6. Análisis y limitaciones

**Lo que muestran los datos disponibles.** Con un solo hilo, el pipeline paralelo cuesta aproximadamente 1.7 veces el tiempo del secuencial (0.60×). Es el sobrecosto fijo de la arquitectura: creación y destrucción de los dos `ThreadPool`, sincronización de la cola y del `StringPool`, y reensamblado de bloques. Para que el modo paralelo compense ese costo, el cómputo repartido entre hilos debe superarlo; por eso el criterio de éxito de cada fila es un speedup mayor que 1.00×.

**Límite teórico (Ley de Amdahl).** La aceleración máxima está acotada por las fases que no se paralelizan en el diseño actual:

- el pre-escaneo lineal de fronteras (`find_safe_blocks`);
- el reensamblado de tokens (concatenación de los bloques en orden);
- la segmentación por clases (`segment_classes`);
- la creación y destrucción de los pools de hilos.

**Observaciones sobre el diseño actual** (derivadas de leer el código, no de perfilado):

- Las tareas son pequeñas: una por cada ~4 KB de fuente en el lexer y una por clase en el parser (cada una tarda microsegundos). Con poco trabajo por tarea, el costo de planificarlas puede dominar. `--block-size` permite probar bloques más grandes.
- Se crean dos `ThreadPool` por ejecución (uno para el lexer y otro para el parser). Reutilizar uno solo evitaría crear hilos dos veces.
- El alcance es léxico y sintáctico; no incluye análisis semántico. El volcado del AST (`--dump-ast`) usa el formato de texto de COOL para alimentar esa etapa.
- El hash del AST se verifica con 8 hilos en el benchmark; las demás configuraciones de hilos no se comparan automáticamente.
