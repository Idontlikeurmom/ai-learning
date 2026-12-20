#include "maze.h"
#include <algorithm>
#include <random>
#include <vector>
#include <utility>

void Maze::generate(std::uint32_t seed) {
    cells_ = {};
    std::mt19937 rng(seed);
    std::vector<std::pair<int, int>> stack{{1, 1}};
    cells_[1][1].wall = false;
    while (!stack.empty()) {
        auto [x, z] = stack.back();
        std::vector<std::pair<int, int>> choices;
        for (auto [dx, dz] : {std::pair{2, 0}, std::pair{-2, 0}, std::pair{0, 2}, std::pair{0, -2}}) {
            const int nx = x + dx, nz = z + dz;
            if (nx > 0 && nz > 0 && nx < size - 1 && nz < size - 1 && cells_[nz][nx].wall)
                choices.emplace_back(dx, dz);
        }
        if (choices.empty()) { stack.pop_back(); continue; }
        auto [dx, dz] = choices[std::uniform_int_distribution<std::size_t>(0, choices.size() - 1)(rng)];
        cells_[z + dz / 2][x + dx / 2].wall = false;
        cells_[z + dz][x + dx].wall = false;
        stack.emplace_back(x + dx, z + dz);
    }
    std::vector<std::pair<int, int>> paths;
    for (int z = 1; z < size - 1; ++z)
        for (int x = 1; x < size - 1; ++x)
            if (!cells_[z][x].wall && !start(x, z) && !exit(x, z)) paths.emplace_back(x, z);
    std::shuffle(paths.begin(), paths.end(), rng);
    for (std::size_t i = 0; i < std::min<std::size_t>(12, paths.size()); ++i)
        cells_[paths[i].second][paths[i].first].coin = true;
}

bool Maze::setWall(int x, int z, bool wall) {
    if (!inside(x, z) || start(x, z) || exit(x, z) || x == 0 || z == 0 || x == size - 1 || z == size - 1)
        return false;
    Cell& cell = cells_[z][x];
    if (cell.wall == wall) return false;
    cell.wall = wall;
    if (wall) cell.coin = false;
    return true;
}

bool Maze::addCoin(int x, int z) {
    if (!inside(x, z) || start(x, z) || exit(x, z) || at(x, z).wall || at(x, z).coin)
        return false;
    cells_[z][x].coin = true;
    return true;
}

bool Maze::takeCoin(int x, int z) {
    if (!inside(x, z) || !at(x, z).coin) return false;
    cells_[z][x].coin = false;
    return true;
}

int Maze::coinCount() const {
    int result = 0;
    for (const auto& row : cells_) for (const auto& cell : row) result += cell.coin;
    return result;
}
