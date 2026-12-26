#ifndef GAME_EDITOR_DRAG_COURSE_H
#define GAME_EDITOR_DRAG_COURSE_H

#include <vector>

constexpr int DRAG_COURSE_MIN_WIDTH = 40;
constexpr int DRAG_COURSE_MIN_HEIGHT = 24;

struct SDragCourseSettings
{
	int m_Difficulty = 0; // 0 novice, 1 moderate, 2 brutal
	unsigned m_Seed = 0;
	bool m_Teleports = true; // teleporting sea floors with checkpoints and traps
	bool m_Parts = true; // large zones are split into parts which are linked by teleporters
	int m_FirstTeleNumber = 1;
	int m_FirstSwitchNumber = 1;
};

// the layers of a generated course, every vector has width * height entries, row by row
struct SDragCourse
{
	std::vector<unsigned char> m_vGame;
	std::vector<unsigned char> m_vFront;
	std::vector<unsigned char> m_vFrontFlags;
	std::vector<unsigned char> m_vTeleType;
	std::vector<unsigned char> m_vTeleNumber;
	std::vector<unsigned char> m_vSwitchType;
	std::vector<unsigned char> m_vSwitchNumber;
	std::vector<unsigned char> m_vSwitchFlags;
	std::vector<unsigned char> m_vSwitchDelay;
};

// a place where a frozen player has to be dragged to a goal, used to test the generator
struct SDragCheck
{
	int m_X0, m_Y0, m_W, m_H; // the part
	int m_PlayerX, m_PlayerY; // frozen player
	int m_HookerX, m_HookerY; // an open tile where the other one can be
	int m_OutX, m_OutY; // where the teleporters of this place lead to, -1 if there are none
	int m_GoalX0, m_GoalY0, m_GoalX1, m_GoalY1;
	int m_Kind; // stretch style, or 10 + finish pit variant
};

/**
 * Builds a course for two players. Its duo parts are made of thin sticks: one
 * player walks on top of one tile wide bars which only touch at their corners,
 * the other one lies frozen below and has to be dragged along by hooking through
 * these cracks. Each of them ends with a freeze pit which only one of the players
 * can pass without help. Large zones get several parts which are linked by
 * teleporters. Every second part between them is a solo part: generated floors, islands
 * over freeze or shafts, at most one of them is a hand made weapon room.
 *
 * @param pChecks if not null, receives the places where a player has to be dragged
 *
 * @return false if the zone is smaller than DRAG_COURSE_MIN_WIDTH x DRAG_COURSE_MIN_HEIGHT
 */
bool BuildDragCourse(int W, int H, const SDragCourseSettings &Settings, SDragCourse &Course, std::vector<SDragCheck> *pChecks = nullptr);

/**
 * @return an upper bound of the teleporter numbers which a course of this size uses
 */
int DragCourseTeleNumbers(int W, int H);

#endif
