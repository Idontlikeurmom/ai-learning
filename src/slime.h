#pragma once
#include "maze.h"
#include <array>

struct Tile {
    int x, z;
    bool operator==(Tile tile) const { return x == tile.x && z == tile.z; }
};
enum class Goal { coin, explore, exit, wait, escaped };
using Preferences = std::array<std::array<float, 4>, 3>;
inline constexpr std::array<const wchar_t*, 4> directions{L"north", L"south", L"west", L"east"};

struct Step {
    Goal goal;
    int direction = -1;
    bool collected = false;
    bool usedModel = false;
};

class Slime {
public:
    void newMaze();
    void resetMemory();
    void noticeEdit(const Maze& maze, Tile tile);
    Step step(Maze& maze, const Preferences& preferences);
    Tile position() const { return position_; }
    unsigned long long stepsLearned() const;
private:
    struct Observation { bool seen = false, wall = true, coin = false, visited = false; };
    std::array<Observation, Maze::size * Maze::size> known_{};
    std::array<unsigned long long, 4> attempts_{}, discoveries_{};
    Tile position_{1, 1};

    void observe(const Maze& maze, Tile tile);
};
