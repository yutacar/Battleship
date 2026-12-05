# LoRa Region Select (Japan / US / Europe) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Let the user pick the LoRa region (Japan / United States / Europe); the app enforces that region's frequency, power, pause and EU duty-cycle rules, and never transmits while no region is chosen.

**Architecture:** A data table (`net/lora/region.*`) holds per-region radio profile + rules + beacon timing. `Japan920Policy` becomes the region-generic `TxPolicy`, which adds an optional rolling 1-hour airtime budget backed by a process-lifetime `AirtimeLedger`. The radio driver, UDP simulator, fake test bus and `LoRaLink` take a `LoRaRegion`; the UI adds a region page (first LoRa use + Settings) and shows region/frequency in the LoRa lobby/join screens.

**Tech Stack:** C++17, LVGL 9, GoogleTest (`battleship_core_tests`), CMake. Desktop build `build/darwin-arm64`; device build in docker `battleship-cp0-build`.

**Spec:** `docs/superpowers/specs/2026-12-05-lora-region-select-design.md` (Japanese; authoritative).

## Global Constraints

- Region table (exact values). All regions: SF7, CR 4/5 (denominator 5), preamble 8, sync word 0x12, BW 125 kHz, airtime per emission <= 400 ms, carrier sense >= 5 ms at -90 dBm, pause after emission 50 ms + `kEmissionPauseSafetyMarginMs` (5 ms).

  | | Japan | UnitedStates | Europe |
  |---|---|---|---|
  | frequency_hz | 921'800'000 | 915'000'000 | 869'525'000 |
  | transmit_power_dbm (int8) | 13 | -5 | 13 |
  | max power for region (dBm) | 13 | -5 | 13 |
  | allowed center range (Hz) | 920'600'000..922'200'000 | 902'062'500..927'937'500 | 869'462'500..869'587'500 |
  | duty budget | none | none | 100 ‰ (10 %) over 3'600'000 ms |
  | beacon_interval_ms | 2000 | 2000 | 5000 |
  | peer_expiry_ms | 8000 | 8000 | 20000 |

- Japan behaviour must be byte-for-byte unchanged (same profile, same pause, same beacon timing). Existing Japan tests must keep passing with only type renames.
- Absolute power ceiling 13 dBm for every region (`kMaxTxPowerDbm` stays).
- Nothing transmits when no region is selected; a profile failing `profile_allowed()` makes the policy permanently invalid (all `Invalid`).
- Settings key `lora_region=jp|us|eu`; any other value = unset. Migration: no `lora_region` key + `antenna_confirmed=1` => Japan.
- No region auto-detection (language/timezone/GPS).
- China and other regions unsupported; the region page says so in all 3 languages.
- **Hardware rule for whoever runs this plan:** on the physical CardputerZero units (in Japan), only the Japan region may transmit. Never start host/join on hardware with US or EU selected. Showing the region page on hardware is fine (it does not power the Cap). Never above 13 dBm.
- Do not merge to main, push, or `czdev publish` without the user's explicit instruction. Work on branch `feature/lora-region`.
- Commit trailer: `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`.
- Desktop verify command: `cmake --build build/darwin-arm64 && ctest --test-dir build/darwin-arm64 -C Debug` (229 tests pass today).

## Review Focus

1. EU budget exhausted mid-match: link must not transmit, must not go `Failed` because of a deferral (only the session timeout ends it), and the UI must show the duty-limit error rather than the generic one — tested in Task 3 and Task 6.
2. Settings file hand-edited to an out-of-table value (e.g. `lora_region=cn`) or a future build writing an unknown region: must load as unset and force the region page, never fall back silently to a region — Task 4.
3. Upgrading user (1.1.0 settings: `transport=lora`, `antenna_confirmed=1`, no region): goes straight to Host/Join as Japan with no extra page — Task 4 + Task 5.
4. Two desktop simulators in different regions must not see each other's beacons — Task 3.
5. US negative power must reach the SX1262 as two's complement (`-5` -> `0xFB`), never clamped via unsigned `std::min` to 13 — Task 3.

---

### Task 1: Region table

**Files:**
- Create: `src/net/lora/region.h`, `src/net/lora/region.cpp`
- Modify: `CMakeLists.txt` (add `region.cpp` to `BATTLESHIP_NET_SOURCES`), `tests/CMakeLists.txt` (add `test_lora_region.cpp`)
- Test: `tests/test_lora_region.cpp`

