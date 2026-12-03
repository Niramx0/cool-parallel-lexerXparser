#pragma once

#include "token.h"
#include <shared_mutex>
#include <string>
#include <unordered_set>

class StringPool {
public:
    StringPool() = default;
    ~StringPool() = default;

    StringPool(const StringPool&) = delete;
    StringPool& operator=(const StringPool&) = delete;

    // Retorna una dirección única y estable en memoria para 'str'
    Symbol intern(const std::string& str);

    // Total de cadenas únicas registradas
    size_t size() const;

private:
    mutable std::shared_mutex mutex_;
    std::unordered_set<std::string> pool_;
};