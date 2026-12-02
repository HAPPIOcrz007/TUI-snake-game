#include "snake.hpp"

#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <memory>

// simulation.hpp is optional: if the file is missing the game still builds
// (and --TEST is just ignored).
#if defined(__has_include)
#if __has_include("simulation.hpp")
#include "simulation.hpp"
#define HAS_SIMULATION 1
#endif
#endif

const std::pair<int, int> board = {20, 40};
constexpr int DELAY_HORIZONTAL_MS = 90;
constexpr int DELAY_VERTICAL_MS = 150;

static void center_text(WINDOW *win, int row, const char *text)
{
    const int len = (int)std::strlen(text);
    mvwaddstr(win, row, (getmaxx(win) - len) / 2, text);
}

// case-insensitive "MAX"
static bool is_max(const char *s)
{
    for (const char *m = "MAX"; *m; ++m, ++s)
        if (std::toupper((unsigned char)*s) != *m)
            return false;
    return *s == '\0';
}

// -n value: "MAX" or a positive integer
static bool parse_food_count(const char *s, int &out)
{
    if (is_max(s))
    {
        out = Game::FOOD_MAX;
        return true;
    }
    char *end = nullptr;
    const long v = std::strtol(s, &end, 10);
    if (end == s || *end != '\0' || v < 1 || v > Game::FOOD_MAX)
        return false;
    out = (int)v;
    return true;
}

static void draw_header(const Game &game, bool test_mode, bool test_missing)
{
    move(0, 0);
    clrtoeol();
    printw("Score: %d   arrows/WASD move   p pause   r restart   q quit%s",
           game.get_score(), test_mode ? "   [--TEST]" : "");
    if (test_missing)
    {
        move(1, 0);
        clrtoeol();
        printw("(--TEST ignored: simulation.hpp not found)");
    }
    refresh();
}

static void draw_board(WINDOW *win, const Game &game)
{
    werase(win);
    box(win, 0, 0);

    const Snake &s = game.get_snake();
    const std::vector<body_point> &b = game.get_board();
    const int free_n = game.get_free();

    // food lives in vector slots [empty, free)
    wattron(win, COLOR_PAIR(2));
    for (int k = game.get_empty(); k < free_n; k++)
        mvwaddch(win, b[k].y + 1, b[k].x + 1, '*');
    wattroff(win, COLOR_PAIR(2));

    // walk the ring from head backwards to tail
    wattron(win, COLOR_PAIR(1));
    for (int k = 0; k < s.length; k++)
    {
        const int slot = ((s.head_ring - k) % s.length + s.length) % s.length;
        const body_point &p = b[free_n + slot];
        mvwaddch(win, p.y + 1, p.x + 1, k == 0 ? '@' : 'o');
    }
    wattroff(win, COLOR_PAIR(1));

    const int mid = getmaxy(win) / 2;
    char buf[64];
    switch (game.get_status())
    {
    case OVER:
        center_text(win, mid - 1, " GAME OVER ");
        std::snprintf(buf, sizeof buf, " Score: %d ", game.get_score());
        center_text(win, mid, buf);
        center_text(win, mid + 1, " r: restart   q: quit ");
        break;
    case WIN:
        center_text(win, mid - 1, " YOU WIN! ");
        std::snprintf(buf, sizeof buf, " Score: %d ", game.get_score());
        center_text(win, mid, buf);
        center_text(win, mid + 1, " r: restart   q: quit ");
        break;
    case PAUSED:
        center_text(win, mid, " PAUSED ");
        break;
    default:
        break;
    }
    wrefresh(win);
}

