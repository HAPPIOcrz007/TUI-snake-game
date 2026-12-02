# Snake (vector-board) – flowcharts

Command line: `./snakey [--TEST] [-n <food count>|MAX]`

| flag | meaning |
|---|---|
| `--TEST` | show the slot-grid simulation window (needs `simulation.hpp`) |
| `-n <k>` | keep `k` foods on the board at all times (default `1`) |
| `-n MAX` | every non-snake cell holds a food (`food_target = INT_MAX`) |

## 1. File-to-file talk

```mermaid
flowchart LR
    subgraph build["Compile time"]
        direction LR
        SNAKEY["snakey.cpp"] -->|"#include"| SNAKE["snake.hpp"]
        SNAKE -->|"#include"| LIBS["libraries/cpp_libraries.hpp"]
        LIBS -->|"pulls in"| CURSES["libraries/third_party/curses.hpp"]
        SNAKEY -.->|"__has_include, optional"| SIM["simulation.hpp"]
        SIM -->|"#include"| SNAKE
    end

    subgraph run["Run time"]
        direction LR
        ARGS(["argv: --TEST, -n count or MAX"]) -->|"parse_food_count"| MAIN["main loop in snakey.cpp"]
        KEYS(["keyboard"]) -->|"wgetch"| MAIN
        MAIN -->|"Game(h, w, PLAYING, food_n)"| GAME["Game in snake.hpp"]
        MAIN -->|"game.tick(dir)"| GAME
        GAME -->|"getters: board, free, empty, snake, status"| MAIN
        MAIN -->|"draw_board: snake ring + every food slot"| WIN["game window"]
        GAME -.->|"const Game&, getters + Trace"| SIMD["Simulation::draw"]
        MAIN -.->|"only with --TEST"| SIMD
        SIMD --> GRID["slot grid window"]
    end
```

## 2. main() flow

```mermaid
flowchart TD
    A(["start"]) --> B["parse argv: --TEST and -n value"]
    B --> B1{"-n value valid? MAX or integer >= 1"}
    B1 -->|"no"| B2["print usage, exit 1"]
    B1 -->|"yes, or -n not given (food_n = 1)"| C{"simulation.hpp present?"}
    C -->|"no"| C1["test_mode = false, show ignored note"]
    C -->|"yes"| C2["keep test_mode"]
    C1 --> D
    C2 --> D["initscr, cbreak, noecho, colors"]
    D --> E{"terminal big enough?"}
    E -->|"no"| E1["print size error, exit 1"]
    E -->|"yes"| F["splash screen: height, width, Food: n or MAX, wait for key"]
    F --> G["create game window and Game(h, w, PLAYING, food_n)"]
    G --> G1["constructor calls reset: initial foods are spawned (section 7)"]
    G1 --> H{"test_mode?"}
    H -->|"yes"| H1["create Simulation window below board"]
    H -->|"no"| I
    H1 --> I["loop start"]
    I --> J["draw header + draw_board"]
    J --> K{"Simulation exists?"}
    K -->|"yes"| K1["sim.draw()"]
    K -->|"no"| L
    K1 --> L["deadline = now + delay"]
    L --> M["wgetch with remaining time"]
    M --> N{"key?"}
    N -->|"arrow / WASD"| N1["accept one non-reversing turn per tick"]
    N -->|"p"| N2["toggle pause, redraw"]
    N -->|"r"| N3["restart (same -n), skip tick"]
    N -->|"q"| N4["running = false"]
    N -->|"timeout"| O
    N1 --> M
    N2 --> J
    N3 --> J
    N4 --> Z
    O["game.tick(req)"] --> P{"running?"}
    P -->|"yes"| I
    P -->|"no"| Z["delwin, endwin, print score"]
    Z --> Q(["end"])
```

## 3. Board vector layout (three regions)

```mermaid
flowchart LR
    subgraph board["board vector, N = height * width slots"]
        direction LR
        R1["slots 0 .. empty-1<br/>free cells, NO food"] --- R2["slots empty .. free-1<br/>free cells WITH food<br/>count = free - empty"] --- R3["slots free .. N-1<br/>snake ring buffer<br/>head_ring / tail_ring offsets"]
    end
```

`where[cell_id]` gives the slot of any cell, so every swap below is O(1).

| event | what moves | cost |
|---|---|---|
| spawn a food | `empty` shrinks by 1 (a no-food cell joins the food region) | O(1) |
| snake eats a food | `free` shrinks by 1 (the eaten cell joins the snake region); food count drops by 1, then spawn tops it up | O(1) + ring rotate |
| normal move | nothing moves, the tail cell is swapped into a no-food slot | O(1) |
| follow own tail | nothing moves, only the ring offsets advance | O(1) |

## 4. Game::tick -> update

