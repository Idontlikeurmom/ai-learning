#include "slime.h"
#include <algorithm>
#include <limits>
#include <numeric>

namespace {
constexpr int cells = Maze::size * Maze::size;
constexpr std::array<Tile, 4> offsets{{{0,-1}, {0,1}, {-1,0}, {1,0}}};
Tile neighbor(Tile tile, Tile offset) { return {tile.x + offset.x, tile.z + offset.z}; }
int index(Tile tile) { return tile.z * Maze::size + tile.x; }
Tile tileAt(int i) { return {i % Maze::size, i / Maze::size}; }
bool inside(Tile tile) { return Maze::inside(tile.x, tile.z); }
}

void Slime::newMaze() {
    known_ = {};
    position_ = {1, 1};
}
void Slime::resetMemory() {
    attempts_ = {};
    discoveries_ = {};
    newMaze();
}
unsigned long long Slime::stepsLearned() const {
    return std::accumulate(attempts_.begin(), attempts_.end(), 0ULL);
}
void Slime::observe(const Maze& maze, Tile tile) {
    if (!inside(tile)) return;
    const auto& cell = maze.at(tile.x, tile.z);
    auto& shown = known_[index(tile)];
    shown.seen = true;
    shown.wall = cell.wall;
    shown.coin = cell.coin;
}
void Slime::noticeEdit(const Maze& maze, Tile tile) {
    if (inside(tile) && known_[index(tile)].seen) observe(maze, tile);
}

Step Slime::step(Maze& maze, const Preferences& preferences) {
    observe(maze, position_);
    known_[index(position_)].visited = true;
    for (auto offset : offsets) observe(maze, neighbor(position_, offset));

    for (auto goal : {Goal::coin, Goal::explore, Goal::exit}) {
        // Route backward from known targets so all equally short first steps can be ranked.
        std::array<int, cells> distance, queue;
        distance.fill(-1);
        int count = 0;
        for (int i = 0; i < cells; ++i) {
            const auto& cell = known_[i];
            if (!cell.seen || cell.wall) continue;
            Tile tile = tileAt(i);
            bool target = goal == Goal::coin && cell.coin;
            if (goal == Goal::exit) target = Maze::exit(tile.x, tile.z);
            if (goal == Goal::explore) for (auto offset : offsets) {
                Tile next = neighbor(tile, offset);
                if (inside(next) && !known_[index(next)].seen) target = true;
            }
            if (target) { distance[i] = 0; queue[count++] = i; }
        }
        for (int head = 0; head < count && distance[index(position_)] < 0; ++head) {
            const int i = queue[head];
            for (auto offset : offsets) {
                Tile next = neighbor(tileAt(i), offset);
                if (!inside(next)) continue;
                int n = index(next);
                if (distance[n] < 0 && known_[n].seen && !known_[n].wall) {
                    distance[n] = distance[i] + 1;
                    queue[count++] = n;
                }
            }
        }
        const int remaining = distance[index(position_)];
        if (remaining < 0) continue;
        if (goal == Goal::exit && remaining == 0) return {Goal::escaped};

        int chosen = -1, ties = 0;
        double best = -std::numeric_limits<double>::infinity();
        for (int d = 0; d < int(offsets.size()); ++d) {
            Tile next = neighbor(position_, offsets[d]);
            if (!inside(next) || remaining <= 0 || distance[index(next)] != remaining - 1) continue;
            ++ties;
            const double learned = (double(discoveries_[d]) + 1) / (double(attempts_[d]) + 2);
            const double score = learned + .25 * preferences[static_cast<int>(goal)][d];
            if (score > best) { best = score; chosen = d; }
        }
        if (chosen < 0) continue;
        position_ = neighbor(position_, offsets[chosen]);
        auto& cell = known_[index(position_)];
        const bool collected = maze.takeCoin(position_.x, position_.z);
        ++attempts_[chosen];
        if (!cell.visited || collected) ++discoveries_[chosen];
        cell.visited = true;
        cell.coin = false;
        return {goal, chosen, collected, ties > 1};
    }
    return {Goal::wait};
}