int main(int argc, char **argv)
{
    bool test_mode = false;
    int food_n = 1;
    for (int i = 1; i < argc; i++)
    {
        if (std::strcmp(argv[i], "--TEST") == 0)
            test_mode = true;
        else if (std::strcmp(argv[i], "-n") == 0)
        {
            if (i + 1 >= argc || !parse_food_count(argv[i + 1], food_n))
            {
                std::fprintf(stderr, "usage: %s [--TEST] [-n <food count>|MAX]\n", argv[0]);
                return 1;
            }
            i++; // skip the value
        }
    }

    bool test_missing = false;
#ifndef HAS_SIMULATION
    test_missing = test_mode;
    test_mode = false;
#endif

    srand(time(nullptr));

    initscr();
    cbreak();
    noecho();
    keypad(stdscr, TRUE);
    curs_set(0);

    if (has_colors())
    {
        start_color();
        use_default_colors();
        init_pair(1, COLOR_GREEN, -1);
        init_pair(2, COLOR_RED, -1);
    }

    // terminal size check
    const int sim_top = 2 + board.first + 2;
    int need_rows = sim_top;
    int need_cols = 2 + board.second + 2;
#ifdef HAS_SIMULATION
    if (test_mode)
        need_rows += Simulation::extra_rows(board.first);
#endif
    if (LINES < need_rows || COLS < need_cols)
    {
        endwin();
        std::fprintf(stderr, "Terminal too small: need at least %d rows x %d cols (have %d x %d).\n",
                     need_rows, need_cols, LINES, COLS);
        return 1;
    }

    if (food_n == Game::FOOD_MAX)
        mvprintw(0, 0, "Height : %d \t Width : %d \t Food : MAX", board.first, board.second);
    else
        mvprintw(0, 0, "Height : %d \t Width : %d \t Food : %d", board.first, board.second, food_n);
    mvprintw(2, 0, "Arrows / WASD to move, p pause, r restart, q quit");
    mvprintw(4, 0, "Press any key to start...");
    refresh();
    getch();
    clear();
    refresh();

    WINDOW *win = newwin(board.first + 2, board.second + 2, 2, 2);
    keypad(win, TRUE);
    Game game(board.first, board.second, PLAYING, food_n);

#ifdef HAS_SIMULATION
    std::unique_ptr<Simulation> sim;
    if (test_mode)
        sim.reset(new Simulation(game, sim_top, 2));
#endif

    using clock = std::chrono::steady_clock;
    bool running = true;

    while (running)
    {
        draw_header(game, test_mode, test_missing);
        draw_board(win, game);
#ifdef HAS_SIMULATION
        if (sim)
            sim->draw();
#endif

        const directions cur = game.get_dir();
        const int delay = (cur == UP || cur == DOWN) ? DELAY_VERTICAL_MS : DELAY_HORIZONTAL_MS;
        directions req = cur;
        bool turned = false;    // only one turn per tick, so UP+LEFT can't reverse the snake
        bool skip_tick = false;
        const auto deadline = clock::now() + std::chrono::milliseconds(delay);

        for (;;)
        {
            const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
                                  deadline - clock::now())
                                  .count();
            if (left <= 0)
                break;
            wtimeout(win, (int)left);
            const int ch = wgetch(win);
            if (ch == ERR)
                break;

            directions want = cur;
            bool is_dir = true;
            switch (ch)
            {
            case KEY_UP:    case 'w': case 'W': want = UP;    break;
            case KEY_DOWN:  case 's': case 'S': want = DOWN;  break;
            case KEY_LEFT:  case 'a': case 'A': want = LEFT;  break;
            case KEY_RIGHT: case 'd': case 'D': want = RIGHT; break;
            case 'q': case 'Q':
                running = false;
                is_dir = false;
                break;
            case 'p': case 'P':
                game.toggle_pause();
                is_dir = false;
                break;
            case 'r': case 'R':
                game.restart();
                skip_tick = true;
                is_dir = false;
                break;
            default:
                is_dir = false;
                break;
            }

            if (!running)
                break;
            if (skip_tick || ch == 'p' || ch == 'P')
                break; // redraw right away
            if (is_dir && !turned && want != cur && !Game::opposite(cur, want))
            {
                req = want;
                turned = true;
            }
        }

        if (running && !skip_tick)
            game.tick(req);
    }

    const int final_score = game.get_score();
#ifdef HAS_SIMULATION
    sim.reset();
#endif
    delwin(win);
    endwin();
    std::printf("Final score: %d\n", final_score);
    return 0;
}