#include "drag_course.h"

#include "drag_rooms.h"

#include <game/mapitems.h>

#include <algorithm>
#include <random>

namespace
{
	enum
	{
		STYLE_STAIRS = 0,
		STYLE_TEETH,
		STYLE_FLATS,
		STYLE_OBSTACLES,
		NUM_STYLES,
	};

	enum
	{
		PIT_ZIGZAG = 0,
		PIT_ZIGZAG_UP,
		PIT_TELEPORT,
		NUM_PITS,
	};

	enum
	{
		PART_DUO = -1,
		NUM_ROOMS = 3,
	};

	constexpr int MAX_PARTS = 36;

	// how many parts the zone is split into along one side, every one is at least ROOM_SIZE long
	int PartsAlong(int Size)
	{
		return std::max(1, (Size - 1) / (ROOM_SIZE - 1));
	}

	void PartGrid(int W, int H, int &Columns, int &Rows)
	{
		Columns = PartsAlong(W);
		Rows = PartsAlong(H);
		while(Columns * Rows > MAX_PARTS)
			(Columns > Rows ? Columns : Rows)--;
	}

	// the rectangle of one part, coordinates are local to it and can be mirrored
	class CPart
	{
		SDragCourse &m_Course;
		int m_Width;

	public:
		std::mt19937 &m_Rng;
		int m_X0, m_Y0, m_W, m_H;
		bool m_Mirror = false;

		CPart(SDragCourse &Course, int Width, std::mt19937 &Rng, int X0, int Y0, int W, int H) :
			m_Course(Course), m_Width(Width), m_Rng(Rng), m_X0(X0), m_Y0(Y0), m_W(W), m_H(H)
		{
		}

		int Rand(int Min, int Max) { return std::uniform_int_distribution<int>(Min, std::max(Min, Max))(m_Rng); }
		bool Chance(int Percent) { return Rand(0, 99) < Percent; }
		int GlobalX(int x) const { return m_X0 + (m_Mirror ? m_W - 1 - x : x); }
		size_t Index(int x, int y) const { return (size_t)(m_Y0 + y) * m_Width + GlobalX(x); }
		int Game(int x, int y) const { return m_Course.m_vGame[Index(x, y)]; }

		void Set(int x, int y, int Tile)
		{
			const size_t i = Index(x, y);
			m_Course.m_vGame[i] = Tile;
			m_Course.m_vFront[i] = TILE_AIR;
			m_Course.m_vFrontFlags[i] = 0;
			m_Course.m_vTeleType[i] = 0;
			m_Course.m_vTeleNumber[i] = 0;
		}
		void Fill(int x0, int x1, int y0, int y1, int Tile)
		{
			for(int y = y0; y <= y1; y++)
				for(int x = x0; x <= x1; x++)
					Set(x, y, Tile);
		}
		// a wall which the hook passes through, but not the player
		void Glass(int x, int y)
		{
			Set(x, y, TILE_NOHOOK);
			m_Course.m_vFront[Index(x, y)] = TILE_THROUGH_CUT;
		}
		void GlassFill(int x0, int x1, int y0, int y1)
		{
			for(int y = y0; y <= y1; y++)
				for(int x = x0; x <= x1; x++)
					Glass(x, y);
		}
		void Switch(int x, int y, int Type, int Number, int Flags, int Delay)
		{
			const size_t i = Index(x, y);
			m_Course.m_vSwitchType[i] = Type;
			m_Course.m_vSwitchNumber[i] = Number;
			m_Course.m_vSwitchFlags[i] = Flags;
			m_Course.m_vSwitchDelay[i] = Delay;
		}
		void Front(int x, int y, int Tile, int Flags)
		{
			m_Course.m_vFront[Index(x, y)] = Tile;
			m_Course.m_vFrontFlags[Index(x, y)] = Flags;
		}
		void Tele(int x, int y, int Type, int Number)
		{
			const size_t i = Index(x, y);
			m_Course.m_vTeleType[i] = Type;
			m_Course.m_vTeleNumber[i] = Number;
		}
		void Border()
		{
			Fill(0, 0, 0, m_H - 1, TILE_SOLID);
			Fill(m_W - 1, m_W - 1, 0, m_H - 1, TILE_SOLID);
			Fill(0, m_W - 1, 0, 0, TILE_SOLID);
			Fill(0, m_W - 1, m_H - 1, m_H - 1, TILE_SOLID);
		}
	};