**Interfaces:**
- Produces (namespace `battleship::net::lora`):
  - `enum class LoRaRegion { Japan, UnitedStates, Europe };`
  - `struct RadioProfile { std::uint32_t frequency_hz; std::uint32_t bandwidth_hz{125'000}; std::uint8_t spreading_factor{7}; std::uint8_t coding_rate_denominator{5}; std::int8_t transmit_power_dbm; std::uint16_t preamble_symbols{8}; std::uint8_t sync_word{0x12}; };`
  - `struct RegionRules { std::uint32_t min_center_hz; std::uint32_t max_center_hz; std::int8_t max_power_dbm; std::uint64_t pause_after_emission_ms{50}; std::uint32_t duty_permille{0}; std::uint64_t duty_window_ms{0}; };` (`duty_permille == 0` = no budget)
  - `struct RegionConfig { LoRaRegion region; RadioProfile profile; RegionRules rules; std::uint32_t beacon_interval_ms; std::uint32_t peer_expiry_ms; };`
  - `const RegionConfig& region_config(LoRaRegion region) noexcept;`
  - `bool profile_allowed(const RadioProfile& p, const RegionRules& r) noexcept;` — BW == 125000, SF 7..12, CR 5..8, preamble >= 8, sync 0x12, power <= min(r.max_power_dbm, 13) and >= -9, frequency within [min_center_hz, max_center_hz].

- [ ] **Step 1: Write failing tests** in `tests/test_lora_region.cpp`:
  - `LoRaRegion.TableValuesMatchSpec` — every cell of the Global Constraints table for all 3 regions.
  - `LoRaRegion.AllRegionsPassOwnRules` — `profile_allowed(c.profile, c.rules)` true for each.
  - `LoRaRegion.RejectsOutOfBandFrequency` — Japan 923'000'000, US 901'000'000, EU 868'100'000 each false.
  - `LoRaRegion.RejectsExcessPower` — US -4 false; every region 14 false; -10 false.
  - `LoRaRegion.RejectsNon125kBandwidthAndBadSyncWord` — BW 500'000 false; sync 0x34 false.
- [ ] **Step 2:** Run `cmake --build build/darwin-arm64 && ctest --test-dir build/darwin-arm64 -C Debug -R LoRaRegion` — expect build failure / FAIL.
- [ ] **Step 3:** Implement `region.h/.cpp` (static `const RegionConfig` table, one per enum value).
- [ ] **Step 4:** Re-run; expect PASS, plus the full suite still green.
- [ ] **Step 5:** Commit `feat(lora): region table for Japan, US and Europe`.

### Task 2: TxPolicy with optional duty budget (replaces Japan920Policy)

**Files:**
- Rename: `src/net/lora/japan920_policy.{h,cpp}` -> `src/net/lora/tx_policy.{h,cpp}` (`git mv`)
- Modify every user: `src/net/lora/lora_link.{h,cpp}`, `src/net/lora/sx1262_radio.{h,cpp}`, `src/net/lora/udp_sim_radio.{h,cpp}`, `tools/lora_probe.cpp`, `tests/support/fake_radio_bus.{h,cpp}`, `src/viewmodel/base_viewmodel.cpp`, `tests/test_lora_policy.cpp`, `tests/test_lora_link.cpp`, `tests/test_lora_transport.cpp`, `CMakeLists.txt`
- Test: `tests/test_lora_policy.cpp`

