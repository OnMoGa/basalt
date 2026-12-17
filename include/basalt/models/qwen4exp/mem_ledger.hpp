// include/basalt/models/qwen4exp/mem_ledger.hpp - qwen4exp's per-card device-memory ledger: the bytes the engine's own
// cudaMalloc sites hold on each card (CUDA ordinal), by category, for the INFO cards= line's weights and workspace
// figures.  Sites feed it when they allocate (and give bytes back when a bounded-lived allocation frees); the engine
// reads it once a second.  What the engine does not allocate - the CUDA context, graphs, lazily loaded modules - is
// not here: the shared server takes the runtime's figure from what is left of the card's used memory.
//
// Header-only and CUDA-free (the host tests compile it): callers pass the device the allocation lands on, which is
// the current one at a cudaMalloc.  Atomics: a prompt worker thread allocates beside the serving thread.
#pragma once

#include <atomic>
#include <cstdint>

namespace basalt::models::qwen4exp {

/// What an allocation is on the INFO cards= line: the card's non-expert weights, or the prompt/decode-window buffers
/// and scratch.
enum class MemCat { Weights, Workspace };

class MemLedger {
public:
    /// More cards than this are dropped (a start names few enough that this cannot happen in practice).
    static constexpr int kMaxDevices = 32;
    static constexpr int kCats = 2;

    static void add(int dev, MemCat cat, uint64_t bytes) {
        if ((unsigned) dev < (unsigned) kMaxDevices)
            cells_[(size_t) dev * kCats + (size_t) cat].fetch_add(bytes, std::memory_order_relaxed);
    }
    static void sub(int dev, MemCat cat, uint64_t bytes) {
        if ((unsigned) dev < (unsigned) kMaxDevices)
            cells_[(size_t) dev * kCats + (size_t) cat].fetch_sub(bytes, std::memory_order_relaxed);
    }
    static uint64_t bytes(int dev, MemCat cat) {
        if ((unsigned) dev >= (unsigned) kMaxDevices) return 0;
        return cells_[(size_t) dev * kCats + (size_t) cat].load(std::memory_order_relaxed);
    }
    /// A new start's ledger (the process holds one engine's state; a second start in it counts from nothing).
    static void reset() {
        for (auto& c : cells_) c.store(0, std::memory_order_relaxed);
    }

private:
    static inline std::atomic<uint64_t> cells_[kMaxDevices * kCats]{};
};

}  // namespace basalt::models::qwen4exp