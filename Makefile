CXX      := g++
CXXFLAGS := -std=c++17 -O3 -Wall -Wextra -Iinclude -pthread
LDFLAGS  := -pthread

SRCS     := src/main.cpp \
            src/string_pool.cpp \
            src/lexer.cpp \
            src/ast.cpp \
            src/parser.cpp \
            src/thread_pool.cpp

OBJS     := $(SRCS:.cpp=.o)

ifeq ($(OS),Windows_NT)
    TARGET := cool_parser.exe
    RM     := del /Q
else
    TARGET := cool_parser
    RM     := rm -f
endif

.PHONY: all clean test

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $(OBJS) $(LDFLAGS)

src/%.o: src/%.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

test: $(TARGET)
	./$(TARGET) tests/valid_program.cl

clean:
	$(RM) $(TARGET) src/*.o