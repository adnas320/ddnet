#ifndef GAME_EDITOR_DRAG_COURSE_H
#define GAME_EDITOR_DRAG_COURSE_H

#include <vector>

constexpr int DRAG_COURSE_MIN_WIDTH = 40;
constexpr int DRAG_COURSE_MIN_HEIGHT = 24;

struct SDragCourseSettings
{
	int m_Difficulty = 0; // 0 novice, 1 moderate, 2 brutal
	unsigned m_Seed = 0;
	bool m_Teleports = true; // teleporting sea floor with checkpoints, traps below the bars
	int m_FirstTeleNumber = 1;
};

// the layers of a generated course, every vector has width * height entries, row by row
struct SDragCourse
{
	std::vector<unsigned char> m_vGame;
	std::vector<unsigned char> m_vFront;
	std::vector<unsigned char> m_vFrontFlags;
	std::vector<unsigned char> m_vTeleType;
	std::vector<unsigned char> m_vTeleNumber;
};

/**
 * Builds a course for two players out of thin sticks: one player walks on top of
 * one tile wide bars which only touch at their corners, the other one lies frozen
 * below and has to be dragged along by hooking through these cracks. At the end of
 * each stretch the partner thaws behind a one way gate and the roles swap. At the
 * end the player who arrived first has to drag the other one through a freeze pit.
 *
 * @return false if the zone is smaller than DRAG_COURSE_MIN_WIDTH x DRAG_COURSE_MIN_HEIGHT
 */
bool BuildDragCourse(int W, int H, const SDragCourseSettings &Settings, SDragCourse &Course);

/**
 * @return the number of stretches of a course with the given height
 */
int DragCourseStretches(int H);

#endif
