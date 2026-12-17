// tests/models/qwen4exp/mem_ledger_test.cpp - the per-card device-memory ledger (mem_ledger.hpp): a card's weights,
// workspace and runtime-part bytes add up and give back, cards keep their own, a device past the cap is dropped, and
// reset clears all.
#include "basalt/models/qwen4exp/mem_ledger.hpp"

#include <cstdio>

namespace {
int fails = 0;
void check(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAIL %s\n", what);
        ++fails;
    }
}
using basalt::models::qwen4exp::MemCat;
using basalt::models::qwen4exp::MemLedger;
}  // namespace

int main() {
    MemLedger::reset();
    MemLedger::add(0, MemCat::Weights, 1000);
    MemLedger::add(0, MemCat::Weights, 500);
    MemLedger::add(0, MemCat::Workspace, 70);
    MemLedger::add(1, MemCat::Weights, 30);
    check(MemLedger::bytes(0, MemCat::Weights) == 1500, "one card's weights add up");
    check(MemLedger::bytes(0, MemCat::Workspace) == 70, "the categories keep apart");
    check(MemLedger::bytes(1, MemCat::Weights) == 30, "cards keep their own");
    MemLedger::sub(0, MemCat::Weights, 500);
    check(MemLedger::bytes(0, MemCat::Weights) == 1000, "a give-back comes off");
    MemLedger::add(0, MemCat::Draft, 11);
    MemLedger::add(1, MemCat::Tables, 22);
    MemLedger::add(1, MemCat::SessionState, 33);
    check(MemLedger::bytes(0, MemCat::Draft) == 11 && MemLedger::bytes(1, MemCat::Tables) == 22 &&
              MemLedger::bytes(1, MemCat::SessionState) == 33,
          "the runtime parts' categories count per card, apart from the weights and the workspace");
    MemLedger::sub(1, MemCat::Tables, 22);
    check(MemLedger::bytes(1, MemCat::Tables) == 0, "a runtime part's give-back comes off");
    MemLedger::add(MemLedger::kMaxDevices, MemCat::Weights, 9);
    check(MemLedger::bytes(MemLedger::kMaxDevices, MemCat::Weights) == 0, "a device past the cap is dropped");
    MemLedger::sub(-1, MemCat::Weights, 9);   // a negative device is past the cap too, not a crash
    MemLedger::reset();
    check(MemLedger::bytes(0, MemCat::Weights) == 0 && MemLedger::bytes(1, MemCat::Weights) == 0 &&
              MemLedger::bytes(0, MemCat::Draft) == 0 && MemLedger::bytes(1, MemCat::Tables) == 0 &&
              MemLedger::bytes(1, MemCat::SessionState) == 0,
          "reset clears every card and category");
    if (fails == 0) std::printf("mem_ledger_test: ok\n");
    return fails == 0 ? 0 : 1;
}