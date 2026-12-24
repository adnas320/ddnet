#ifndef GAME_EDITOR_DRAG_COURSE_H
#define GAME_EDITOR_DRAG_COURSE_H

#include <vector>

constexpr int DRAG_COURSE_MIN_WIDTH = 40;
constexpr int DRAG_COURSE_MIN_HEIGHT = 24;

/**
 * Builds a course for two players out of thin sticks: one player walks on top of
 * unhookable one tile wide bars which only touch at their corners, the other one
 * lies frozen below and has to be dragged along by hooking through these cracks.
 * At the end of each stretch the partner thaws in an unfreeze gate, the roles swap.
 *
 * @param W width of the zone, at least DRAG_COURSE_MIN_WIDTH
 * @param H height of the zone, at least DRAG_COURSE_MIN_HEIGHT
 * @param Difficulty 0 novice, 1 moderate, 2 brutal
 * @param Seed random seed
 * @param vTiles receives W * H game layer tile indices, row by row
 *
 * @return false if the zone is too small
 */
bool BuildDragCourse(int W, int H, int Difficulty, unsigned Seed, std::vector<unsigned char> &vTiles);

#endif
