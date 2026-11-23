# LifeLine: Expiry-Aware Blood Allocation Engine

A terminal-based C++17 application that decides **which blood unit goes to which request**, instead of simply tracking stock. It is built as an Object-Oriented Programming project.

**Problem:** Blood banks lose units to expiry and fridge failures while a nearby hospital is short of the same type. Most student blood-bank systems only store records and send alerts. They do not make the allocation decision.

**Idea:** LifeLine scores every compatible unit using expiry, exact-match, distance and live rarity, issues the best ones, and prints the reason for each choice.

---

## Features

| Feature | What it does |
|---|---|
| Dynamic rarity | A group's rarity is recalculated from live stock and recent usage, not read from a fixed table |
| Cold-chain quarantine | A fridge temperature breach automatically blocks the affected units from allocation |
| Emergency priority with aging | Critical requests go first, and routine requests gain priority the longer they wait |
| Transfer advisor | Suggests moving units that will probably expire unused to a nearby bank that is running low |
| Explainable output | Every issued unit prints its score breakdown (E, M, P, R) |
| Component-aware logic | Red cells, platelets, apheresis platelets and plasma have different shelf lives, temperatures and compatibility rules |
| Benchmark and ablation | Compares FIFO with LifeLine over many seeded simulations, and switches each scoring factor off in turn |
| Persistent and dynamic | Every change is saved to CSV files, and edited files can be reloaded without restarting |
| Built-in demo data | The first run creates banks, hospitals, donors, stock and pending requests |

---

## Requirements

- A C++17 compiler (g++ from MinGW-w64 on Windows, or g++/clang on Linux and macOS)
- VS Code (optional) or any terminal

Check your compiler with:

```
g++ --version
```

---

## Project structure

```
LifeLine/
├── main.cpp
├── README.md
├── include/
│   ├── Common.h       enums, config, SimClock, helpers
│   ├── Exceptions.h   custom exception hierarchy
│   ├── Templates.h    PriorityQueue<T,Compare>, MovingWindow<T,N>, maxOf()
│   ├── Logger.h       audit logger, Loggable mixin
│   ├── BloodUnit.h    BloodUnit, RBC, Platelets, ApheresisPLT, Plasma
│   ├── Bank.h         Bank, LoggedBank
│   ├── People.h       Hospital, Donor
│   ├── Request.h      Request
│   ├── Policy.h       ScoringPolicy, LifeLinePolicy, FifoPolicy
│   ├── Monitor.h      SensorFeed, Forecaster, TransferAdvisor
│   ├── Allocator.h    Allocator
│   ├── Storage.h      CSV records, file I/O, config load/save
│   ├── System.h       service layer that connects everything
│   ├── Benchmark.h    FIFO vs LifeLine and ablation
│   └── UI.h           terminal menus
├── config/            lifeline.cfg (auto-created)
├── data/              CSV files (auto-created)
└── out/               audit.log (auto-created)
```

The project is header-only, so only `main.cpp` is compiled.

---

## Build and run

Run these from inside the project folder, because the program uses relative paths.

```
g++ -std=c++17 -Wall -o lifeline main.cpp
```

Linux or macOS:

```
./lifeline
```

Windows PowerShell:

```
.\lifeline.exe
```

On the first run, demo data is created in `data/`. Close the program before recompiling, because Windows will not overwrite a running `.exe`.

---

## How it works

1. **Register** donors, hospitals and blood banks.
2. **Donate or add stock.** A whole-blood donation creates Red Cells and Plasma. An apheresis donation creates Platelets. Donors have a cooldown between donations.
3. **Hospitals raise requests** with a blood group, component, quantity and urgency (Routine, Urgent or Critical). Requests wait in a priority queue.
4. **The allocator** finds compatible units in all banks, scores each unit, issues the best ones and prints the score breakdown.
5. **Advance the simulated day.** Expired units are removed, fridge sensors are checked, shortage alerts are raised and transfers are suggested.
6. **Everything is saved** after each action.

### Scoring formula

For each compatible unit `u` serving request `r`:

```
Score(u) = wE*E(u) + wM*M(u) + wD*P(u) - wR*R(g)

E    = 1 - daysLeft / shelfLife          (closer to expiry -> closer to 1)
M    = 1 if the unit's group exactly matches the request, else 0
P    = 1 - distance / maxDistance        (closer bank -> closer to 1)
R(g) = 1 / (1 + cover_g)                 (rarer group -> larger penalty)
cover_g = network stock of g / average daily use of g (7-day moving window)
```

Default weights: `wE=0.35, wM=0.25, wD=0.15, wR=0.25`.

For **Critical** requests the distance weight is doubled and the rarity weight is multiplied by 0.2, so nobody is refused a unit just to conserve a rare type.

### Request priority

```
priority = base(urgency) + 0.5 * waitingDays
base: Routine = 1, Urgent = 5, Critical = 20
```

### Compatibility rules

| Component | Shelf life | Storage | Rule |
|---|---|---|---|
| RBC | about 42 days | 2 to 6 C | standard ABO and Rh rule |
| Platelets | about 5 days | 20 to 24 C | same ABO preferred, with a fallback |
| Apheresis platelets | platelet shelf life + 2 days | 20 to 24 C | same as platelets |
| Plasma | about 365 days | -80 to -18 C | reversed ABO rule (AB plasma is universal) |

