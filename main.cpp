#include <iostream>
#include <vector>
#include <coroutine>
#include <string>
#include <random>
#include <format>
#include <chrono>

using namespace std;

struct EndTurn {};

struct Move {
    int r, c;
    char player;
};

struct PlayerPromise {
    Move last_move;

    auto get_return_object();
    std::suspend_always initial_suspend() { return {}; }
    std::suspend_always final_suspend() noexcept { return {}; }
    void return_void() {}
    void unhandled_exception() { std::terminate(); }

    std::suspend_never yield_value(Move m) {
        last_move = m;
        return {};
    }

    std::suspend_always await_transform(EndTurn) {
        return {};
    }
};

struct PlayerTask {
    using promise_type = PlayerPromise;
    std::coroutine_handle<promise_type> h;

    PlayerTask(std::coroutine_handle<promise_type> h) : h(h) {}
    ~PlayerTask() { if (h) h.destroy(); }
    PlayerTask(const PlayerTask&) = delete;
    PlayerTask(PlayerTask&& other) noexcept : h(other.h) { other.h = nullptr; }

    Move get_move() {
        if (!h || h.done()) return { -1, -1, ' ' };
        h.resume();
        return h.promise().last_move;
    }
};

auto PlayerPromise::get_return_object() {
    return PlayerTask{ std::coroutine_handle<PlayerPromise>::from_promise(*this) };
}

struct RefereePromise {
    std::string current_log;
    auto get_return_object();
    std::suspend_always initial_suspend() { return {}; }
    std::suspend_always final_suspend() noexcept { return {}; }
    void return_void() {}
    void unhandled_exception() { std::terminate(); }

    std::suspend_always yield_value(std::string msg) {
        current_log = msg;
        return {};
    }
};

struct RefereeTask {
    using promise_type = RefereePromise;
    std::coroutine_handle<promise_type> h;

    RefereeTask(std::coroutine_handle<promise_type> h) : h(h) {}
    ~RefereeTask() { if (h) h.destroy(); }

    bool next() {
        if (!h || h.done()) 
            return false;
        h.resume();
        return !h.done();
    }
    std::string log() 
    { 
        return h.promise().current_log; 
    }
};

auto RefereePromise::get_return_object() {
    return RefereeTask{ std::coroutine_handle<RefereePromise>::from_promise(*this) };
}

bool check_win(const std::vector<std::vector<char>>& board, char p) {
    for (int i = 0; i < 3; ++i) {
        if (board[i][0] == p && board[i][1] == p && board[i][2] == p) return true;
        if (board[0][i] == p && board[1][i] == p && board[2][i] == p) return true;
    }
    if (board[0][0] == p && board[1][1] == p && board[2][2] == p) return true;
    if (board[0][2] == p && board[1][1] == p && board[2][0] == p) return true;
    return false;
}

PlayerTask player_coroutine(char symbol, const std::vector<std::vector<char>>* board_view) {
    std::mt19937 rng(std::random_device{}());

    while (true) {
        std::vector<std::pair<int, int>> free_cells;
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 3; ++c)
                if ((*board_view)[r][c] == ' ')
                    free_cells.push_back({ r, c });

        if (free_cells.empty()) {
            co_return;
        }

        std::uniform_int_distribution<int> dist(0, (int)free_cells.size() - 1);
        auto [r, c] = free_cells[dist(rng)];

        co_yield Move{ r, c, symbol };

        co_await EndTurn{};
    }
}

RefereeTask referee_coroutine() {
    std::vector<std::vector<char>> board(3, std::vector<char>(3, ' '));

    auto playerX = player_coroutine('X', &board);
    auto playerO = player_coroutine('O', &board);

    bool x_turn = true;
    int moves_count = 0;

    co_yield "Game Started! Empty Board:\n . . .\n . . .\n . . .";

    while (moves_count < 9) {
        char current_symbol = x_turn ? 'X' : 'O';

        Move m = x_turn ? playerX.get_move() : playerO.get_move();

        if (board[m.r][m.c] != ' ') {
            co_yield "Error: Player tried to move to occupied cell!";
            co_return;
        }

        board[m.r][m.c] = m.player;
        moves_count++;

        std::string view = "\n";
        for (const auto& row : board) {
            for (char c : row) view += (c == ' ' ? '.' : c);
            view += "\n";
        }

        co_yield "Player " + std::string(1, m.player) +
            " moved to (" + std::to_string(m.r) + "," + std::to_string(m.c) + "):" + view;

        if (check_win(board, current_symbol)) {
            co_yield "WINNER: Player " + std::string(1, current_symbol) + "!";
            co_return;
        }

        x_turn = !x_turn;
    }

    co_yield "Draw! No moves left.";
}

int main() {
    auto game = referee_coroutine();

    while (game.next()) {
        std::cout << game.log() << std::endl;
        std::cout << "--------------------------------" << std::endl;
    }

    return 0;
}