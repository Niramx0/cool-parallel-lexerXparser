# Reporte Técnico: Front-End Paralelo para el Lenguaje COOL

## 1. Motivación y Limitaciones del Enfoque Secuencial
En la arquitectura clásica de Flex y Bison utilizada en el curso de Compiladores, el análisis léxico y sintáctico opera de forma estrictamente secuencial y depende de estado global mutable (`yytext`, `yyleng`, `curr_lineno`, `yylval` y tablas globales `idtable`/`stringtable` sin sincronización). Esta arquitectura impide aprovechar procesadores multinúcleo al analizar proyectos con decenas o cientos de clases.

El lenguaje **COOL** posee dos propiedades estructurales que lo hacen idóneo para la paralelización del *front-end*:
1. **Separación léxica estricta entre tipos e identificadores:** Los identificadores de tipo comienzan con mayúscula (`TYPEID`) y los de objeto con minúscula (`OBJECTID`), eliminando la retroalimentación semántica hacia el parser (*Lexer Hack*).
2. **Gramática de nivel superior plana:** Un programa en COOL es una lista secuencial de declaraciones `class` sin anidamiento de clases ni espacios de nombres jerárquicos. La sintaxis interna de cada clase es completamente independiente de las demás.

---

## 2. Arquitectura General del Pipeline Concurrente

El sistema implementa un pipeline híbrido de paralelismo de datos y modelo productor-consumidor compuesto por cuatro etapas:

```text
[Archivo .cl]
     │
     ▼
(1) Pre-escaneo Lineal O(N) ──► Fronteras seguras (fuera de strings y comentarios anidados)
     │
     ▼
(2) Lexer Paralelo por Bloques (ThreadPool) ──► StringPool (std::shared_mutex)
     │
     ▼
(3) ConcurrentQueue<TokenBlock> (Cola Acotada) ──► Flujo ordenado de Tokens
     │
     ▼
(4) Segmentación por Clase ──► Parser Paralelo por Clases (ThreadPool)
     │
     ▼
[ProgramNode (AST Determinista)] + [ErrorReporter Ordenado]

3. Decisiones Técnicas y Resolución de Riesgos de Concurrencia3.1. Tokenización por Bloques y Comentarios Anidados (* ... *)Dividir un archivo fuente en particiones rígidas de tamaño fijo (por ejemplo, cada 4 KB) introduce dos fallos críticos en COOL:Un bloque puede iniciar dentro de un comentario multilínea abierto en un bloque anterior (incluyendo comentarios anidados (* ... (* ... *) ... *)) o dentro de una cadena literal "...".Un trabajador que inicia a mitad del archivo desconoce su número de línea inicial.Solución implementada (Lexer::find_safe_blocks):Antes de lanzar los hilos trabajadores, se ejecuta un pre-escaneo lineal sobre los bytes del archivo sin reservar memoria dinámica ni construir tokens. Este escáner mantiene únicamente el estado léxico mínimo (NORMAL, LINE_COMMENT, BLOCK_COMMENT, STRING), un contador de profundidad de anidamiento (comment_depth) y los contadores line y col. Los cortes de bloque (SourceBlock) solo se emiten sobre espacios en blanco cuando state == NORMAL y comment_depth == 0, inyectando a cada bloque su (start_line, start_col) exacto.3.2. Internamiento de Cadenas Thread-Safe (StringPool)Al igual que Entry* en stringtab.h, cada lexema único se almacena una sola vez en memoria bajo el alias using Symbol = const std::string*, permitiendo comparaciones en tiempo $O(1)$.Se emplea std::unordered_set<std::string> porque el estándar C++ garantiza estabilidad de referencias/punteros incluso durante operaciones de rehash.La sincronización utiliza el patrón Double-Checked Locking sobre std::shared_mutex: múltiples hilos del lexer consultan simultáneamente cadenas ya existentes bajo std::shared_lock, adquiriendo exclusividad (std::unique_lock) únicamente cuando aparece un lexema nuevo.3.3. Cola Acotada Productor-Consumidor (ConcurrentQueue<T>)Para desacoplar la producción de bloques tokenizados del ensamblaje del flujo global y acotar el consumo de memoria, se implementó una cola circular protegida por std::mutex y dos variables de condición (not_full_ y not_empty_), evitando espera activa (busy-waiting) y garantizando un cierre limpio mediante close().3.4. Parsing Paralelo por Clases y DeterminismoParser::segment_classes() recorre el vector de tokens rastreando la profundidad de llaves { ... } para delimitar cada declaración class ... ; en un rango ClassTokenSlice. Cada segmento se envía como tarea independiente al ThreadPool, donde un ClassParser recursivo descendente construye su subárbol ClassNode con propiedad exclusiva (std::unique_ptr) y recuperación de pánico sincronizada en ; y }.El determinismo se garantiza en dos frentes:Integridad del AST: Los subárboles std::future<ClassPtr> se recolectan en el orden exacto de aparición de las clases en el archivo fuente, produciendo un AST idéntico bit a bit al del modo secuencial.Orden de Diagnósticos (ErrorReporter): Como los trabajadores finalizan según la planificación del sistema operativo, los errores se almacenan con su (filename, line, column) y se ordenan lexicográficamente antes de imprimirse.4. Evaluación Experimental y EscalabilidadEl script scripts/benchmark.py automatiza pruebas de carga sintéticas (500, 1.500 y 3.000 clases) midiendo la mediana de 5 ejecuciones por configuración y verificando mediante huella SHA-256 que la salida --dump-ast en paralelo coincida exactamente con la ejecución secuencial.Archivos pequeños (< 50 KB): El tiempo de parsing es inferior a 2 ms, por lo que el costo de creación de hilos y planificación del sistema operativo domina sobre el cómputo útil.Proyectos de mediana y gran escala (500 a 3.000 clases): La carga de trabajo por hilo amortiza el overhead de sincronización, logrando aceleraciones crecientes al escalar de 1 a 4/8 hilos, limitadas únicamente por la fase secuencial inicial de lectura de disco y pre-escaneo lineal (Ley de Amdahl).

### Escala: 500 clases (241.9 KB, 41520 tokens) | AST SHA-256: OK
| Modo / Hilos | Lexer (ms) | Parser (ms) | Total (ms) | Speedup |
| :--- | :---: | :---: | :---: | :---: |
| Secuencial | 8.22 | 2.84 | 11.06 | 1.00x |
| Paralelo (1 hilos) | 11.39 | 5.45 | 18.39 | 0.60x |