# Grenada Bus Platform — Interactive Console Edition

A full-screen, keyboard-driven console application that models a small
Grenada bus network. It demonstrates three classic data structures in a
single program:

1. **Graph** — each bus route is an ordered list of stops joined by
   weighted edges (travel times).
2. **Hash Table** — stop names are stored and looked up by name.
3. **Queue** — each terminal keeps a first-in, first-out line of buses.

The program is plain **C++98** with no external libraries. On Windows the
console API is used only for colour, window sizing and key reading; on
other platforms ANSI codes and `termios` provide the same behaviour.

---

## Contents

- [Features](#features)
- [Controls](#controls)
- [Data structures and algorithms](#data-structures-and-algorithms)
- [Bus types](#bus-types)
- [Demo data](#demo-data)
- [Build and run](#build-and-run)
- [Project files](#project-files)
- [Design notes and bug fixes](#design-notes-and-bug-fixes)
- [Performance discussion](#performance-discussion)
- [Sorting comparison](#sorting-comparison)
- [Compatibility](#compatibility)

---

## Features

| Screen | What it does |
|---|---|
| **Main menu** | Live counts of routes, stops, terminals and waiting buses, plus arrow-key navigation. |
| **Route map** | Lists every route and draws the selected one as a station-style diagram with per-stop travel time, cumulative time, and the route's bus type. |
| **Find a Route** | Live search over route ids, stop names and bus types. Shows a detail card: route, bus type + seats, description, stop path and timing. |
| **Find a Stop** | Live search over the stop hash table. Shows the bucket, letter sum, chain length and number of comparisons for the selected stop. |
| **Terminal Queues** | Lists the four terminals with the routes they serve and a bar for each queue size. |
| **Terminal queue** | Visual FIFO queue of bus chips, coloured by bus type. Press `A` to send a bus in, `D` to depart the front, `P` to peek, `S` to simulate three arrivals. Arrivals/departures flash yellow/red. |
| **Statistics** | Queue-length bars and every hash bucket (with chaining) side by side. |

The whole interface is aligned to the console width (capped at 96
columns), uses double-line box characters when the code page supports
them, and falls back to plain ASCII borders otherwise.

---

## Controls

**Everywhere**

| Key | Action |
|---|---|
| `↑` / `↓` | Move the selection |
| `Enter` | Select / open |
| `Esc` | Go back |
| `Q` or `0` | Quit from the main menu |

**Main menu:** `1`–`5` jump straight to a screen, `0` exits.

**Find a Route / Find a Stop:** start typing to filter, `Backspace` deletes
a character, `↑`/`↓` picks a match.

**Route map:** `↑`/`↓` or `←`/`→` change route, `1`–`3` jump.

**Terminal picker:** `↑`/`↓`, `Enter` to open, `1`–`4` to jump.

**Terminal queue:**

| Key | Action |
|---|---|
| `A` | A bus arrives (choose its route) |
| `D` | The front bus departs |
| `P` | Peek at the next bus |
| `S` | Simulate three arrivals |
| `Esc` | Back to the terminal list |

---

## Data structures and algorithms

### 1. Graph — routes as ordered stop lists

Each `Route` holds an id, a `vector<string>` of stops in driving order, a
`vector<int>` of travel times between neighbouring stops, and the index of
the bus type that works it. With `N` stops there are `N-1` times.

| Operation | Function | Complexity |
|---|---|---|
| Add a route | `Graph::addRoute` | O(1) amortised |
| Find a route by id | `Graph::indexOf` | O(R) |
| Total travel time | `Graph::totalTime` | O(S) |
| Locate a stop on a route | `Graph::findStop` | O(S) |
| Routes serving a stop | `Graph::routesServing` | O(R × S) |

`R` = number of routes, `S` = stops per route.

### 2. Hash Table — stop name → routes

The table is fixed at **10 buckets**. The bucket is
`sum(ASCII of lowercased letters) % 10`, and collisions are handled with
**separate chaining** (each bucket is a `vector<Stop>`).

| Operation | Function | Complexity |
|---|---|---|
| Hash a name | `HashTable::hash` | O(L) |
| Insert a stop | `HashTable::add` | O(1) average |
| Look up a stop | `HashTable::find` | O(1) average, O(n) worst |
| List all names, sorted | `HashTable::names` | O(n log n) |

`L` = string length. `find` can report the number of comparisons, which the
stop card displays.

### 3. Queue — FIFO buses at a terminal

Buses join at the **back** and leave from the **front**.

| Operation | Function | Complexity |
|---|---|---|
| Join the back | `Queue::enqueue` | O(1) |
| Leave the front | `Queue::dequeue` | O(1) amortised (O(n) shift) |
| Look at the front | `Queue::peek` | O(1) |
| Read by position | `Queue::at` | O(1) |

### 4. Live search

- `filterStops` — case-insensitive substring match over the cached sorted
  stop names: **O(N × L)** per keystroke.
- `filterRoutes` — matches the query against each route id, its stop names
  and its bus-type name: **O(R × S × L)** per keystroke.
- A **sliding window** keeps the highlighted match visible in the fixed
  six-row list: **O(1)**.

---

## Bus types

Every route is worked by one kind of bus; a bus created on that route
inherits its type, so it stays consistent through arrival, queue, peek and
departure.

| Bus type | Seats | Colour | Assigned to | Description |
|---|---|---|---|---|
| Reggae Bus | 20 | Magenta | R1 | Colourful island minibus — loud, fast and frequent |
| Coaster | 30 | Cyan | R2 | Air-conditioned coach for the longer coastal runs |
| City Bus | 45 | White | R3 | Large, steady bus for the busy town-to-town route |

Queue chips show the bus id, route and type name, coloured by type. The
front bus keeps a green frame.

---

## Demo data

**Stops (10):** St. George's Terminal, Melville Street, Grand Anse, Portici,
Arnos Vale, Tempe, Grenville Terminal, Sauteurs Terminal, Victoria
Terminal, Lowlands.

| Route | Stops (in order) | Times (min) | Total | Bus type |
|---|---|---|---|---|
| **R1** | St. George's → Melville Street → Portici → Arnos Vale → Tempe → Grenville Terminal | 5, 12, 8, 10, 25 | 60 | Reggae Bus |
| **R2** | St. George's → Melville Street → Grand Anse → Lowlands → Sauteurs Terminal | 5, 15, 6, 50 | 76 | Coaster |
| **R3** | St. George's → Portici → Victoria Terminal → Tempe → Grenville Terminal | 14, 40, 30, 25 | 109 | City Bus |

**Terminals (4):** St. George's Terminal, Grenville Terminal, Sauteurs
Terminal, Victoria Terminal. Each starts with an empty queue.

---

## Build and run

### Dev-C++

1. Open `CIT234_Grenada Busroutes.cpp`.
2. Press **F11** (Compile & Run).

### Command line (TDM-GCC / MinGW)

From the `main files` folder:

```bat
g++ -std=c++98 -Wall -Wextra -o "CIT234_Grenada Busroutes.exe" "CIT234_Grenada Busroutes.cpp"
"CIT234_Grenada Busroutes.exe"
```

The prebuilt `CIT234_Grenada Busroutes.exe` is included, so you can also
just double-click it.

The program expects a console window of roughly **100 × 38** characters;
it tries to resize the window on start-up and centres the UI in whatever
width is available.

---

## Project files

| File | Purpose |
|---|---|
| `main files/CIT234_Grenada Busroutes.cpp` | Main deliverable — this interactive edition |
| `main files/CIT234_Grenada Busroutes.exe` | Prebuilt executable |
| `CIT234_Interactive.exe` | Earlier build of the same program (project root) |
| `CIT234_Simple.cpp` | Original simple console version (kept for reference) |
| `CIT234FINAL.cpp`, `grenada_bus_platform.cpp` | Earlier richer variants |

> Note: `CIT234_Interactive.cpp` was the original name of this source; it is
> now shipped as `CIT234_Grenada Busroutes.cpp`.

---

## Design notes and bug fixes

- **Original compile error fixed:** the simple version called
  `addRoute("R1", r1, 6)` without the travel-time array. This edition passes
  the `t1`, `t2` and `t3` arrays so every route has the correct `N-1`
  weights.
- **Correct route assignment:** arriving buses are no longer hard-coded to
  `R1`; the arrival prompt only offers routes that actually serve the
  terminal.
- **Safe queue access:** `peek` and `dequeue` check for an empty queue and
  return `false` instead of reading invalid memory.
- **Case-insensitive search, safe stop insert:** the hash table rejects
  duplicates and compares lowercased names.
- **Data first, UI second:** `main()` calls `buildDemo()` before `ui::begin()`
  so the data structures are ready before the first screen is drawn.

---

## Performance discussion

At the current size (10 stops, 3 routes, 4 terminals, 10 buckets) every
operation completes in microseconds, so cost is judged by **growth**, not
wall-clock time.

**Most expensive operation:** the nested graph scan behind
`Graph::routesServing()` — **O(R × S)** — and the route search
`filterRoutes` — **O(R × S × L)** — because they touch every stop of every
route and run on every redraw/keystroke. Two secondary costs are
`Queue::dequeue` shifting the backing vector (**O(n)** per departure) and
the hash table's fixed 10 buckets, which lets lookups degrade as it fills.

**If the data grew 10×** (≈30 routes, 100 stops):

| Operation | Growth |
|---|---|
| Hash lookup | Load factor 1 → 10, so ~5–10 probes instead of 1–2; **loses O(1)** unless the table is resized |
| `routesServing` | ~100× if both routes and stops grow |
| `filterRoutes` per keystroke | ~100× |
| `dequeue` | ~10× per departure |
| `filterStops` | ~10× |
| Startup sort | ~20× (n log n) |

To keep performance flat: **resize/rehash** the table past ~0.75 load
factor, and cache a **stop → routes** index so `routesServing` becomes
O(1)/O(k) instead of O(R × S).

**Would another structure be faster?**

- **Stop lookup:** the hash table beats a linear array (O(n)) and a sorted
  array (O(log n) search, O(n) insert). A balanced BST (`std::map`) gives
  O(log n) worst case with ordered output but more memory. For tiny `N`,
  a plain array is fastest in practice; the hash table wins as `N` grows.
- **Graph:** the adjacency-list style suits a sparse network; an adjacency
  matrix wastes O(V²) memory. Caching stop → routes removes the repeated
  nested scan.
- **Queue:** `std::deque` or a linked list gives O(1) at both ends; the
  current `vector::erase(begin())` shifts every remaining bus. `std::deque`
  is the practical choice (linked lists add pointer overhead and worse
  cache behaviour).

---

## Sorting comparison

The program sorts the stop names once at start-up so search results appear
alphabetically. It uses **`std::sort`**, which is typically **introsort**
(quicksort with a heapsort fallback), giving **O(n log n)** average and
worst case.

Two hand-written alternatives that could do the same job:

| Algorithm | Best | Average | Worst | Space | Stable? |
|---|---|---|---|---|---|
| Bubble Sort | O(n)* | O(n²) | O(n²) | O(1) | Yes |
| Insertion Sort | O(n) | O(n²) | O(n²) | O(1) | Yes |
| `std::sort` (introsort) | O(n log n) | O(n log n) | O(n log n) | O(log n) | No |

\* with an early-exit flag when the data is already sorted.

**Bubble sort** makes repeated full passes and many swaps. **Insertion
sort** writes less and is O(n) on nearly-sorted data, making it the better
of the two for small inputs. The program uses `std::sort` because it is
already available, optimised, has a good worst case, and keeps the code
short; between the two simple algorithms, insertion sort would be the
choice if one had to be written by hand. At 10× data, `std::sort` grows
about 20× while bubble sort grows about 100×.

---

## Compatibility

- **Language:** C++98 (compiles with Dev-C++ / TDM-GCC 4.9.2 and newer).
- **Windows:** uses `windows.h` / `conio.h` for colour, cursor, window size
  and `_getch()`.
- **Other platforms:** ANSI colour codes and `termios` raw input are used
  instead, so the same source can be built with a normal `g++`.
- **No external libraries** are required.
- The source is **ASCII-only**; box-drawing characters are emitted as
  single-byte codes only when the console code page supports them.

