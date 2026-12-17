// tests/program/card_facts_test.cpp - the per-card field lists of the INFO cards=, card_luids= and runtime_parts=
// lines (card_facts.hpp): the eight fields in order, `-` for every figure the engine does not track, the measured
// link's one decimal, the card LUID's hex spelling, and the runtime residual's three parts in whole MiB.
#include "card_facts.hpp"

#include <cstdio>
#include <string>

namespace {
int fails = 0;
void check(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAIL %s\n", what);
        ++fails;
    }
}
}  // namespace

int main() {
    using basalt::program::serve::card_fields;
    using basalt::program::serve::card_luid_fields;
    using basalt::program::serve::runtime_part_fields;
    using basalt::program::serve::CardFacts;
    {   // every figure known
        CardFacts c;
        c.device = 0;
        c.expert_slots = 452;
        c.h2d_gbps = 24.36;
        c.expert_bytes = 8ull << 30;
        c.kv_bytes = 2ll << 30;
        c.weights_bytes = 3ll << 30;
        c.workspace_bytes = 512ll << 20;
        c.runtime_bytes = 700ll << 20;
        check(card_fields("0000:c:00.0", c) == "0000:c:00.0/452/24.4/8192/2048/3072/512/700", "the eight fields in order");
    }
    {   // a model that tracks none of the three, no KV and no measured link
        CardFacts c;
        c.expert_bytes = 1ll << 20;
        check(card_fields("bus", c) == "bus/0/-/1/-/-/-/-", "unknown figures are `-`");
    }
    {   // zero is a figure, not `-`: the KV and the three the model counts
        CardFacts c;
        c.kv_bytes = 1048576;   // 1 MiB
        c.weights_bytes = 0;
        c.workspace_bytes = 0;
        c.runtime_bytes = 0;
        check(card_fields("b", c) == "b/0/-/0/1/0/0/0", "zero bytes are 0, not `-`");
    }
    {   // the card_luids= line's entry: the bus id, then the LUID in lowercase hex, no `0x`, no leading zeros
        check(card_luid_fields("0000:c:00.0", 0xf206ull) == "0000:c:00.0/f206", "the LUID is hex without leading zeros");
        check(card_luid_fields("0000:3:00.0", 0xffffffff00011ec9ull) == "0000:3:00.0/ffffffff00011ec9",
              "a full-width LUID keeps both halves");
        check(card_luid_fields("b", 0) == "b/0", "no LUID reads 0");
    }
    {   // the runtime_parts= line's entry: the bus id, then the three parts in whole MiB (bytes >> 20)
        check(runtime_part_fields("0000:c:00.0", 220ll << 20, 3ll << 20, 73ll << 20) == "0000:c:00.0/220/3/73",
              "the three parts in order, in MiB");
        check(runtime_part_fields("b", 0, 0, 0) == "b/0/0/0", "zero parts are 0, not `-`");
        check(runtime_part_fields("b", (1ll << 20) - 1, 1048576, (1ll << 20) + 1) == "b/0/1/1",
              "a part under a MiB truncates to 0, as the cards= line's figures do");
    }
    if (fails == 0) std::printf("card_facts_test: ok\n");
    return fails == 0 ? 0 : 1;
}