#pragma once
#include "libraries/cpp_libraries.hpp"

#include <algorithm>
#include <cstdlib>
#include <limits>
#include <utility>
#include <vector>

struct body_point
{
    int y, x;
    bool operator==(const body_point &other) const
    {
        return y == other.y && x == other.x;
    }
};

struct Snake
{
    int length;
    body_point head_cell;
    body_point tail_cell;
    int head_ring, tail_ring;
};

enum directions
{
    UP,
    DOWN,
    LEFT,
    RIGHT
};

enum Game_State
{
    PLAYING,
    OVER,
    WIN,
    PAUSED
};

enum Head_state
{
    FOOD_EATEN,
    EMPTY_AHEAD
};

struct Trace // for simulation
{
    bool valid = false;
    bool ate = false;
    bool followed_tail = false;
    int rotated = 0; // rotations done for alignment before ring growth
    int swap_a = -1, swap_b = -1; // last swapped slots
};

/*
    Board N = height * width
    0 .. empty - 1       free cells without food
    empty .. free - 1    free cells with food    (food count = free - empty)
    free .. N - 1        snake cells (ring buffer)
    where[cell_id]       slot of that cell inside `board` (needed for O(1) swaps)

    no food ahead   the new head is swapped with the slot of the tail cell
                    and the tail moves on like a ring buffer
    food ahead      the eaten food cell is swapped to slot free - 1, the snake
                    region grows by one, then foods are topped up to -n
    spawn a food    a random slot in [0, empty) is swapped to empty - 1 and
                    `empty` shrinks by one: O(1), never lands on the snake or on another food
*/

class Game
{
public:
    static constexpr int MIN_COLLISION_LEN = 4;

    static constexpr int FOOD_MAX = std::numeric_limits<int>::max(); // -n MAX

    Game(int h, int w, Game_State s, int food_n = 1)
        : height(h), width(w), status(s), dir(LEFT), food_target(food_n < 1 ? 1 : food_n)
    {
        reset(h, w);
    }

    void reset(int h, int w)
    {
        height = h;
        width = w;
        const int n = h * w;
        board.assign(n, body_point{0, 0});
        where.assign(n, 0);
        for (int i = 0; i < n; i++)
        {
            board[i] = body_point{i / w, i % w};
            where[i] = i;
        }
        const body_point start{h / 2, w / 2};
        swap_slots(cell_id(start), n - 1);
        snake = Snake{1, start, start, 0, 0};

        free_count = n - 1;       // everything except the start cell
        empty_count = free_count; // no food yet
        dir = LEFT;
        trace = Trace{};
        spawn_foods();
    }

    void restart()
    {
        status = PLAYING;
        reset(height, width);
    }

    void toggle_pause()
    {
        if (status == PLAYING)
            status = PAUSED;
        else if (status == PAUSED)
            status = PLAYING;
    }

    void tick(directions requested)
    {
        if (status != PLAYING)
            return;
        food_check(requested);
    }

    void food_check(directions new_dir)
    {
        dir_update(new_dir);
        const body_point next = ahead(dir);
        if (inside(next) && is_food_slot(where[cell_id(next)]))
            update(dir, FOOD_EATEN);
        else
            update(dir, EMPTY_AHEAD);
    }

