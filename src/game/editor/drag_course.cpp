#include "drag_course.h"

#include <game/mapitems.h>

#include <algorithm>
#include <random>

bool BuildDragCourse(int W, int H, int Difficulty, unsigned Seed, std::vector<unsigned char> &vTiles)
{
	if(W < DRAG_COURSE_MIN_WIDTH || H < DRAG_COURSE_MIN_HEIGHT)
		return false;

	std::mt19937 Rng(Seed);
	const auto Rand = [&](int Min, int Max) {
		return std::uniform_int_distribution<int>(Min, std::max(Min, Max))(Rng);
	};
	const int Diff = std::clamp(Difficulty, 0, 2);

	vTiles.assign((size_t)W * H, TILE_AIR);
	// every second stretch runs to the left, it is built mirrored
	bool Mirror = false;
	const auto Set = [&](int x, int y, int Tile) {
		vTiles[(size_t)y * W + (Mirror ? W - 1 - x : x)] = Tile;
	};
	const auto Fill = [&](int x0, int x1, int y0, int y1, int Tile) {
		for(int y = y0; y <= y1; y++)
			for(int x = x0; x <= x1; x++)
				Set(x, y, Tile);
	};

	// outer border
	Fill(0, 0, 0, H - 1, TILE_NOHOOK);
	Fill(W - 1, W - 1, 0, H - 1, TILE_NOHOOK);
	Fill(0, W - 1, 0, 1, TILE_NOHOOK);
	Fill(0, W - 1, H - 2, H - 1, TILE_NOHOOK);

	// stretches on top of each other, the finish room below them
	const int NumStretches = std::clamp((H - 11) / 16, 1, 8);
	const int Band = (H - 2 - 9) / NumStretches;
	const int WallX = W - 7; // the wall which separates the sea from the drop at the end of a stretch
	const int ShaftX0 = W - 6, ShaftX1 = W - 2;

	int PrevEndY = 0;
	int LastFloor = 0;
	for(int k = 0; k < NumStretches; k++)
	{
		Mirror = (k & 1) != 0;
		const bool Last = k == NumStretches - 1;
		const int Top = 2 + k * Band;
		const int Floor = Top + Band - 1;
		const int MinY = std::max(Top + 5, Floor - 10); // not higher, or the hook does not reach the sea floor
		const int MaxY = Floor - 4;
		LastFloor = Floor;

		int y = Rand(MinY, MinY + 1); // start high, the stairs mostly go down
		int x;
		if(k == 0)
		{
			// start platform, then a hole through which the partner gets below the bars
			Fill(1, 7, y, Floor - 1, TILE_NOHOOK);
			Fill(8, 10, y + 1, Floor - 1, TILE_FREEZE);
			Fill(4, 4, Top, y - 1, TILE_START);
			Set(2, y - 1, ENTITY_OFFSET + ENTITY_SPAWN);
			x = 11;
		}
		else
		{
			// the wall between the drop of the previous stretch and the new one, the old partner lies below it
			Fill(6, 6, PrevEndY + 1, y - 1, TILE_NOHOOK);
			Fill(1, 6, y, Floor - 1, TILE_FREEZE);
			Fill(1, 5, PrevEndY + 3, y - 1, TILE_FREEZE);
			x = 7;
		}

		// the sticks: flat bars, joined at their corners by a single step or by an upright bar
		const int MinLen = Diff == 0 ? 5 : (Diff == 1 ? 4 : 3);
		const int MaxLen = Diff == 2 ? 6 : 7;
		const int UprightPercent = Diff == 0 ? 35 : (Diff == 1 ? 50 : 65);
		bool Climbed = false;
		while(x < WallX)
		{
			// after a climb the next step down has to come soon, the partner is pulled from there
			int Len = Climbed ? MinLen : Rand(MinLen, MaxLen);
			Climbed = false;
			if(WallX - x - Len < 4)
				Len = WallX - x;
			for(int i = 0; i < Len; i++, x++)
			{
				Set(x, y, TILE_NOHOOK);
				for(int yy = y + 1; yy < Floor; yy++)
					Set(x, yy, TILE_FREEZE);
			}
			if(x >= WallX)
				break;

			// Only a step down lets the player in front hook the partner forward through the crack,
			// so the stairs go down and climb back with a single upright bar once they reach the bottom.
			const int Dir = y < MaxY ? 1 : -1;
			const int Room = Dir > 0 ? MaxY - y : y - MinY;
			if(Room >= 4 && x + 5 < WallX && (Dir < 0 || Rand(0, 99) < UprightPercent))
			{
				const int Size = Dir > 0 ? Rand(3, std::min(Room - 1, 6)) : std::min(Room - 1, 4);
				Climbed = Dir < 0;
				// the cell at the corner stays on the side it belongs to: open when stepping down, sea when stepping up
				for(int yy = Dir > 0 ? y + 1 : y; yy < Floor; yy++)
					Set(x, yy, TILE_FREEZE);
				const int BarY0 = Dir > 0 ? y + 1 : y - Size;
				for(int yy = BarY0; yy < BarY0 + Size; yy++)
					Set(x, yy, TILE_NOHOOK);
				x++;
				y += Dir * (Size + 1);
			}
			else
				y += Dir;
		}

		// the sea floor with the unfreeze gate through which the partner drops into the next stretch
		Fill(1, W - 2, Floor, Floor, TILE_NOHOOK);
		Fill(WallX - 4, WallX - 1, Floor, Floor, TILE_UNFREEZE);
		Fill(WallX, WallX, y + 1, Floor, TILE_NOHOOK);
		if(!Last)
			Fill(ShaftX0, ShaftX1, y + 3, Floor, TILE_FREEZE);
		else
			Fill(ShaftX0, ShaftX1, Floor, Floor, TILE_AIR);
		PrevEndY = y;
	}

	// finish room: both players walk through the finish line
	Mirror = false;
	Fill(W / 2, W / 2, LastFloor + 1, H - 3, TILE_FINISH);
	return true;
}
