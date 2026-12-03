#include "string_pool.h"
#include <mutex>

Symbol StringPool::intern(const std::string& str) {
    // 1. Camino rápido: múltiples hilos del lexer leen en paralelo sin bloquearse
    {
        std::shared_lock<std::shared_mutex> read_lock(mutex_);
        auto it = pool_.find(str);
        if (it != pool_.end()) {
            return &(*it);
        }
    }

    // 2. Camino exclusivo: solo si la cadena no existe se adquiere escritura
    std::unique_lock<std::shared_mutex> write_lock(mutex_);
    auto [it, inserted] = pool_.insert(str);
    return &(*it);
}

size_t StringPool::size() const {
    std::shared_lock<std::shared_mutex> read_lock(mutex_);
    return pool_.size();
}