These are general blood-banking figures. Confirm them against NBTC or WHO guidelines before relying on them.

---

## Menus

```
1 Registration        donor, hospital, blood bank, list everyone
2 Stock & donations   donate, add stock, bank inventory, stock heat-map, expiring soon
3 Blood requests      raise request, pending requests, process pending now
4 Simulation          advance 1 day, advance N days, set fridge temperature, resolve quarantine
5 Analytics           shortage alerts, transfer advisor, statistics, audit log
6 Benchmark           FIFO vs LifeLine, ablation
7 Data & settings     reload from files, reset demo data, show/reload config, switch policy
0 Exit
```

### Example allocation output

```
Request #2 O- RBC x2 CRITICAL (raised day 0) for Beta Hospital, priority 20.0
    ISSUED unit #49 O- RBC from North Bank (2.2 km, 17 d left) | E=0.60 M=1 P=0.93 R=0.17 => 0.xxx
```

(Your exact numbers will differ.)

---

## Configuration

`config/lifeline.cfg` is created on the first run. Edit it, save it, then use **menu 7 > Reload config file** to apply the changes without restarting.

| Key | Meaning |
|---|---|
| `wE`, `wM`, `wD`, `wR` | scoring weights |
| `maxDistanceKm` | distance at which the closeness score reaches 0 |
| `agingPerDay` | priority gained per waiting day |
| `baseRoutine`, `baseUrgent`, `baseCritical` | base priorities |
| `emergencyDistMult`, `emergencyRarityMult` | weight changes for critical requests |
| `shelfRBC`, `shelfPLT`, `shelfPLASMA`, `shelfApheresisExtra` | shelf lives in days |
| `rbcMin`, `rbcMax`, `pltMin`, `pltMax`, `plasmaMin`, `plasmaMax` | safe fridge temperatures (C) |
| `lowCoverDays`, `critCoverDays` | shortage alert thresholds |
| `donorCooldownDays` | days between donations |
| `transferKmPerDay` | assumed transfer speed, used to check a unit survives the trip |
| `seed`, `benchmarkRuns`, `benchmarkDays` | benchmark settings |

---

## Data files

All files are plain CSV and can be edited by hand. Use **menu 7 > Reload from files** afterwards. Lines starting with `#` are comments.

| File | Columns |
|---|---|
| `data/banks.csv` | `id,name,x_km,y_km` |
| `data/hospitals.csv` | `id,name,x_km,y_km` |
| `data/donors.csv` | `id,name,group,last_donation_day` |
| `data/inventory.csv` | `unit_id,bank_id,group,type,collected_day,status` |
| `data/requests.csv` | `id,hospital_id,group,component,units,urgency,created_day` |
| `data/state.txt` | the current simulated day |

- `type` is one of `RBC`, `PLT`, `APH`, `PLA`.
- `x_km` and `y_km` are positions on a flat map in kilometres. Distance is the straight-line distance between two points. Pick any place as (0, 0) and estimate the others, for example with a maps app.
- Names must not contain commas.
- To start over, use **menu 7 > Reset to demo data**, or delete the `data/` folder.

---

## Benchmark

**Menu 6** replays the same seeded list of donations, requests and fridge breaches under each policy:

- **FIFO baseline:** oldest unit first, nearest bank only, no transfers.
- **LifeLine:** the scoring policy above, with all banks and automatic transfers.

Reported metrics: wastage %, overall fulfilment %, emergency fulfilment %, average emergency distance, and rare-group stockout days. Results are the mean and standard deviation over `benchmarkRuns` seeds (default 30).

The **ablation** option switches off each factor (E, M, P, R) in turn to show how much each one contributes.

---

## OOP concepts used

| Unit | Concepts and where they appear |
|---|---|
| I | static ID counters, `this` chaining in `Request` setters, inline const getters, friend `Logger`, constructors and destructors |
| II | overloaded `<<`, `>>`, `<`, `==`, `+=`, prefix and postfix `++` on `SimClock`, overloaded `findCompatible`, `new`/`delete` with a deleted copy constructor in `Bank` |
| III | multilevel (`ApheresisPLT`), multiple (`LoggedBank`) and hierarchical inheritance, protected members, virtual destructor, pure virtual functions, runtime polymorphism through `ScoringPolicy` |
| IV | class templates `PriorityQueue` and `MovingWindow`, overloaded function templates, namespace `lifeline`, `static_cast`, `dynamic_cast`, STL `vector`, `map`, `list`, `string` |
| V | file I/O with `ifstream`/`ofstream`, `setw`/`setprecision` formatting, custom exception hierarchy, rethrow in the service layer |

---

## Assumptions and limitations

- Blood-group shares, daily demand rates and benchmark event rates are assumptions, and should be replaced with sourced figures or justified in the report.
- Demo bank and hospital coordinates are made up.
- Demand is assumed to be split evenly across banks when the advisor judges whether a unit will be used in time.
- Transfers are applied instantly in the simulation. The advisor only checks that the unit would still have shelf life left after the trip.
- Learned usage history is not saved. After a reload it restarts from the demo defaults.
- A donor recall module is not included. It is a possible extension.

---

## Possible extensions

- Donor recall engine that ranks eligible donors by cooldown, distance and past response
- Per-bank demand forecasting instead of an even split
- Real map distances
- Splitting the header-only code into `.h` and `.cpp` files

---

## Author

[Your name] | [Register number] | [Department, College] | [Guide name]