```mermaid
flowchart TD
    T(["tick(requested)"]) --> S{"status == PLAYING?"}
    S -->|"no"| R0(["return"])
    S -->|"yes"| FC["food_check(new_dir)"]
    FC --> DU["dir_update: ignore if opposite of dir"]
    DU --> AH["next = ahead(dir)"]
    AH --> IN{"inside board and is_food_slot(where of next)?"}
    IN -->|"yes"| UE["update(dir, FOOD_EATEN)"]
    IN -->|"no"| UM["update(dir, EMPTY_AHEAD)"]
    UE --> U
    UM --> U["update()"]
    U --> W{"next inside board?"}
    W -->|"no"| OV["status = OVER"]
    W -->|"yes"| SL["i = where[cell_id(next)]"]
    SL --> OC{"i >= free ? (cell is snake)"}
    OC -->|"yes"| TL{"not eating and i is tail slot?"}
    TL -->|"yes"| TF["follow tail: head_ring = tail_ring, tail_ring++"]
    TL -->|"no"| CL{"length >= 4?"}
    CL -->|"yes"| OV
    CL -->|"no"| IG["ignore move (unreachable in practice)"]
    OC -->|"no"| EA{"eating? (i in the food region)"}
    EA -->|"no, i < empty"| MV["move path (section 5)"]
    EA -->|"yes, empty <= i < free"| GR["eat path (section 6)"]
```

## 5. Normal move (no food)

```mermaid
flowchart LR
    A["i = slot of new head cell (free area, no food, i < empty)"] --> B["t = free + tail_ring (tail slot)"]
    B --> C["swap_slots(i, t)"]
    C --> D["tail cell now in the free area at i, as a no-food cell"]
    C --> E["new head cell now at slot t"]
    D --> F["head_ring = tail_ring"]
    E --> F
    F --> G["tail_ring = (tail_ring + 1) % length"]
    G --> H["update head_cell, tail_cell"]
    H --> I["free, empty and food count are unchanged"]
```

## 6. Eating (the margin moves ahead)

```mermaid
flowchart TD
    A["food cell slot i, empty <= i < free, free = F, length = L"] --> B{"tail_ring == 0?"}
    B -->|"no"| C["std::rotate snake region so tail is at offset 0"]
    C --> D["refresh where[] for the L slots"]
    B -->|"yes"| E
    D --> E["swap_slots(i, F-1) (both slots are inside the food region)"]
    E --> F2["free = F - 1 (margin moves toward index 0), empty unchanged, food count - 1"]
    F2 --> G["length = L + 1, head_ring = 0, tail_ring = 1"]
    G --> H["head_cell = next, tail_cell = board[free + 1]"]
    H --> SP["spawn_foods() (section 7)"]
```

## 7. spawn_foods (start, restart and after every eat)

```mermaid
flowchart TD
    A(["spawn_foods()"]) --> B{"free == 0?"}
    B -->|"yes: no space for even one food"| W["status = WIN"]
    B -->|"no"| C{"empty > 0 and food count (free - empty) < food_target?"}
    C -->|"no"| Z(["return"])
    C -->|"yes"| D["place_one_food: pick = rand() % empty"]
    D --> E["swap_slots(pick, empty - 1)"]
    E --> F["empty = empty - 1 (that cell now belongs to the food region)"]
    F --> C
```

- `-n 1` (default): after an eat the count is 0, so exactly one food is placed.
- `-n k`: the loop runs once per eat, and `k` times at start or restart.
- `-n MAX`: at start the loop runs until `empty == 0`, so every free cell holds a food; later calls place nothing.
- Placement is O(1) per food and never lands on the snake or on another food.

## 8. Simulation::draw (--TEST only)

```mermaid
flowchart TD
    A(["draw()"]) --> B["werase + box grid window"]
    B --> C["for each slot i in 0..N-1"]
    C --> D{"i < free?"}
    D -->|"yes"| E{"is_food_slot(i)? (empty <= i < free)"}
    E -->|"yes"| E1["draw *"]
    E -->|"no"| E2["draw ."]
    D -->|"no"| F{"offset == head_ring / tail_ring?"}
    F -->|"head"| F1["draw @"]
    F -->|"tail"| F2["draw T"]
    F -->|"other"| F3["draw o"]
    E1 --> G
    E2 --> G
    F1 --> G
    F2 --> G
    F3 --> G["i == free: bold + underline (margin); i in last swap: reverse"]
    G --> H["info lines: free, food count, region, head/tail slot, last op from Trace"]
    H --> I["wnoutrefresh both windows, doupdate"]
```

## 9. Game state

```mermaid
stateDiagram-v2
    [*] --> PLAYING
    PLAYING --> PAUSED: p
    PAUSED --> PLAYING: p
    PLAYING --> OVER: wall or body hit
    PLAYING --> WIN: free cells == 0 (no room left for even one food)
    OVER --> PLAYING: r (restart)
    WIN --> PLAYING: r (restart)
    PAUSED --> PLAYING: r (restart)
```
