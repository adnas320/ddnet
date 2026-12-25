#include "drag_course.h"

#include <game/mapitems.h>

#include <algorithm>
#include <random>

int DragCourseStretches(int H)
{
	// about twenty rows each: large zones get more stretches, never thicker blocks
	return std::clamp((H - 10) / 19, 1, 24);
}

bool BuildDragCourse(int W, int H, const SDragCourseSettings &Settings, SDragCourse &Course)
{
	if(W < DRAG_COURSE_MIN_WIDTH || H < DRAG_COURSE_MIN_HEIGHT)
		return false;

	std::mt19937 Rng(Settings.m_Seed);
	const auto Rand = [&](int Min, int Max) {
		return std::uniform_int_distribution<int>(Min, std::max(Min, Max))(Rng);
	};
	const int Diff = std::clamp(Settings.m_Difficulty, 0, 2);
	const bool Teles = Settings.m_Teleports;

	const size_t Size = (size_t)W * H;
	Course.m_vGame.assign(Size, TILE_AIR);
	Course.m_vFront.assign(Size, TILE_AIR);
	Course.m_vFrontFlags.assign(Size, 0);
	Course.m_vTeleType.assign(Size, 0);
	Course.m_vTeleNumber.assign(Size, 0);

	// every second stretch runs the other way, and the whole course may start on either side
	const bool Flip = Rand(0, 1) != 0;
	bool Mirror = Flip;
	const auto Index = [&](int x, int y) {
		return (size_t)y * W + (Mirror ? W - 1 - x : x);
	};
	const auto Set = [&](int x, int y, int Tile) {
		const size_t i = Index(x, y);
		Course.m_vGame[i] = Tile;
		Course.m_vFront[i] = TILE_AIR;
		Course.m_vFrontFlags[i] = 0;
		Course.m_vTeleType[i] = 0;
		Course.m_vTeleNumber[i] = 0;
	};
	const auto Fill = [&](int x0, int x1, int y0, int y1, int Tile) {
		for(int y = y0; y <= y1; y++)
			for(int x = x0; x <= x1; x++)
				Set(x, y, Tile);
	};
	const auto SetTele = [&](int x, int y, int Type, int Number) {
		const size_t i = Index(x, y);
		Course.m_vTeleType[i] = Type;
		Course.m_vTeleNumber[i] = Number;
	};
	// a wall which the hook passes through, but not the player
	const auto SetGlass = [&](int x, int y) {
		Set(x, y, TILE_NOHOOK);
		Course.m_vFront[Index(x, y)] = TILE_THROUGH_CUT;
	};

	// outer border
	Fill(0, 0, 0, H - 1, TILE_SOLID);
	Fill(W - 1, W - 1, 0, H - 1, TILE_SOLID);
	Fill(0, W - 1, 0, 1, TILE_SOLID);
	Fill(0, W - 1, H - 2, H - 1, TILE_SOLID);

	// stretches on top of each other, the finish room below them
	const int NumStretches = DragCourseStretches(H);
	const int Band = (H - 10) / NumStretches;
	const int WallX = W - 7; // the wall which separates the sea from the drop at the end of a stretch
	const int ShaftX0 = W - 6, ShaftX1 = W - 2;

	int PrevEndY = 0;
	int LastFloor = 0;
	int LastGate = 0;
	for(int k = 0; k < NumStretches; k++)
	{
		Mirror = Flip != ((k & 1) != 0);
		const bool Last = k == NumStretches - 1;
		const int Top = 2 + k * Band;
		const int Floor = Top + Band - 1;
		const int MinY = Teles ? Top + 5 : std::max(Top + 5, Floor - 10); // without checkpoints the hook has to reach the sea floor
		const int MaxY = Teles ? std::max(Floor - 8, MinY + 2) : Floor - 4;
		const int TeleY = Floor - 1;
		// the gate of the last stretch is further away, the finish pit lies between it and the drop
		const int Gate = Last ? WallX - 16 : WallX - 3;
		const int Number = Settings.m_FirstTeleNumber + k;
		const bool Glass = Diff == 2 || (Diff == 1 && (k & 1) != 0);
		const auto Bar = [&](int x, int y) {
			if(Glass)
				SetGlass(x, y);
			else
				Set(x, y, TILE_SOLID);
		};
		LastFloor = Floor;
		LastGate = Gate;

		int y = std::min(Rand(MinY, MinY + 1), MaxY); // start high, the stairs mostly go down
		const int StartY = y;
		int x;
		if(k == 0)
		{
			// start platform, then a hole through which the partner gets below the bars
			Fill(1, 7, y, Floor - 1, TILE_SOLID);
			Fill(8, 10, y, Floor - 1, TILE_FREEZE);
			Fill(4, 4, Top, y - 1, TILE_START);
			Set(1, y - 1, ENTITY_OFFSET + ENTITY_SPAWN);
			Set(2, y - 1, ENTITY_OFFSET + ENTITY_SPAWN);
			x = 11;
		}
		else
		{
			// the wall between the drop of the previous stretch and the new one, the old partner waits below it
			Fill(6, 6, PrevEndY + 1, y - 1, TILE_SOLID);
			Fill(1, 6, y, Floor - 1, TILE_FREEZE);
			Fill(1, 5, PrevEndY + 3, y - 1, TILE_FREEZE);
			x = 7;
		}
		const int FirstX = x;

		// the sticks: flat bars, joined at their corners by a single step or by an upright bar
		const int MinLen = Diff == 0 ? 5 : (Diff == 1 ? 4 : 3);
		const int MaxLen = Diff == 2 ? 6 : 7;
		const int UprightPercent = Diff == 0 ? 35 : (Diff == 1 ? 50 : 65);
		const int TrapPercent = Diff == 0 ? 0 : (Diff == 1 ? 30 : 60);
		bool Climbed = false;
		while(x < WallX)
		{
			// after a climb the next step down has to come soon, the partner is pulled from there
			int Len = Climbed ? MinLen : Rand(MinLen, MaxLen);
			Climbed = false;
			if(WallX - x - Len < 4)
				Len = WallX - x;
			const int BarX = x;
			for(int i = 0; i < Len; i++, x++)
			{
				Bar(x, y);
				for(int yy = y + 1; yy < Floor; yy++)
					Set(x, yy, TILE_FREEZE);
			}
			// a trap right below the bar, away from the cracks at its ends: do not pull the partner too high
			if(Teles && BarX > FirstX && Len >= 5 && y + 1 < TeleY && Rand(0, 99) < TrapPercent)
			{
				const int TrapLen = Rand(2, std::min(3, Len - 3));
				const int TrapX = BarX + Rand(1, Len - 1 - TrapLen);
				for(int i = 0; i < TrapLen; i++)
					SetTele(TrapX + i, y + 1, TILE_TELEINEVIL, Number);
			}
			if(x >= WallX)
				break;

			// Only a step down lets the player in front hook the partner forward through the crack,
			// so the stairs go down and climb back with a single upright bar once they reach the bottom.
			const int Dir = y < MaxY ? 1 : -1;
			const int Room = Dir > 0 ? MaxY - y : y - MinY;
			if(Room >= 3 && x + 5 < WallX && (Dir < 0 || Rand(0, 99) < UprightPercent))
			{
				const int Height = Dir > 0 ? Rand(3, std::min(Room - 1, 6)) : std::min(Room - 1, 4);
				Climbed = Dir < 0;
				// the cell at the corner stays on the side it belongs to: open when stepping down, sea when stepping up
				for(int yy = Dir > 0 ? y + 1 : y; yy < Floor; yy++)
					Set(x, yy, TILE_FREEZE);
				const int BarY0 = Dir > 0 ? y + 1 : y - Height;
				for(int yy = BarY0; yy < BarY0 + Height; yy++)
					Bar(x, yy);
				x++;
				y += Dir * (Height + 1);
			}
			else
				y += Dir;
		}

		// the sea floor, with teleporters back to the start of the stretch above it
		Fill(1, W - 2, Floor, Floor, TILE_SOLID);
		if(Teles)
		{
			for(int xx = 1; xx < WallX; xx++)
				if((xx < Gate || xx >= Gate + 3) && Course.m_vGame[Index(xx, TeleY)] == TILE_FREEZE)
					SetTele(xx, TeleY, TILE_TELEINEVIL, Number);
		}
		// the gate: a hole in the floor which only lets down, the partner thaws below it
		for(int xx = Gate; xx < Gate + 3; xx++)
		{
			Set(xx, Floor, TILE_FREEZE);
			Course.m_vFront[Index(xx, Floor)] = TILE_STOP;
			Course.m_vFrontFlags[Index(xx, Floor)] = ROTATION_180; // can not move up
		}
		for(int xx = Gate - 1; xx <= Gate + 3; xx++)
			Set(xx, Floor + 1, TILE_UNFREEZE);

		// the checkpoint of this stretch
		if(Teles)
		{
			if(k == 0)
			{
				Set(12, StartY - 2, TILE_UNFREEZE);
				SetTele(12, StartY - 2, TILE_TELEOUT, Number);
			}
			else
			{
				// a shelf in the drop: the partner waits there, and returns there from the teleporters
				const int ShelfY = std::min(StartY + 5, Floor - 2);
				Fill(1, 5, ShelfY, ShelfY, TILE_SOLID);
				SetTele(3, ShelfY - 2, TILE_TELEOUT, Number);
			}
		}

		Fill(WallX, WallX, y + 1, Floor, TILE_SOLID);
		if(!Last)
			Fill(ShaftX0, ShaftX1, y + 3, Floor, TILE_FREEZE);
		else
			Fill(ShaftX0, ShaftX1, Floor, Floor, TILE_AIR);
		PrevEndY = y;
	}

	// Finish room of the last stretch: the partner drops in on the finish side of a freeze pit,
	// the other player on the far side and has to be dragged through it.
	const int RoomY0 = LastFloor + 1;
	const int RoomY1 = H - 3;
	const int PitY = std::max(RoomY0, RoomY1 - 5);
	const int PitX = LastGate + 6;
	const bool Deep = Diff == 2;
	Fill(PitX, PitX + 6, RoomY0, PitY - 1, TILE_SOLID);
	Fill(PitX, PitX + 6, PitY, RoomY1, Deep ? TILE_DFREEZE : TILE_FREEZE);
	const auto Pillar = [&](int x, int y0, int y1) {
		for(int y = y0; y <= y1; y++)
			SetGlass(x, y);
	};
	if(Teles && Diff >= 1)
	{
		// two solid pillars in the middle, the only way past them is the teleporter
		const int Number = Settings.m_FirstTeleNumber + NumStretches;
		Pillar(PitX, PitY, RoomY1 - 2);
		Pillar(PitX + 2, PitY, RoomY1);
		Pillar(PitX + 3, PitY, RoomY1);
		Pillar(PitX + 5, PitY, RoomY1 - 2);
		SetTele(PitX + 4, PitY, TILE_TELEINEVIL, Number);
		SetTele(PitX + 1, PitY, TILE_TELEOUT, Number);
	}
	else
	{
		// a zigzag: below, above and below a pillar
		Pillar(PitX, PitY, RoomY1 - 2);
		Pillar(PitX + 3, PitY + 2, RoomY1);
		Pillar(PitX + 6, PitY, RoomY1 - 2);
	}
	// deep freeze is only taken off by deep unfreeze, right before the exit of the pit
	if(Deep)
	{
		for(int y = PitY; y <= RoomY1; y++)
		{
			Set(PitX - 1, y, TILE_UNFREEZE);
			Course.m_vFront[Index(PitX - 1, y)] = TILE_DUNFREEZE;
		}
	}
	Fill(6, 6, RoomY0, RoomY1, TILE_FINISH);
	return true;
}
