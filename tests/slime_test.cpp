#include "local_model.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <stdexcept>

int main(int argc, char** argv) {
    assert(argc == 2);
    const auto model = loadLocalPreferences(argv[1]);
    for (const auto& estimates : model) {
        bool different = false;
        for (float score : estimates) {
            assert(std::isfinite(score) && score >= 0 && score <= 1);
            if (score != estimates[0]) different = true;
        }
        assert(different);
    }
    bool missingRejected = false;
    try { loadLocalPreferences(std::filesystem::path(argv[1]).parent_path() / "missing-model.bin"); }
    catch (const std::runtime_error&) { missingRejected = true; }
    assert(missingRejected);

    Maze fork(0);
    fork.setWall(1, 2, false);
    fork.setWall(2, 1, false);
    assert(fork.at(1, 2).coin || fork.addCoin(1, 2));
    assert(fork.at(2, 1).coin || fork.addCoin(2, 1));
    Slime slime;
    const Step tie = slime.step(fork, model);
    assert(tie.usedModel && tie.collected);
    assert(tie.direction == (model[0][1] >= model[0][3] ? 1 : 3));
    slime.resetMemory();
    int ranked = 0;
    for (unsigned seed = 0; seed < 100; ++seed) {
        Maze maze(seed);
        const int exit = Maze::size - 2;
        assert(!maze.at(exit, exit).wall && !maze.at(exit, exit).coin);
        assert(!maze.setWall(exit, exit, true) && !maze.addCoin(exit, exit));

        // Close the start, wait, then open one passage and put a coin there.
        const bool rightWasWall = maze.at(2,1).wall, belowWasWall = maze.at(1,2).wall;
        maze.setWall(2,1,true);
        maze.setWall(1,2,true);
        slime.newMaze();
        assert(slime.step(maze, model).goal == Goal::wait);
        const Tile door = rightWasWall ? Tile{1,2} : Tile{2,1};
        assert(maze.setWall(door.x, door.z, false));
        assert(maze.addCoin(door.x, door.z) && !maze.addCoin(door.x, door.z));
        slime.noticeEdit(maze, door);
        assert(slime.step(maze, model).collected && slime.position() == door);
        assert(!maze.takeCoin(door.x, door.z));
        maze.setWall(2,1,rightWasWall);
        maze.setWall(1,2,belowWasWall);
        slime.noticeEdit(maze, {2,1});
        slime.noticeEdit(maze, {1,2});

        bool escaped = false;
        for (int i = 0; i < 2500; ++i) {
            const Tile before = slime.position();
            const int coins = maze.coinCount();
            const Step step = slime.step(maze, model);
            const Tile after = slime.position();
            assert(!maze.at(after.x,after.z).wall);
            assert(maze.coinCount() == coins - int(step.collected));
            if (step.goal == Goal::escaped) { escaped = true; break; }
            assert(step.goal != Goal::wait);
            assert(std::abs(before.x-after.x) + std::abs(before.z-after.z) == 1);
            ranked += step.usedModel;
        }
        assert(escaped && maze.coinCount() == 0 && Maze::exit(slime.position().x,slime.position().z));
        const auto learned = slime.stepsLearned();
        slime.newMaze();
        assert(learned > 0 && slime.stepsLearned() == learned && Maze::start(slime.position().x,slime.position().z));
        slime.resetMemory();
        assert(slime.stepsLearned() == 0);
    }
    assert(ranked > 0);
}
