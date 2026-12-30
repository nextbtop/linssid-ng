# LinSSID-NG Architecture

LinSSID-NG is a clean-slate C++20 and pure Qt6 Widgets Wi-Fi spectrum and channel analyzer designed for modern Linux desktops (Wayland and X11).

## Module Overview

```mermaid
flowchart LR
  subgraph Kernel["Linux Kernel & Daemons"]
    NL["cfg80211 / nl80211"]
    NM["NetworkManager / iwd (D-Bus)"]
    RF["/sys/class/rfkill"]
  end

  subgraph Helper["Optional Privileged Helper"]
    H["linssid-ng-scan-helper (libnl only, no Qt)"]
  end

  subgraph Backend["linssid_ng_backend"]
    NLR["Nl80211Reader (GET_SCAN + MCGRP_SCAN)"]
    DBT["DbusScanTrigger"]
    PKT["PolkitScanTrigger"]
    HYB["HybridScanBackend"]
    REP["ReplayBackend"]
    DIAG["WifiDiagnostics"]
  end

  subgraph Core["linssid_ng_core (no GUI)"]
    MOD["Models & ChannelMath"]
    IE["IeParser (binary 802.11 IEs)"]
    OUI["OuiDatabase (embedded IEEE TSV)"]
    SER["SnapshotSerializer (JSON / CSV)"]
  end

  subgraph UI["linssid_ng_ui (Qt6 Widgets)"]
    MW["MainWindow"]
    TBL["ApTableModel + Proxy + FilterBar"]
    INS["InspectorDrawer"]
    CH["ChannelGraphWidget + TimeGraphWidget"]
  end

  NL --> NLR
  NLR --> IE
  OUI --> IE
  IE --> MOD
  NLR --> HYB
  NM --> DBT
  DBT --> HYB
  H <--> PKT
  PKT --> HYB
  H --> NL
  RF --> DIAG
  SER <--> REP
  HYB --> MW
  REP --> MW
  DIAG --> MW
  MW --> TBL
  MW --> INS
  MW --> CH
```

## Key Design Decisions

### 1. Wayland-Safe Privilege Separation
Running an entire Qt GUI under `sudo` breaks Wayland session access and expands the attack surface. In LinSSID-NG:
- The GUI process **never runs as root**.
- `Nl80211Reader` reads cached scan dumps unprivileged via `NL80211_CMD_GET_SCAN` and listens to `NL80211_MULTICAST_GROUP_SCAN` via a non-blocking socket integrated with `QSocketNotifier`.
- `DbusScanTrigger` asks NetworkManager (`RequestScan`) or `iwd` (`Station.Scan`) to trigger active scans without password prompts.
- For rapid 1–2 s active scans or systems without NetworkManager/`iwd`, users can opt into the standalone **`linssid-ng-scan-helper`** (~200 LOC, `libnl` only, zero Qt dependency). It runs in a single Polkit-authenticated session (`pkexec --disable-internal-agent`), strictly validates interface indices (`1..65535`), enforces a 1000 ms per-interface rate limit, verifies the target is an `nl80211` wireless device, and exits immediately on `QUIT` or EOF.

### 2. Frequency-First Tri-Band Spectrum Math
6 GHz uses non-linear numbering (`ch 2 = 5935 MHz`, `ch 1..233 = 5950 + 5*ch`) and overlapping `320-1` / `320-2` EHT channelizations. `ChannelMath` performs all overlap and drawing math from exact **center frequency (MHz) ± half channel width**, keeping `20 / 40 / 80 / 160 / 80+80 / 320 MHz` envelopes accurate across 2.4, 5, and 6 GHz.

### 3. Direct Binary 802.11 IE Decoding
Instead of scraping fragile `iw` CLI text output, `IeParser` decodes raw TLV streams from `NL80211_BSS_INFORMATION_ELEMENTS` and `NL80211_BSS_BEACON_IES` (merged via `Nl80211Reader::mergeIeBlobs`):
- SSID (UTF-8 and hidden/all-zero), Supported/Extended Rates, Country, and BSS Load (`stationCount`, channel utilization, admission capacity).
- HT (`45`/`61`), VHT (`191`/`192`), HE (`255` Ext `35`/`36`, including optional 6 GHz Operation Info offsets), and EHT (`255` Ext `106`/`108`, including 320 MHz).
- RSN (`48`), RSNX (`244`, SAE H2E), and Vendor Specific (`221`: WPA1, WPS, OWE Transition Mode).

### 4. Zero-Flicker Model & Offline Replay
- `ApTableModel` tracks APs in place by normalized BSSID, preserving plot checkboxes and colors across scans while accumulating rolling signal history (up to 15 minutes / 900 samples) and flagging stale APs after missed scans.
- `ReplayBackend` loads `linssid-ng-session` v1 JSON files (with optional deterministic OUI-preserving BSSID anonymization), allowing developers and CI to test crowded tri-band Wi-Fi 6E/7 environments without specialized hardware.