	struct SPartInfo
	{
		bool m_First = false;
		bool m_Last = false;
		int m_EntryNumber = 0; // teleporter which leads here, unused in the first part
		int m_ExitNumber = 0; // teleporter to the next part, unused in the last part
		int m_Difficulty = 0;
		bool m_Teleports = true;
		int *m_pNextNumber = nullptr;
		int *m_pNextSwitch = nullptr;
		std::vector<SDragCheck> *m_pChecks = nullptr;
	};

	// The freeze pit in the finish room, shaped like the ones of the example map: the player who arrived first
	// stands on the low x side, the other one is behind the pit and has to be dragged to the column PitX - 1.
	void BuildFinishPit(CPart &Part, const SPartInfo &Info, int Variant, int PitX, int PitW, int RoomY0, int PitY, int RoomY1)
	{
		const int Right = PitX + PitW - 1;
		if(PitY > RoomY0)
			Part.Fill(PitX, Right, RoomY0, PitY - 1, TILE_SOLID);
		Part.Fill(PitX, Right, PitY, RoomY1, TILE_FREEZE);
		if(Variant == PIT_TELEPORT)
		{
			// two full pillars in the middle, the only way past them is the teleporter
			const int Number = (*Info.m_pNextNumber)++;
			Part.GlassFill(PitX, PitX, PitY, RoomY1 - 2);
			Part.GlassFill(PitX + 2, PitX + 3, PitY, RoomY1);
			Part.GlassFill(PitX + 5, PitX + 5, PitY, RoomY1 - 2);
			Part.Tele(PitX + 4, PitY, TILE_TELEINEVIL, Number);
			Part.Tele(PitX + 1, PitY, TILE_TELEOUT, Number);
		}
		else
		{
			// below and above the three pillars in turns
			const bool Up = Variant == PIT_ZIGZAG_UP;
			for(int i = 0; i < 3; i++)
			{
				const bool FromTop = (i % 2 == 0) != Up;
				Part.GlassFill(PitX + 3 * i, PitX + 3 * i, FromTop ? PitY : PitY + 2, FromTop ? RoomY1 - 2 : RoomY1);
			}
		}
	}

