// src/program/serve/card_facts.hpp - the per-card facts of the INFO cards=, card_luids= and runtime_parts= lines and
// their field list (CPU only, so the lines' shape is tested without a GPU).
#pragma once

#include <cstdint>
#include <cstdio>
#include <string>

namespace basalt::program::serve {

/// One card's facts on the INFO cards= line: the experts it holds and the VRAM their slots take, the KV cache's VRAM,
/// the card's non-expert weights, the prompt/decode workspace and the CUDA runtime's own device bytes (-1 in the
/// three: the model does not track them), the host-to-device bandwidth as the start measured it (0: not measured).
struct CardFacts {
    int device = 0;
    int64_t expert_slots = 0;
    double h2d_gbps = 0;
    uint64_t expert_bytes = 0;
    int64_t kv_bytes = -1;
    int64_t weights_bytes = -1;
    int64_t workspace_bytes = -1;
    int64_t runtime_bytes = -1;
};

/// One card's fields: `<bus id>/<expert slots>/<GB/s or ->/<expert MiB>/<KV MiB or ->/<weights MiB or ->/
/// <workspace MiB or ->/<runtime MiB or ->`.  A negative byte figure is `-`; the cards are joined with `;`.
inline std::string card_fields(const std::string& bus, const CardFacts& c) {
    char gbps[32] = "-";
    if (c.h2d_gbps > 0) std::snprintf(gbps, sizeof gbps, "%.1f", c.h2d_gbps);
    const auto mib = [](int64_t bytes) { return bytes >= 0 ? std::to_string(bytes >> 20) : std::string("-"); };
    return bus + "/" + std::to_string(c.expert_slots) + "/" + gbps + "/" + std::to_string(c.expert_bytes >> 20) + "/" +
           mib(c.kv_bytes) + "/" + mib(c.weights_bytes) + "/" + mib(c.workspace_bytes) + "/" + mib(c.runtime_bytes);
}

/// One card's entry on the INFO card_luids= line: `<bus id>/<luid>`, the card's WDDM adapter LUID as the 64-bit value
/// `(HighPart << 32) | LowPart` in lowercase hex, no `0x` and no leading zeros.  The cards are joined with `;`, as the
/// cards= line's are.
inline std::string card_luid_fields(const std::string& bus, uint64_t luid) {
    char hex[24];
    std::snprintf(hex, sizeof hex, "%llx", (unsigned long long) luid);
    return bus + "/" + hex;
}

/// One card's entry on the INFO runtime_parts= line: `<bus id>/<draft MiB>/<tables MiB>/<state MiB>` - the card's
/// speculative decoder's tables, its other untagged decode/serve tables and its sessions' state bytes, in whole MiB
/// (`bytes >> 20`, as the cards= line's figures; a part under a MiB reads 0).  The cards are joined with `;`, as the
/// cards= line's are.
inline std::string runtime_part_fields(const std::string& bus, int64_t draft_bytes, int64_t table_bytes,
                                       int64_t state_bytes) {
    const auto mib = [](int64_t bytes) { return std::to_string(bytes >> 20); };
    return bus + "/" + mib(draft_bytes) + "/" + mib(table_bytes) + "/" + mib(state_bytes);
}

}  // namespace basalt::program::serve