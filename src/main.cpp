#include "ast.h"
#include "error_reporter.h"
#include "lexer.h"
#include "parser.h"
#include "string_pool.h"
#include "thread_pool.h"
#include "token.h"
#include "token_queue.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <future>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace {

struct CliOptions {
    std::string filename;
    size_t num_threads = std::max<size_t>(1, std::thread::hardware_concurrency());
    size_t block_size = 4096;
    size_t queue_capacity = 64;
    bool sequential = false;
    bool dump_ast = false;
    bool quiet = false;
};

void print_usage(const char* prog_name) {
    std::cerr << "Uso: " << prog_name << " <archivo.cl> [opciones]\n"
              << "Opciones:\n"
              << "  --threads <N>      Numero de hilos trabajadores (por defecto: nucleos CPU)\n"
              << "  --block-size <B>   Tamano objetivo de bloque lexico en bytes (por defecto: 4096)\n"
              << "  --sequential       Ejecuta el pipeline secuencial (linea base)\n"
              << "  --dump-ast         Imprime el AST serializado en formato COOL\n"
              << "  --quiet            Suprime el resumen de tiempos en consola\n";
}

bool parse_args(int argc, char* argv[], CliOptions& opts) {
    if (argc < 2) {
        return false;
    }

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            return false;
        } else if (arg == "--threads" && i + 1 < argc) {
            opts.num_threads = std::max<size_t>(1, std::stoull(argv[++i]));
        } else if (arg == "--block-size" && i + 1 < argc) {
            opts.block_size = std::max<size_t>(256, std::stoull(argv[++i]));
        } else if (arg == "--sequential") {
            opts.sequential = true;
        } else if (arg == "--dump-ast") {
            opts.dump_ast = true;
        } else if (arg == "--quiet") {
            opts.quiet = true;
        } else if (!arg.empty() && arg[0] != '-') {
            opts.filename = arg;
        } else {
            std::cerr << "Opcion desconocida o incompleta: " << arg << "\n";
            return false;
        }
    }

    return !opts.filename.empty();
}

bool read_file(const std::string& path, std::string& content) {
    std::ifstream file(path, std::ios::in | std::ios::binary);
    if (!file) {
        return false;
    }
    std::ostringstream buffer;
    buffer << file.rdbuf();
    content = buffer.str();
    return true;
}

} // namespace

int main(int argc, char* argv[]) {
    CliOptions opts;
    if (!parse_args(argc, argv, opts)) {
        print_usage(argv[0]);
        return 1;
    }

    std::string source;
    if (!read_file(opts.filename, source)) {
        std::cerr << "Error: No se pudo abrir el archivo '" << opts.filename << "'\n";
        return 1;
    }

    StringPool string_pool;
    ErrorReporter reporter;
    Lexer lexer(opts.filename, source, string_pool, reporter);

    using Clock = std::chrono::high_resolution_clock;
    auto t_start = Clock::now();

    std::vector<Token> all_tokens;
    std::unique_ptr<ProgramNode> program;
    size_t num_blocks = 1;
    size_t num_classes = 0;

    auto t_lex_start = Clock::now();

    if (opts.sequential) {
        all_tokens = lexer.tokenize_sequential();
    } else {
        ThreadPool pool(opts.num_threads);

        // 1. Pre-escaneo lineal para dividir el archivo en bloques seguros
        std::vector<SourceBlock> safe_blocks = lexer.find_safe_blocks(opts.block_size);
        num_blocks = safe_blocks.size();

        if (safe_blocks.empty()) {
            all_tokens.emplace_back(TokenType::END_OF_FILE, string_pool.intern("<EOF>"), 1, 1);
        } else {
            // 2. Cola acotada productor-consumidor entre el Lexer y el ensamblador de tokens
            ConcurrentQueue<TokenBlock> token_queue(opts.queue_capacity);
            std::vector<std::future<void>> lex_futures;
            lex_futures.reserve(safe_blocks.size());

            for (const auto& blk : safe_blocks) {
                lex_futures.push_back(pool.submit([&lexer, &token_queue, blk]() {
                    TokenBlock tb = lexer.tokenize_block(blk);
                    token_queue.push(std::move(tb));
                }));
            }

            // Hilo coordinador que cierra la cola cuando todos los bloques fueron tokenizados
            std::thread closer([&lex_futures, &token_queue]() {
                for (auto& fut : lex_futures) {
                    fut.get();
                }
                token_queue.close();
            });

            // Consumidor: extrae bloques de la cola y los ubica por su indice original
            std::vector<std::vector<Token>> ordered_blocks(safe_blocks.size());
            size_t total_tokens = 1; // +1 para END_OF_FILE
            while (auto tb = token_queue.pop()) {
                total_tokens += tb->tokens.size();
                ordered_blocks[tb->block_index] = std::move(tb->tokens);
            }
            closer.join();

            all_tokens.reserve(total_tokens);
            for (auto& blk_tokens : ordered_blocks) {
                for (auto& tok : blk_tokens) {
                    all_tokens.push_back(std::move(tok));
                }
            }
            uint32_t eof_line = all_tokens.empty() ? 1 : all_tokens.back().line;
            all_tokens.emplace_back(TokenType::END_OF_FILE, string_pool.intern("<EOF>"), eof_line, 1);
        }
    }

    auto t_lex_end = Clock::now();
    auto t_parse_start = Clock::now();

    Parser parser(opts.filename, all_tokens, string_pool, reporter);
    if (opts.sequential) {
        program = parser.parse_sequential();
    } else {
        ThreadPool parse_pool(opts.num_threads);
        program = parser.parse_parallel(parse_pool);
    }

    auto t_parse_end = Clock::now();
    auto t_end = Clock::now();

    if (program) {
        num_classes = program->classes.size();
    }

    if (reporter.has_errors()) {
        reporter.print_all(std::cerr);
        return 1;
    }

    if (opts.dump_ast && program) {
        program->dump(std::cout);
    }

    if (!opts.quiet) {
        double lex_ms = std::chrono::duration<double, std::milli>(t_lex_end - t_lex_start).count();
        double parse_ms = std::chrono::duration<double, std::milli>(t_parse_end - t_parse_start).count();
        double total_ms = std::chrono::duration<double, std::milli>(t_end - t_start).count();

        std::ostream& out = opts.dump_ast ? std::cerr : std::cout;
        out << "=== COOL Parallel Front-End ===\n"
            << "Modo:           " << (opts.sequential ? "Secuencial" : "Paralelo") << "\n"
            << "Hilos:          " << (opts.sequential ? 1 : opts.num_threads) << "\n"
            << "Bloques lex.:   " << num_blocks << "\n"
            << "Tokens totales: " << all_tokens.size() << "\n"
            << "Clases AST:     " << num_classes << "\n"
            << "Simbolos pool:  " << string_pool.size() << "\n"
            << "Tiempo Lexer:   " << lex_ms << " ms\n"
            << "Tiempo Parser:  " << parse_ms << " ms\n"
            << "Tiempo Total:   " << total_ms << " ms\n";
    }

    return 0;
}