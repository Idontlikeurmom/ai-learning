#pragma once
#include <array>
#include <cstdint>

class Maze {
public:
    static constexpr int size = 21;
    struct Cell { bool wall = true; bool coin = false; };
    using Grid = std::array<std::array<Cell, size>, size>;

    explicit Maze(std::uint32_t seed) { generate(seed); }
    void generate(std::uint32_t seed);
    bool setWall(int x, int z, bool wall);
    bool addCoin(int x, int z);
    bool takeCoin(int x, int z);
    const Cell& at(int x, int z) const { return cells_[z][x]; }
    static bool inside(int x, int z) { return x >= 0 && z >= 0 && x < size && z < size; }
    static bool start(int x, int z) { return x == 1 && z == 1; }
    static bool exit(int x, int z) { return x == size - 2 && z == size - 2; }
    int coinCount() const;
private:
    Grid cells_{};
};