    void update(directions new_dir, Head_state head)
    {
        trace = Trace{};
        trace.valid = true;

        const body_point next = ahead(new_dir);
        if (!inside(next))
        {
            status = OVER; // hitting wall dead
            return;
        }

        const bool eating = (head == FOOD_EATEN);
        const int L = snake.length;
        const int free_n = free_count;
        const int i = where[cell_id(next)]; // taget cell slot

        if (i >= free_n)
        {
            const bool is_tail = (!eating && i == free_n + snake.tail_ring);
            if (!is_tail)
            {
                if (L >= MIN_COLLISION_LEN)
                    status = OVER;
                return;
            }
            trace.followed_tail = true;
            snake.head_ring = snake.tail_ring;
            snake.tail_ring = (snake.tail_ring + 1) % L;
            snake.head_cell = next;
            snake.tail_cell = board[free_n + snake.tail_ring];
            return;
        }

        if (!eating)
        {
            const int t = free_n + snake.tail_ring; // tail slot
            swap_slots(i, t);
            trace.swap_a = i;
            trace.swap_b = t;

            snake.head_ring = snake.tail_ring; // head into old slot
            snake.tail_ring = (snake.tail_ring + 1) % L;
            snake.head_cell = next;
            snake.tail_cell = board[free_n + snake.tail_ring];
            return;
        }

        trace.ate = true; // eating marjin moving ahead

        if (snake.tail_ring != 0)
        {
            std::rotate(board.begin() + free_n,
                        board.begin() + free_n + snake.tail_ring,
                        board.begin() + free_n + L);
            for (int k = 0; k < L; k++)
                where[cell_id(board[free_n + k])] = free_n + k;
            trace.rotated = L;
        }

        swap_slots(i, free_n - 1);
        trace.swap_a = i;
        trace.swap_b = free_n - 1;
        free_count = free_n - 1;

        snake.length = L + 1;
        snake.head_ring = 0;
        snake.tail_ring = 1;
        snake.head_cell = next;
        snake.tail_cell = board[free_count + snake.tail_ring];

        spawn_foods(); // top foods back up to -n (sets WIN when the board is full)
    }

    static bool opposite(directions a, directions b)
    {
        return (a == UP && b == DOWN) || (a == DOWN && b == UP) ||
               (a == LEFT && b == RIGHT) || (a == RIGHT && b == LEFT);
    }

    int get_score() const { return snake.length - 1; }
    int get_height() const { return height; }
    int get_width() const { return width; }
    int get_free() const { return free_count; }
    int get_empty() const { return empty_count; }                   // slots [0, empty): free, no food
    int get_food_count() const { return free_count - empty_count; } // food sits in slots [empty, free)
    bool is_food_slot(int slot) const { return slot >= empty_count && slot < free_count; }
    Game_State get_status() const { return status; }
    directions get_dir() const { return dir; }
    const Snake &get_snake() const { return snake; }
    const std::vector<body_point> &get_board() const { return board; }
    const Trace &get_trace() const { return trace; }

private:
    // board markers
    int height, width;
    std::vector<body_point> board;
    std::vector<int> where;
    Snake snake{};
    int free_count = 0;  // slots [0, free_count) are free, the rest is the snake ring
    int empty_count = 0; // slots [0, empty_count) are free *without* food
    Trace trace;
    // status markers
    Game_State status;
    directions dir;
    int food_target; // foods kept on the board (FOOD_MAX = every free cell holds food)

    int cell_id(const body_point &p) const { return p.y * width + p.x; }

    bool inside(const body_point &p) const
    {
        return p.y >= 0 && p.y < height && p.x >= 0 && p.x < width;
    }

    body_point ahead(directions d) const
    {
        body_point p = snake.head_cell;
        switch (d)
        {
        case UP:    p.y--; break;
        case DOWN:  p.y++; break;
        case LEFT:  p.x--; break;
        case RIGHT: p.x++; break;
        }
        return p;
    }

    void swap_slots(int a, int b)
    {
        std::swap(board[a], board[b]);
        where[cell_id(board[a])] = a;
        where[cell_id(board[b])] = b;
    }

    void dir_update(directions new_dir)
    {
        if (opposite(dir, new_dir))
            return;
        dir = new_dir;
    }

    // no free cell left at all -> nowhere to put even one food -> game complete
    void spawn_foods()
    {
        if (free_count == 0)
        {
            status = WIN;
            return;
        }
        while (empty_count > 0 && free_count - empty_count < food_target)
            place_one_food();
    }

    void place_one_food()
    {
        const int pick = std::rand() % empty_count; // random free cell that has no food
        swap_slots(pick, empty_count - 1);          // park it at the end of that region
        --empty_count;                              // it now belongs to the food region
    }
};