"""Who else holds each GPU's memory on Windows, for the hardware pane's per-card "other processes"
list and the split of the CUDA-runtime leftover.

NVML cannot read per-process GPU memory on Windows (it answers "not available" for every process),
but the WDDM performance counters can -- the same source Task Manager's "Dedicated GPU memory"
column reads.  This takes their resident ("Local Usage") figure per process, keeping the adapter LUID
each one sits on, so the server can match a process to the card the engine reports for it.  Two honest
limits.  The figures double-count memory several processes share (a window surface counts for the
app, `csrss` and `dwm` alike), so they are approximate; and Basalt's own engine is left out -- this
is the list of everyone *else* on the card.  Windows-only: anywhere else the reading is empty."""
from __future__ import annotations

import subprocess
import sys
import threading
import time

try:
    import psutil
except ImportError:  # pragma: no cover - without it there are no names to show
    psutil = None

_TTL = 10.0                 # seconds a reading stays fresh before it is refreshed in the background
_ENGINE = "basalt"          # the engine's own processes are not "other"
_QUERY = ("Get-CimInstance Win32_PerfFormattedData_GPUPerformanceCounters_GPUProcessMemory | "
          "ForEach-Object { '{0}|{1}' -f $_.Name, $_.LocalUsage }")

_lock = threading.Lock()
_rows: list[dict] = []
_stamp: float | None = None
_busy = False


def _read() -> list[dict]:
    """One reading of the counters: every process holding resident GPU memory, on every adapter it
    sits on, Basalt's engine excluded, as {pid, luid, name, bytes} -- luid the adapter's 64-bit value,
    the number both `INFO card_luids=` and the counter instance names spell.  A process on two cards
    appears once per card.  [] when the counters cannot be read."""
    if psutil is None:
        return []
    try:
        run = subprocess.run(["powershell", "-NoProfile", "-NonInteractive", "-Command", _QUERY],
                             capture_output=True, text=True, timeout=20)
    except (OSError, subprocess.SubprocessError):
        return []
    if run.returncode != 0:
        return []
    held: dict[tuple[int, int], int] = {}
    for line in run.stdout.splitlines():
        instance, sep, val = line.strip().rpartition("|")
        if not sep:
            continue
        fields = instance.split("_")       # pid_<pid>_luid_0x<high>_0x<low>_phys_<n>
        if len(fields) < 5 or not fields[1].isdigit() or fields[2] != "luid":
            continue
        try:
            b = int(val)
            luid = (int(fields[3], 16) << 32) | int(fields[4], 16)
        except ValueError:
            continue
        if b > 0:
            key = (int(fields[1]), luid)
            held[key] = held.get(key, 0) + b
    out = []
    for (pid, luid), b in held.items():
        try:
            name = psutil.Process(pid).name() or f"pid {pid}"
        except Exception:  # noqa: BLE001 - a process that vanished between reading and naming
            name = f"pid {pid}"
        stem = name[:-4] if name.lower().endswith(".exe") else name
        if stem.lower() == _ENGINE:
            continue
        out.append({"pid": pid, "luid": luid, "name": stem, "bytes": b})
    return out


def _refresh() -> None:
    global _rows, _stamp, _busy
    try:
        rows = _read()
    except Exception:  # noqa: BLE001 - a reading must never take the server down
        rows = None
    with _lock:
        if rows is not None:
            _rows = rows            # a failed reading keeps the last good one
        _stamp = time.monotonic()
        _busy = False


def by_luid() -> dict[str, list[dict]]:
    """The other processes' resident GPU memory grouped by adapter, as {luid: [{pid, name, bytes}]},
    each card's list biggest first.  The luid key is the engine's card LUID in the same lowercase hex
    (`INFO card_luids=` uses), so a card's processes are found under its own luid.  The last good
    reading until a fresh one lands in the background, so a poll never waits on the counters.
    Windows-only ({} elsewhere), and the figures double-count memory shared between processes, so
    they are approximate."""
    global _busy
    if sys.platform != "win32":
        return {}
    with _lock:
        spawn = (_stamp is None or time.monotonic() - _stamp >= _TTL) and not _busy
        if spawn:
            _busy = True
        rows = list(_rows)
    if spawn:
        threading.Thread(target=_refresh, daemon=True).start()
    out: dict[str, list[dict]] = {}
    for r in rows:
        out.setdefault(format(r["luid"], "x"), []).append({"pid": r["pid"], "name": r["name"], "bytes": r["bytes"]})
    for lst in out.values():
        lst.sort(key=lambda r: -r["bytes"])
    return out