**Interfaces:**
- Consumes: Task 1 `RegionConfig`, `region_config`, `profile_allowed`, `RadioProfile`.
- Produces:
  - `class AirtimeLedger { public: void add(RadioTick start_ms, RadioTick airtime_ms); RadioTick used_ms(RadioTick now_ms, RadioTick window_ms) const; RadioTick earliest_fit_ms(RadioTick now_ms, RadioTick window_ms, RadioTick budget_ms, RadioTick airtime_ms) const; };` — entries older than the window are ignored/pruned; `earliest_fit_ms` returns the first time >= now at which `used + airtime <= budget` (now itself if it already fits).
  - `struct TxDecision { TxDecisionStatus status; RadioTick not_before_ms; bool duty_limited{false}; };`
  - `class TxPolicy { public: explicit TxPolicy(const RegionConfig& cfg = region_config(LoRaRegion::Japan), std::shared_ptr<AirtimeLedger> ledger = nullptr) noexcept; TxDecision evaluate(RadioTick now_ms, std::size_t bytes) noexcept; void record(RadioTick now_ms, std::size_t bytes) noexcept; RadioTick airtime_ms(std::size_t bytes) const noexcept; bool valid() const noexcept; };`
  - Budget = `duty_window_ms * duty_permille / 1000` (EU: 360'000 ms). With a budget and no ledger supplied, the policy creates its own private ledger.
  - `kEmissionPauseSafetyMarginMs` keeps its name and value (5).
  - `Japan920Profile`, `Japan920PolicyConfig`, `Japan920Policy` no longer exist. `Sx1262Config::profile` becomes `RadioProfile` and gains `RegionRules rules` (default: Japan's), and `Sx1262Config::valid()` uses `profile_allowed(profile, rules)` — signed power handling in the driver is Task 3; in this task only keep it compiling (`static_cast<std::uint8_t>` of a non-negative Japan value is fine for now).

- [ ] **Step 1:** Port existing `test_lora_policy.cpp` cases to `TxPolicy{}` (Japan default) — they must pass unchanged in meaning. Add failing tests:
  - `TxPolicy.EuDefersWhenHourlyBudgetSpent` — EU policy; record emissions (each respecting the pause) until the next would exceed 360'000 ms airtime within the hour; `evaluate` returns `Deferred`, `duty_limited == true`, `not_before_ms == ` (start of the oldest emission + 3'600'000) when that one expiring frees enough.
  - `TxPolicy.EuAllowsAgainAfterWindow` — evaluate at that `not_before_ms` returns `Allowed`.
  - `TxPolicy.PauseDeferralIsNotDutyLimited` — Japan and EU: deferral inside the 55 ms pause has `duty_limited == false`.
  - `TxPolicy.SharedLedgerCountsAcrossPolicies` — two EU policies sharing one ledger; airtime recorded by the first reduces what the second may send.
  - `TxPolicy.JapanAndUsIgnoreBudget` — >1 h worth of back-to-back emissions never `duty_limited`.
  - `TxPolicy.InvalidProfileRejectsEverything` — a `RegionConfig` copy with frequency 868'100'000 under US rules: `valid()` false, `evaluate` `Invalid`.
  - `AirtimeLedger.EarliestFitAndPruning` — direct unit test of `used_ms` / `earliest_fit_ms` with 3 entries.
- [ ] **Step 2:** Run `ctest ... -R "TxPolicy|AirtimeLedger|LoRa"` — new tests FAIL (compile error acceptable).
- [ ] **Step 3:** `git mv` the files, implement `TxPolicy`/`AirtimeLedger` (airtime math unchanged, now reading `RadioProfile`), replace every `Japan920Policy{}` with `TxPolicy{}` and `Japan920Profile` with `RadioProfile` / `region_config(LoRaRegion::Japan).profile`. `lora_probe` stays Japan-only (comment: hardware in Japan).
- [ ] **Step 4:** Full suite green (229 + new).
- [ ] **Step 5:** Commit `refactor(lora): region-generic TxPolicy with optional duty budget`.

### Task 3: Region plumbing through link, driver, simulator and fake bus

**Files:**
- Modify: `src/net/lora/lora_link.{h,cpp}`, `src/net/lora/sx1262_math.h`, `src/net/lora/sx1262_radio.{h,cpp}`, `src/net/lora/udp_sim_radio.{h,cpp}`, `src/net/lora/radio_factory.{h,cpp}`, `tests/support/fake_radio_bus.{h,cpp}`
- Test: `tests/test_lora_link.cpp`, `tests/test_lora_sx1262_math.cpp`, `tests/test_lora_transport.cpp`

**Interfaces:**
- Consumes: Task 1 table, Task 2 `TxPolicy`, `TxDecision::duty_limited`.
- Produces:
  - `LinkTiming link_timing_for(LoRaRegion region);` (in `lora_link.h`) — default `LinkTiming` with `beacon_interval_ms` / `peer_expiry_ms` from `region_config`.
  - `std::uint64_t LoRaLink::duty_wait_ms(std::uint64_t now_ms) const;` — >0 while the head of the TX queue is held back by a `duty_limited` deferral (value = `not_before_ms - now_ms`), else 0. A duty deferral never changes link state.
  - `constexpr std::uint8_t sx1262_tx_power_byte(std::int8_t dbm);` in `sx1262_math.h` — clamps to [-9, 13] and returns the two's-complement byte. Driver uses it for SetTxParams.
  - `UdpSimRadio(LoRaRegion region = LoRaRegion::Japan, double loss_rate = 0.0, std::uint16_t port = 35360);` — datagram header = 4-byte instance id + 4-byte `frequency_hz` (little endian); received datagrams with a different frequency are dropped; airtime from the region's profile.
  - `FakeBusConfig::region` (default `LoRaRegion::Japan`), used for the bus airtime policy.
  - `RadioHandle open_radio(RadioBackend backend, LoRaRegion region);` — passes `region_config(region).profile/rules` into `Sx1262Config`, region into `UdpSimRadio`.

- [ ] **Step 1: Failing tests:**
  - `Sx1262Math.TxPowerByte` — `sx1262_tx_power_byte(-5) == 0xFB`, `(13) == 13`, `(20) == 13`, `(-12) == 0xF7` (clamped to -9).
  - `LoRaLink.EuBeaconsEveryFiveSeconds` — host on a `FakeRadioBus{.region=Europe}` with `link_timing_for(Europe)`: consecutive beacon starts in `tx_log()` are 5000 ms apart (± the jitter the existing beacon test tolerates).
  - `LoRaLink.DutyLimitHoldsTxWithoutFailing` — EU link whose shared ledger is pre-filled to the budget: after `send_data`, polling for 30 s produces no new transmission, `duty_wait_ms() > 0`, state stays `Connected`.
  - `LoRaLink.JapanTimingUnchanged` — `link_timing_for(Japan)` equals `LinkTiming{}` field by field.
  - `LoraUdpSim.DifferentRegionsDoNotHearEachOther` in `tests/test_lora_transport.cpp` — Japan and Europe instances on a fresh port (e.g. 35363): a transmission from one is never received by the other within 500 ms; two Japan instances still do. Follow the existing `LoraUdpSim.*` pattern there (`GTEST_SKIP()` when `!ready()` or the raw probe never arrives). Update the existing `UdpSimRadio(0.0, kPort)` call sites to the new constructor.
- [ ] **Step 2:** Run the new tests — FAIL.
- [ ] **Step 3:** Implement. `LoRaLink` stores the last `TxDecision` duty info from `pump_tx`; constructor signature becomes `LoRaLink(IRadio&, TxPolicy, std::uint32_t seed, LinkTiming timing = {}, std::function<std::uint64_t()> clock_ms = {})` (only the type changed in Task 2).
- [ ] **Step 4:** Full suite green.
- [ ] **Step 5:** Commit `feat(lora): pass region through link, SX1262 driver and simulators`.

### Task 4: Persist the region setting

**Files:**
- Modify: `src/i18n/settings.{h,cpp}`
- Test: `tests/test_i18n_settings.cpp`

**Interfaces:**
- Produces (namespace `i18n`, no dependency on `net/`):
  - `enum class LoRaRegionPref { Japan, UnitedStates, Europe };`
  - `std::optional<LoRaRegionPref> lora_region_pref();`
  - `void set_lora_region_pref(std::optional<LoRaRegionPref>);` (in-memory, tests)
  - `void save_lora_region_pref(LoRaRegionPref);` (persist + apply)
  - Every `save_*()` writes `lora_region=` when set (whole-file rewrite, like the others). Migration applied at the end of `load_settings()`: unset + `antenna_confirmed` true => Japan (in memory; written by the next save).

- [ ] **Step 1: Failing tests** (fixture `I18nSettingsTest`; reset the region to `std::nullopt` in SetUp):
  - `LoraRegionUnsetWithNoFile`
  - `LoraRegionRoundTrips` — each of jp/us/eu.
  - `LoraRegionUnknownValueIsUnset` — `lora_region=cn` -> nullopt (with `antenna_confirmed=0`).
  - `LoraRegionMigratesConfirmedAntennaToJapan` — file `transport=lora\nantenna_confirmed=1\n` -> Japan.
  - `LoraRegionUnknownValueWithConfirmedAntennaStaysUnset` — `lora_region=cn` + `antenna_confirmed=1` -> nullopt (an explicit bad value is not migrated).
  - `LoraRegionSurvivesOtherSaves` — save region, then `save_language`, reload -> region kept.
- [ ] **Step 2:** Run — FAIL.
- [ ] **Step 3:** Implement.
- [ ] **Step 4:** Suite green.
- [ ] **Step 5:** Commit `feat(settings): persist LoRa region with 1.1.0 migration`.

### Task 5: Region page, first-use flow and Settings entry

**Files:**
- Create: `src/view/screens/net_region_screen.{h,cpp}`
- Modify: `src/model/base_model.h` (`NetLoraRegion = 14`), `src/app/screen_namager.cpp` (load + Esc handling), `src/viewmodel/base_viewmodel.{h,cpp}`, `src/view/screens/settings_screen.cpp`, `src/i18n/strings.h`, `src/i18n/strings_{en,ja,zh}.cpp`, `CMakeLists.txt` (screen source list)
- Test: `tests/test_i18n_catalog.cpp` (existing catalog completeness test covers new ids automatically — confirm it does)

**Interfaces:**
- Consumes: Task 4 settings API; Task 1 `region_config` (for MHz text).
- Produces (BaseViewModel):
  - `void open_lora_region_page(bool from_settings);` — remembers origin, shows `NetLoraRegion`.
  - `void choose_lora_region(i18n::LoRaRegionPref);` — saves; from Settings -> `Settings`; from the LoRa flow -> continues the flow (antenna page if unconfirmed, else persist `transport=lora` and `NetworkMenu`).
  - `void cancel_lora_region_page();` — Esc/back: from Settings -> `Settings`, from flow -> `NetTransport`; saves nothing.
  - `select_net_transport(Lora)`: region unset -> `open_lora_region_page(false)`; else existing antenna logic.
  - `static battleship::net::lora::LoRaRegion to_net_region(i18n::LoRaRegionPref);` (file-local helper is fine).
- New StrIds (EN / JA / ZH meaning per spec §5): `RegionJapan`, `RegionUnitedStates`, `RegionEurope`, `NetLoraRegionTitle` ("LoRa Region" / 「LoRa の地域」 / 「LoRa 地区」), `NetLoraRegionGuide` (choose region; frequency and power follow local radio rules; China and other regions are not supported), `SettingsLoraRegion` ("LoRa region: %s"), `SettingsLoraRegionUnset` ("Not set" / 「未設定」 / 「未设置」).

- [ ] **Step 1:** Region page: title, guide (wrapped, 12 px), three 20 px-high buttons "<region name>  <freq> MHz" (frequency formatted from `region_config().profile.frequency_hz`, e.g. `921.8`), current one `LV_STATE_CHECKED` and initially focused; Esc via ScreenManager -> `cancel_lora_region_page()`. Must not open the radio or Cap power.
- [ ] **Step 2:** Settings screen: add one button below the language list showing `SettingsLoraRegion` with the current region name or `SettingsLoraRegionUnset`; it calls `open_lora_region_page(true)`. Fit within 320×170 (shrink the language block or row padding as needed).
- [ ] **Step 3:** Flow wiring in the viewmodel + ScreenManager per Interfaces.
- [ ] **Step 4:** Build desktop, run the suite (catalog test must cover the new ids in all 3 languages). Manually on desktop (`./build/darwin-arm64/...` app, clean `XDG_CONFIG_HOME`): Menu -> Network -> LoRa shows the region page -> pick Japan -> antenna page -> Host/Join. Settings -> region button -> change -> back to Settings with new label. Esc paths per spec §5.2/§5.3. With a 1.1.0-style settings file (`transport=lora`, `antenna_confirmed=1`), LoRa goes straight to Host/Join.
- [ ] **Step 5:** Commit `feat(ui): LoRa region page, first-use flow and Settings entry`.

### Task 6: Lobby region label, duty-limit status, region-aware radio open

**Files:**
- Modify: `src/viewmodel/base_viewmodel.{h,cpp}`, `src/view/screens/net_lobby_screen.cpp`, `src/view/screens/net_join_screen.cpp`, `src/i18n/strings.h`, `src/i18n/strings_{en,ja,zh}.cpp`

**Interfaces:**
- Consumes: Task 3 `open_radio(backend, region)`, `link_timing_for`, `LoRaLink::duty_wait_ms`, Task 2 `AirtimeLedger`, Task 4/5 region pref.
- Produces:
  - `BaseViewModel` member `std::shared_ptr<battleship::net::lora::AirtimeLedger> net_lora_ledger_` created once (constructor) and passed to every `TxPolicy`.
  - `net_lora_open()`: region unset -> `net_lora_show_error(NetLoraUnavailable)` without opening anything; else `open_radio(default_radio_backend(), region)` and `LoRaLink(radio, TxPolicy(region_config(region), net_lora_ledger_), seed, link_timing_for(region), clock)`.
  - `std::string net_lora_region_label() const;` — e.g. "日本 921.8 MHz" (`NetLoraRegionLabel` = "%s %s MHz"), empty for BLE flows.
  - Duty status: in `net_poll`'s 100 ms UI pass, while `duty_wait_ms(now) > 0` on a non-connected link, set `net_status_subject_` to `NetLoraDutyLimited` with minutes = ceil(ms / 60000); restore the normal status text when it returns to 0.
  - Failure mapping: track "was duty limited within the last 20 s" (`net_lora_duty_hit_ms_`); when the session ends by timeout / link failure on a LoRa flow and that flag is set, show `NetLoraDutyDisconnected` instead of the usual connection-lost text.
- New StrIds: `NetLoraRegionLabel`, `NetLoraDutyLimited` ("Transmit limit reached (10% per hour). Can send again in about %d min." / 「送信量の上限に達しました（1時間に10%）。約%d分後に送信できます」 / ZH equivalent), `NetLoraDutyDisconnected` ("Disconnected: transmit limit reached. Please wait and try again." / 「送信量の上限に達したため接続が切れました。しばらく待ってからもう一度お試しください」 / ZH equivalent).

- [ ] **Step 1:** Implement `net_lora_open` changes and the ledger member; suite green.
- [ ] **Step 2:** Lobby + Join screens: small 12 px region label (only when `net_flow_lora_`), placed where it does not collide with the status/peer list (lobby: under the title where the BLE Wi-Fi warning sits — that warning is BLE-only so they never both show; join: title line or under it).
- [ ] **Step 3:** Duty status + disconnect message mapping. Verify on desktop by temporarily constructing the ledger pre-filled (debug env var is NOT to be shipped — do it in a scratch local change and revert, or verify via unit tests only).
- [ ] **Step 4:** Desktop: two app instances with the UDP sim, both Japan -> match works; one Japan + one Europe -> Join list stays empty. Suite green.
- [ ] **Step 5:** Commit `feat(ui): show LoRa region in lobby, duty-limit status and message`.

### Task 7: Docs, store text, version, verification

**Files:**
- Modify: `README.md`, `README.ja.md`, `app-builder.json`, `NOTES.md`, `CMakeLists.txt` (VERSION 1.2.0), cm0-package `APP_DEBIAN_REVISION` stays "1"
- Screenshots: replace/add `lora_*` images only if the region label changed what they show (existing `lora_*_04_host_lobby.png`), plus new `lora_{en,ja,zh}_region.png`

- [ ] **Step 1:** README (both): LoRa section gets the region table (frequency, power, EU 10 %/hour), "choose the region where you are, following local law; China and other regions are not supported", and the Settings path to change region.
- [ ] **Step 2:** app-builder.json: version `1.2.0-1`; description (3 languages) adds "LoRa: Japan / US / Europe (select in Settings)".
- [ ] **Step 3:** NOTES: new section "23. LoRa 地域選択" — the region table with legal basis (ARIB STD-T108 / FCC 15.249 / ERC REC 70-03 h1.6), the US -5 dBm antenna-gain assumption (≤ 3 dBi), the EU airtime estimate, the process-lifetime ledger residual risk, and "non-Japan regions are never transmitted on hardware in Japan; verified only by tests and the simulator".
- [ ] **Step 4:** Desktop screenshots (existing `APP_SCREENSHOT_NAME` mechanism) of the region page, Settings, LoRa lobby in EN/JA/ZH; check text fits.
- [ ] **Step 5:** Device build (docker command in NOTES §22.3 with `-DAPP_DEBIAN_REVISION=1`), install on both units, ask the user to run a **Japan-region** LoRa match (Cap + antenna attached before power-on) and to open the region page/Settings once. Record results in NOTES.
- [ ] **Step 6:** Commit `docs: LoRa region select (1.2.0-1)`. Stop; merge/push/publish only on the user's instruction.
