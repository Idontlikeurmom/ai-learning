#include "maze.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <queue>
#include <utility>

int main() {
    for (unsigned seed = 0; seed < 100; ++seed) {
        Maze maze(seed);
        assert(!maze.at(1, 1).wall && !maze.at(1, 1).coin);
        assert(maze.coinCount() == 12);
        bool seen[Maze::size][Maze::size] = {};
        std::queue<std::pair<int, int>> queue;
        queue.emplace(1, 1); seen[1][1] = true;
        while (!queue.empty()) {
            auto [x, z] = queue.front(); queue.pop();
            for (auto [dx, dz] : {std::pair{1, 0}, std::pair{-1, 0}, std::pair{0, 1}, std::pair{0, -1}}) {
                int nx = x + dx, nz = z + dz;
                if (Maze::inside(nx, nz) && !maze.at(nx, nz).wall && !seen[nz][nx]) {
                    seen[nz][nx] = true; queue.emplace(nx, nz);
                }
            }
        }
        for (int z = 0; z < Maze::size; ++z) for (int x = 0; x < Maze::size; ++x) {
            const auto& cell = maze.at(x, z);
            if (!cell.wall) assert(seen[z][x]);
            if (cell.coin) assert(!cell.wall);
            if (x == 0 || z == 0 || x == Maze::size - 1 || z == Maze::size - 1) assert(cell.wall);
        }
        assert(!maze.setWall(1, 1, true));
        assert(!maze.setWall(0, 1, false));
        assert(!maze.setWall(-1, 1, false));
        const bool wasWall = maze.at(1, 2).wall;
        assert(maze.setWall(1, 2, !wasWall));
        assert(maze.at(1, 2).wall != wasWall);
        assert(!maze.setWall(1, 2, !wasWall));
        for (int z = 1; z < Maze::size - 1; ++z) for (int x = 1; x < Maze::size - 1; ++x) {
            if (maze.at(x, z).coin) {
                int count = maze.coinCount();
                assert(maze.setWall(x, z, true));
                assert(!maze.at(x, z).coin && maze.coinCount() == count - 1);
                maze.generate(seed);
                assert(maze.coinCount() == 12);
                goto tested_coin;
            }
        }
        tested_coin:;
    }
}