	// stretches on top of each other, every second one runs the other way, the finish room below them
	void BuildDuoPart(CPart &Part, const SPartInfo &Info)
	{
		const int W = Part.m_W, H = Part.m_H;
		const int Diff = Info.m_Difficulty;
		const bool Teles = Info.m_Teleports;
		const bool Flip = Part.Chance(50);
		Part.m_Mirror = false;
		Part.Border();

		const int RoomHeight = 7;
		const int NumStretches = std::max(1, (H - 2 - RoomHeight) / 18);
		const int Rows = H - 2 - RoomHeight;
		const int WallX = W - 7; // the wall which separates the sea from the drop at the end of a stretch
		const int ShaftX0 = W - 6, ShaftX1 = W - 2;

		int PrevEndY = 0;
		int LastFloor = 0;
		int LastGate = 0;
		int Style = Part.Rand(0, NUM_STYLES - 1);
		int Top = 1;
		for(int k = 0; k < NumStretches; k++)
		{
			Part.m_Mirror = Flip != ((k & 1) != 0);
			const bool Last = k == NumStretches - 1;
			// the heights differ a bit from stretch to stretch
			const int Wanted = 1 + Rows * (k + 1) / NumStretches;
			const int Floor = Last ? 1 + Rows : Wanted + Part.Rand(-2, 2);
			const int MinY = Teles ? Top + 5 : std::max(Top + 5, Floor - 10); // without checkpoints the hook has to reach the sea floor
			const int MaxY = std::max(Teles ? std::min(Floor - 8, MinY + Part.Rand(4, 10)) : Floor - 4, MinY + 2);
			const int TeleY = Floor - 1;
			// the gate of the last stretch is further away, the finish pit lies between it and the drop
			const int Gate = Last ? WallX - 18 : WallX - 3;
			const int Number = (*Info.m_pNextNumber)++;
			const int GlassPercent = Diff == 0 ? 25 : (Diff == 1 ? 50 : 80);
			const bool Glass = Part.Chance(GlassPercent);
			Style = (Style + Part.Rand(1, NUM_STYLES - 1)) % NUM_STYLES; // never the same style twice in a row
			const auto Bar = [&](int x, int y) {
				if(Glass)
					Part.Glass(x, y);
				else
					Part.Set(x, y, TILE_SOLID);
			};
			LastFloor = Floor;
			LastGate = Gate;

			int y = std::min(Part.Rand(MinY, MinY + 1), MaxY); // start high, the stairs mostly go down
			const int StartY = y;
			int x;
			if(k == 0)
			{
				// start platform, then a hole through which the partner gets below the bars
				Part.Fill(1, 7, y, Floor - 1, TILE_SOLID);
				Part.Fill(8, 10, y, Floor - 1, TILE_FREEZE);
				if(Info.m_First)
				{
					Part.Fill(4, 4, Top, y - 1, TILE_START);
					Part.Set(1, y - 1, ENTITY_OFFSET + ENTITY_SPAWN);
					Part.Set(2, y - 1, ENTITY_OFFSET + ENTITY_SPAWN);
				}
				else
				{
					Part.Set(2, y - 1, TILE_UNFREEZE);
					Part.Tele(2, y - 1, TILE_TELEOUT, Info.m_EntryNumber);
					// weapons of a solo part would make the dragging pointless
					Part.Set(3, y - 1, ENTITY_OFFSET + ENTITY_ARMOR_1);
				}
				x = 11;
			}
			else
			{
				// the wall between the drop of the previous stretch and the new one, the old partner waits below it
				Part.Fill(6, 6, PrevEndY + 1, y - 1, TILE_SOLID);
				Part.Fill(1, 6, y, Floor - 1, TILE_FREEZE);
				Part.Fill(1, 5, PrevEndY + 3, y - 1, TILE_FREEZE);
				x = 7;
			}
			const int FirstX = x;

			// the sticks: flat bars, joined at their corners by a single step or by an upright bar
			int MinLen = Diff == 0 ? 5 : (Diff == 1 ? 4 : 3);
			int MaxLen = Diff == 2 ? 6 : 7;
			int UprightPercent = Diff == 0 ? 35 : (Diff == 1 ? 50 : 65);
			int TrapPercent = Diff == 0 ? 0 : (Diff == 1 ? 25 : 55);
			if(Style == STYLE_TEETH)
			{
				MaxLen = MinLen + 1;
				UprightPercent = 90;
			}
			else if(Style == STYLE_FLATS)
			{
				MinLen += 2;
				MaxLen += 3;
				UprightPercent = 10;
				TrapPercent += Diff == 0 ? 0 : 25;
			}
			bool Climbed = false;
			while(x < WallX)
			{
				// after a climb the next step down has to come soon, the partner is pulled from there
				int Len = Climbed ? MinLen : Part.Rand(MinLen, MaxLen);
				Climbed = false;
				if(WallX - x - Len < 4)
					Len = WallX - x;
				const int BarX = x;
				for(int i = 0; i < Len; i++, x++)
				{
					Bar(x, y);
					for(int yy = y + 1; yy < Floor; yy++)
						Part.Set(x, yy, TILE_FREEZE);
				}
				const bool Inner = BarX > FirstX && Len >= 5 && x < WallX;
				// a trap right below the bar, away from the cracks at its ends: do not pull the partner too high
				if(Teles && Inner && y + 1 < TeleY && Part.Chance(TrapPercent))
				{
					const int TrapLen = Part.Rand(2, std::min(3, Len - 3));
					const int TrapX = BarX + Part.Rand(1, Len - 1 - TrapLen);
					for(int i = 0; i < TrapLen; i++)
						Part.Tele(TrapX + i, y + 1, TILE_TELEINEVIL, Number);
				}
				else if(Style == STYLE_OBSTACLES && Inner && x < Gate && Part.Chance(70))
				{
					// things in the sea which the partner has to be swung over or below
					const int Mid = BarX + Len / 2;
					const int Height = Part.Rand(1, 2);
					if(Teles && Diff > 0 && y + 4 < TeleY - 2 && Part.Chance(40))
						Part.Tele(Mid, y + 4, TILE_TELEINEVIL, Number);
					else if(TeleY - Height - (y + 1) >= 4)
						Part.GlassFill(Mid, Mid, TeleY - Height, TeleY - 1);
				}
				if(x >= WallX)
					break;

				// Only a step down lets the player in front hook the partner forward through the crack,
				// so the stairs go down and climb back with a single upright bar once they reach the bottom.
				const int Dir = y < MaxY ? 1 : -1;
				const int Room = Dir > 0 ? MaxY - y : y - MinY;
				if(Room >= 3 && x + 5 < WallX && (Dir < 0 || Part.Chance(UprightPercent)))
				{
					const int Height = Dir > 0 ? Part.Rand(3, std::min(Room - 1, 6)) : std::min(Room - 1, 4);
					Climbed = Dir < 0;
					// the cell at the corner stays on the side it belongs to: open when stepping down, sea when stepping up
					for(int yy = Dir > 0 ? y + 1 : y; yy < Floor; yy++)
						Part.Set(x, yy, TILE_FREEZE);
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
			Part.Fill(1, W - 2, Floor, Floor, TILE_SOLID);
			if(Teles)
			{
				for(int xx = 1; xx < WallX; xx++)
					if((xx < Gate || xx >= Gate + 3) && Part.Game(xx, TeleY) == TILE_FREEZE)
						Part.Tele(xx, TeleY, TILE_TELEINEVIL, Number);
			}
			// the gate: a hole in the floor which only lets down, the partner thaws below it
			for(int xx = Gate; xx < Gate + 3; xx++)
			{
				Part.Set(xx, Floor, TILE_FREEZE);
				Part.Front(xx, Floor, TILE_STOP, ROTATION_180); // can not move up
			}
			for(int xx = Gate - 1; xx <= Gate + 3; xx++)
				Part.Set(xx, Floor + 1, TILE_UNFREEZE);

			// the checkpoint of this stretch
			int OutX = -1, OutY = -1;
			int ShelfY = -1;
			if(Teles)
			{
				if(k == 0)
				{
					OutX = 12;
					OutY = StartY - 2;
					Part.Set(OutX, OutY, TILE_UNFREEZE);
				}
				else
				{
					// a shelf in the drop: the partner waits there, and returns there from the teleporters
					ShelfY = std::min(StartY + 5, Floor - 2);
					Part.Fill(1, 5, ShelfY, ShelfY, TILE_SOLID);
					OutX = 3;
					OutY = ShelfY - 2;
				}
				Part.Tele(OutX, OutY, TILE_TELEOUT, Number);
			}

			Part.Fill(WallX, WallX, y + 1, Floor, TILE_SOLID);
			if(!Last)
				Part.Fill(ShaftX0, ShaftX1, y + 3, Floor, TILE_FREEZE);
			else
				Part.Fill(ShaftX0, ShaftX1, Floor, Floor, TILE_AIR);

			if(Info.m_pChecks)
			{
				const int PlayerX = k == 0 ? 9 : 3;
				const int PlayerY = k == 0 ? StartY + 1 : (ShelfY >= 0 ? ShelfY - 1 : Floor - 1);
				Info.m_pChecks->push_back({Part.m_X0, Part.m_Y0, W, H, Part.GlobalX(PlayerX), Part.m_Y0 + PlayerY,
					Part.GlobalX(k == 0 ? 3 : 8), Part.m_Y0 + Top + 1,
					OutX < 0 ? -1 : Part.GlobalX(OutX), OutY < 0 ? -1 : Part.m_Y0 + OutY,
					std::min(Part.GlobalX(Gate - 1), Part.GlobalX(Gate + 3)), Part.m_Y0 + Floor + 1,
					std::max(Part.GlobalX(Gate - 1), Part.GlobalX(Gate + 3)), Part.m_Y0 + Floor + 1, Style});
			}
			PrevEndY = y;
			Top = Floor + 1;
		}

		// Finish room of the last stretch: the partner drops in on the exit side of a freeze pit,
		// the other player on the far side and has to be dragged through it.
		const int RoomY0 = LastFloor + 1;
		const int RoomY1 = H - 2;
		const int PitX = LastGate + 5;
		int Variant = Part.Rand(0, NUM_PITS - 1);
		if(Variant == PIT_TELEPORT && !Teles)
			Variant = PIT_ZIGZAG;
		const int PitW = Variant == PIT_TELEPORT ? 6 : 7;
		const int PitY = RoomY1 - (Variant == PIT_TELEPORT ? 5 : 4);
		BuildFinishPit(Part, Info, Variant, PitX, PitW, RoomY0, PitY, RoomY1);
		if(Info.m_Last)
			Part.Fill(6, 6, RoomY0, RoomY1, TILE_FINISH);
		else
		{
			for(int y = RoomY0; y <= RoomY1; y++)
				Part.Tele(6, y, TILE_TELEINEVIL, Info.m_ExitNumber);
		}
		if(Info.m_pChecks)
		{
			const bool Tele = Variant == PIT_TELEPORT;
			// the frozen player lies on the far side of the pit, or on top of its last pillar
			Info.m_pChecks->push_back({Part.m_X0, Part.m_Y0, W, H, Part.GlobalX(PitX + PitW - 1), Part.m_Y0 + (Variant == PIT_ZIGZAG_UP ? PitY : RoomY1),
				Part.GlobalX(PitX - 3), Part.m_Y0 + RoomY1,
				Tele ? Part.GlobalX(PitX + PitW / 2 - 2) : -1, Tele ? Part.m_Y0 + PitY : -1,
				Part.GlobalX(PitX - 1), Part.m_Y0 + RoomY0, Part.GlobalX(PitX - 1), Part.m_Y0 + RoomY1, 10 + Variant});
		}
	}

	// one of the hand made solo rooms, possibly mirrored
	void BuildSoloPart(CPart &Part, const SPartInfo &Info, int Room)
	{
		const SRoomTile *pTiles = Room == 0 ? s_aGrenadeRoom : (Room == 1 ? s_aLaserRoom : s_aShotgunRoom);
		const int NumTiles = Room == 0 ? std::size(s_aGrenadeRoom) : (Room == 1 ? std::size(s_aLaserRoom) : std::size(s_aShotgunRoom));
		// a part which is a bit larger than the room is rock around it
		Part.m_Mirror = false;
		Part.Fill(0, Part.m_W - 1, 0, Part.m_H - 1, TILE_SOLID);
		Part.Fill(1, ROOM_SIZE - 2, 1, ROOM_SIZE - 2, TILE_AIR);

		const int Width = Part.m_W, Height = Part.m_H;
		Part.m_W = ROOM_SIZE;
		Part.m_H = ROOM_SIZE;
		Part.m_Mirror = Part.Chance(50);
		const int Switch = (*Info.m_pNextSwitch)++;
		for(int i = 0; i < NumTiles; i++)
		{
			const SRoomTile &Tile = pTiles[i];
			Part.Set(Tile.m_X, Tile.m_Y, Tile.m_Game);
			if(Tile.m_Front)
			{
				int Flags = Tile.m_FrontFlags;
				// a stopper to the left becomes one to the right
				if(Part.m_Mirror && Tile.m_Front == TILE_STOP && (Flags == ROTATION_90 || Flags == ROTATION_270))
					Flags ^= ROTATION_90 ^ ROTATION_270;
				Part.Front(Tile.m_X, Tile.m_Y, Tile.m_Front, Flags);
			}
			if(Tile.m_TeleType)
				Part.Tele(Tile.m_X, Tile.m_Y, Tile.m_TeleType, Tile.m_TeleRole == 3 ? Info.m_ExitNumber : Info.m_EntryNumber);
			if(Tile.m_SwitchType)
				Part.Switch(Tile.m_X, Tile.m_Y, Tile.m_SwitchType, Switch, Tile.m_SwitchFlags, Tile.m_SwitchDelay);
		}
		Part.m_W = Width;
		Part.m_H = Height;
	}
}

int DragCourseTeleNumbers(int W, int H)
{
	int Columns, Rows;
	PartGrid(W, H, Columns, Rows);
	const int PartHeight = (H - 1) / Rows + 2;
	return Columns * Rows * (PartHeight / 18 + 3);
}

bool BuildDragCourse(int W, int H, const SDragCourseSettings &Settings, SDragCourse &Course, std::vector<SDragCheck> *pChecks)
{
	if(W < DRAG_COURSE_MIN_WIDTH || H < DRAG_COURSE_MIN_HEIGHT)
		return false;

	std::mt19937 Rng(Settings.m_Seed);
	const size_t Size = (size_t)W * H;
	Course.m_vGame.assign(Size, TILE_AIR);
	Course.m_vFront.assign(Size, TILE_AIR);
	Course.m_vFrontFlags.assign(Size, 0);
	Course.m_vTeleType.assign(Size, 0);
	Course.m_vTeleNumber.assign(Size, 0);
	Course.m_vSwitchType.assign(Size, 0);
	Course.m_vSwitchNumber.assign(Size, 0);
	Course.m_vSwitchFlags.assign(Size, 0);
	Course.m_vSwitchDelay.assign(Size, 0);
	if(pChecks)
		pChecks->clear();

	int Columns = 1, Rows = 1;
	if(Settings.m_Parts)
		PartGrid(W, H, Columns, Rows);
	const int NumParts = Columns * Rows;

	// which kind each part is: duo parts at both ends, the solo rooms in turns in between.
	// A room is only used when the part is about its size.
	std::vector<int> vKinds(NumParts, PART_DUO);
	int aRooms[NUM_ROOMS] = {0, 1, 2};
	std::shuffle(std::begin(aRooms), std::end(aRooms), Rng);
	const bool RoomsFit = (W - 1) / Columns + 1 <= ROOM_SIZE + 10 && (H - 1) / Rows + 1 <= ROOM_SIZE + 12 &&
			      (W - 1) / Columns + 1 >= ROOM_SIZE && (H - 1) / Rows + 1 >= ROOM_SIZE;
	int NumSolo = 0;
	for(int i = 1; i + 1 < NumParts && RoomsFit; i++)
	{
		if(i % 2 == 1)
			vKinds[i] = aRooms[NumSolo++ % NUM_ROOMS];
	}

	int NextNumber = Settings.m_FirstTeleNumber;
	int NextSwitch = Settings.m_FirstSwitchNumber;
	int EntryNumber = 0;
	for(int i = 0; i < NumParts; i++)
	{
		// the parts are passed row by row in turns, neighbouring parts share their walls
		const int Row = i / Columns;
		const int Column = (Row % 2 == 0) ? i % Columns : Columns - 1 - i % Columns;
		const int X0 = (W - 1) * Column / Columns, X1 = (W - 1) * (Column + 1) / Columns;
		const int Y0 = (H - 1) * Row / Rows, Y1 = (H - 1) * (Row + 1) / Rows;
		CPart Part(Course, W, Rng, X0, Y0, X1 - X0 + 1, Y1 - Y0 + 1);

		SPartInfo Info;
		Info.m_First = i == 0;
		Info.m_Last = i == NumParts - 1;
		Info.m_EntryNumber = EntryNumber;
		Info.m_ExitNumber = Info.m_Last ? 0 : NextNumber++;
		Info.m_Difficulty = std::clamp(Settings.m_Difficulty, 0, 2);
		Info.m_Teleports = Settings.m_Teleports;
		Info.m_pNextNumber = &NextNumber;
		Info.m_pNextSwitch = &NextSwitch;
		Info.m_pChecks = pChecks;
		if(vKinds[i] == PART_DUO)
			BuildDuoPart(Part, Info);
		else
			BuildSoloPart(Part, Info, vKinds[i]);
		EntryNumber = Info.m_ExitNumber;
	}
	return true;
}
