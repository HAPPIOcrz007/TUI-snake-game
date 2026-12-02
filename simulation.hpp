#pragma once
// Optional: shown only when the game is started with --TEST.
// Delete this file and snakey.cpp still builds and runs (it uses __has_include).
#include "snake.hpp"

#include <cstdio>

class Simulation
{
public:
    // rows the simulation needs below the board window
    static constexpr int extra_rows(int h) { return (h + 2) + 3; }

    Simulation(const Game &g, int top, int left) : game(g)
    {
        const int h = game.get_height(), w = game.get_width();
        grid = newwin(h + 2, w + 2, top, left);
        info_w = COLS - left;
        if (info_w < w + 2)
            info_w = w + 2;
        info = newwin(3, info_w, top + h + 2, left);
    }

    ~Simulation()
    {
        if (grid) delwin(grid);
        if (info) delwin(info);
    }

    Simulation(const Simulation &) = delete;
    Simulation &operator=(const Simulation &) = delete;

    // Draws the vector `board` itself, slot i at (i / width, i % width):
    //   .  free slot          *  food slot
    //   @  head   T  tail   o  body (snake region = ring buffer)
    //   bold+underline = first slot of the snake region (the "margin")
    //   reverse video  = the two slots swapped by the last move
    void draw() const
    {
        const int h = game.get_height(), w = game.get_width();
        const int n = h * w;
        const int free_n = game.get_free();
        const Snake &s = game.get_snake();
        const Trace &t = game.get_trace();

        werase(grid);
        box(grid, 0, 0);
        mvwaddstr(grid, 0, 2, " SIM: vector slots ");

        for (int i = 0; i < n; i++)
        {
            chtype ch = '.';
            int pair = 0;
            if (i < free_n)
            {
                if (game.is_food_slot(i))
                {
                    ch = '*';
                    pair = 2;
                }
            }
            else
            {
                const int off = i - free_n;
                pair = 1;
                if (off == s.head_ring)      ch = '@';
                else if (off == s.tail_ring) ch = 'T';
                else                         ch = 'o';
            }
            chtype a = COLOR_PAIR(pair);
            if (i == free_n)
                a |= A_UNDERLINE | A_BOLD;
            if (t.valid && (i == t.swap_a || i == t.swap_b))
                a |= A_REVERSE;
            mvwaddch(grid, i / w + 1, i % w + 1, ch | a);
        }
        wnoutrefresh(grid);

        char buf[256];
        werase(info);

        std::snprintf(buf, sizeof buf,
                      "free=%d (food=%d)  snake region=[%d..%d]  len=%d  head_slot=%d  tail_slot=%d",
                      free_n, game.get_food_count(), free_n, n - 1, s.length,
                      free_n + s.head_ring, free_n + s.tail_ring);
        mvwaddnstr(info, 0, 0, buf, info_w - 1);

        if (!t.valid)
            std::snprintf(buf, sizeof buf, "last op: -");
        else if (t.followed_tail)
            std::snprintf(buf, sizeof buf, "last op: moved into tail cell (no swap, ring advances)");
        else if (t.ate)
            std::snprintf(buf, sizeof buf,
                          "last op: ATE -> rotate %d slots, swap(%d <-> %d), margin now at slot %d",
                          t.rotated, t.swap_a, t.swap_b, free_n);
        else
            std::snprintf(buf, sizeof buf,
                          "last op: move -> swap(%d <-> %d), tail cell returned to free area",
                          t.swap_a, t.swap_b);
        mvwaddnstr(info, 1, 0, buf, info_w - 1);

        mvwaddnstr(info, 2, 0,
                   ". free  * food  @ head  T tail  o body  bold/underline=margin  reverse=swapped",
                   info_w - 1);
        wnoutrefresh(info);
        doupdate();
    }

private:
    const Game &game;
    WINDOW *grid = nullptr;
    WINDOW *info = nullptr;
    int info_w = 0;
};
