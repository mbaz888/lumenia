// ============================================================================
// spsc_ring.h - Cola circular estatica single-producer / single-consumer
//
// Sin asignacion dinamica. Un solo productor y un solo consumidor (pueden ser
// tareas distintas). Indices monotonos uint32_t con std::atomic
// release/acquire: seguros frente al desbordamiento del indice.
// ============================================================================

#pragma once

#include <atomic>
#include <cstdint>

namespace commands {

template <typename T, uint32_t Capacity>
class SpscRing {
 public:
  static constexpr uint32_t kCapacity = Capacity;
  static_assert(Capacity > 0 && (Capacity & (Capacity - 1)) == 0,
                "Capacity debe ser potencia de 2");

  // Productor: devuelve false si la cola esta llena (se cuenta como perdido).
  bool push(const T& value) {
    const uint32_t head = head_.load(std::memory_order_relaxed);
    const uint32_t tail = tail_.load(std::memory_order_acquire);
    if ((head - tail) >= kCapacity) {
      dropped_.fetch_add(1, std::memory_order_relaxed);
      return false;
    }
    buffer_[head & kMask] = value;
    head_.store(head + 1, std::memory_order_release);
    return true;
  }

  // Consumidor: devuelve false si la cola esta vacia.
  bool pop(T& out) {
    const uint32_t tail = tail_.load(std::memory_order_relaxed);
    const uint32_t head = head_.load(std::memory_order_acquire);
    if (tail == head) return false;
    out = buffer_[tail & kMask];
    tail_.store(tail + 1, std::memory_order_release);
    return true;
  }

  bool empty() const {
    return tail_.load(std::memory_order_acquire) ==
           head_.load(std::memory_order_acquire);
  }

  uint32_t dropped() const {
    return dropped_.load(std::memory_order_relaxed);
  }

  // Solo sin concurrencia (arranque/pruebas).
  void reset() {
    head_.store(0, std::memory_order_relaxed);
    tail_.store(0, std::memory_order_relaxed);
    dropped_.store(0, std::memory_order_relaxed);
  }

 private:
  static constexpr uint32_t kMask = Capacity - 1;

  T buffer_[Capacity]{};
  std::atomic<uint32_t> head_{0};     // siguiente posicion de escritura
  std::atomic<uint32_t> tail_{0};     // siguiente posicion de lectura
  std::atomic<uint32_t> dropped_{0};  // elementos descartados por lleno
};

}  // namespace commands
