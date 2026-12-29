#include "drag_course.h"

#include "drag_pieces.h"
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
		STYLE_HANGING,
		STYLE_LEDGES,
		NUM_STYLES,
	};

	enum
	{
		PIT_ZIGZAG = 0,
		PIT_ZIGZAG_UP,
		PIT_TELEPORT,
		PIT_WINDOWS,
		PIT_WIDE,
		NUM_PITS,
	};

	enum
	{
		PART_DUO = -1,
		// solo parts which are generated
		PART_FLOORS = -2,
		PART_ISLANDS = -3,
		PART_SHAFTS = -4,
		// the weapon rooms of the example maps, they can not be generated
		NUM_ROOMS = 4,
		ROOM_WEAPONS = 3,
	};

	constexpr int MAX_PARTS = 36;
	// rock between the parts in which the corridors lie which join them
	constexpr int GUTTER = 5;
	// the drag under a see-through floor
	constexpr int STYLE_OVERHEAD = NUM_STYLES;
	constexpr int OVERHEAD_MIN_WIDTH = 40;
	constexpr int OVERHEAD_MIN_HEIGHT = 24;

	// how many parts the zone is split into along one side, every one is at least ROOM_SIZE long
	int PartsAlong(int Size)
	{
		return std::max(1, (Size - GUTTER) / (ROOM_SIZE + GUTTER));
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
		else if(Variant == PIT_WINDOWS)
		{
			// walls over the whole height with a window each, higher and lower in turns
			for(int i = 0; i < 3; i++)
			{
				const int x = PitX + 1 + 2 * i;
				const int Window = PitY + (i % 2 == 0 ? 1 : 2);
				Part.GlassFill(x, x, PitY, RoomY1);
				Part.Fill(x, x, Window, Window + 1, TILE_FREEZE);
			}
		}
		else if(Variant == PIT_WIDE)
		{
			// two thick walls, below the first one and above the second one
			Part.GlassFill(PitX + 1, PitX + 2, PitY, RoomY1 - 2);
			Part.GlassFill(PitX + 4, PitX + 5, PitY + 2, RoomY1);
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
			else if(Style == STYLE_HANGING || Style == STYLE_LEDGES)
			{
				// long enough for the things above or below them
				MinLen += 1;
				MaxLen += 1;
				UprightPercent /= 2;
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
				// blocks over the way with freeze below them: the one in front has to jump low
				if(Style == STYLE_HANGING && Inner && x < Gate && y - 6 > Top && Part.Chance(75))
				{
					const int Mid = BarX + Len / 2;
					Part.Fill(Mid - 1, Mid, Top, y - 6, TILE_SOLID);
					Part.Fill(Mid - 1, Mid, y - 5, y - 5, TILE_FREEZE);
				}
				// short ledges floating in the sea, the partner is swung over or below them
				if(Style == STYLE_LEDGES && Inner && x < Gate && y + 5 < TeleY - 3 && Part.Chance(80))
				{
					const int LedgeX = BarX + Part.Rand(1, Len - 3);
					Part.GlassFill(LedgeX, LedgeX + 1, y + 5, y + 5);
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

	// The frozen player lies on top of a see-through floor and is pulled along it by the one who walks below.
	// At the gate the frozen one falls through both floors into the finish room, the other one drops in at the
	// far end and is then dragged back through the freeze pit, like at the end of the stick parts.
	void BuildOverheadPart(CPart &Part, const SPartInfo &Info)
	{
		const int W = Part.m_W, H = Part.m_H;
		const bool Teles = Info.m_Teleports;
		const int Diff = Info.m_Difficulty;
		Part.m_Mirror = Part.Chance(50);
		Part.Border();

		const int RoomY0 = H - 8, RoomY1 = H - 2;
		const int Floor = H - 10; // of the walkway, two thick
		const int Lane = Floor - 6; // the see-through floor
		const int Gate = W - 25;
		const int Number = (*Info.m_pNextNumber)++;

		// rock above the lane and under the walkway
		Part.Fill(1, W - 2, 1, Lane - 5, TILE_SOLID);
		Part.Fill(1, W - 2, Floor, Floor + 1, TILE_SOLID);
		// the freeze lane over its floor, closed behind the gate
		Part.Fill(7, Gate + 2, Lane - 4, Lane - 1, TILE_FREEZE);
		Part.Fill(Gate + 3, W - 2, Lane - 4, Lane - 1, TILE_SOLID);
		Part.GlassFill(7, Gate - 1, Lane, Lane);
		Part.Fill(Gate + 3, W - 2, Lane, Lane, TILE_SOLID);
		// the start: the one walks right into the freeze, the other one drops at the left end
		Part.Fill(3, 6, Lane, Lane, TILE_SOLID);
		if(Info.m_First)
		{
			Part.Set(3, Lane - 1, ENTITY_OFFSET + ENTITY_SPAWN);
			Part.Set(4, Lane - 1, ENTITY_OFFSET + ENTITY_SPAWN);
			Part.Fill(6, 6, Lane - 4, Lane - 1, TILE_START);
			Part.Fill(6, 6, Lane + 1, Floor - 1, TILE_START);
		}
		else
		{
			Part.Set(4, Lane - 1, TILE_UNFREEZE);
			Part.Tele(4, Lane - 1, TILE_TELEOUT, Info.m_EntryNumber);
			Part.Set(5, Lane - 1, ENTITY_OFFSET + ENTITY_ARMOR_1);
		}

		// things which the one below has to get past while pulling
		int x = 11;
		int Kind = Part.Rand(0, 2);
		while(x < Gate - 5)
		{
			Kind = (Kind + Part.Rand(1, 2)) % 3;
			if(Kind == 0)
			{
				// a hole full of freeze in the walkway
				const int Width = Part.Rand(2, 3 + Diff);
				for(int i = 0; i < Width && x + i < Gate - 3; i++)
				{
					Part.Set(x + i, Floor, TILE_FREEZE);
					if(Teles)
						Part.Tele(x + i, Floor, TILE_TELEINEVIL, Number);
				}
				x += Width;
			}
			else if(Kind == 1)
			{
				// a low see-through wall to jump over
				Part.GlassFill(x, x, Floor - (Diff == 2 ? 2 : 1), Floor - 1);
				x++;
			}
			else
			{
				// freeze hanging into the walkway below a block of the lane floor
				Part.Glass(x, Lane + 1);
				Part.Set(x, Lane + 2, TILE_FREEZE);
				if(Teles)
					Part.Tele(x, Lane + 2, TILE_TELEINEVIL, Number);
				x++;
			}
			x += Part.Rand(5 - Diff / 2, 7 - Diff);
		}
		if(Teles)
			Part.Tele(8, Floor - 1, TILE_TELEOUT, Number);

		// the gate through both floors: only downwards
		for(int xx = Gate; xx < Gate + 3; xx++)
		{
			for(const int y : {Lane, Floor, Floor + 1})
			{
				Part.Set(xx, y, TILE_FREEZE);
				Part.Front(xx, y, TILE_STOP, ROTATION_180);
			}
		}
		for(int xx = Gate - 1; xx <= Gate + 3; xx++)
			Part.Set(xx, RoomY0, TILE_UNFREEZE);
		// the way down for the one who walked, at the far end
		Part.Fill(W - 6, W - 2, Floor, Floor + 1, TILE_AIR);

		const int PitX = Gate + 5;
		int Variant = Part.Rand(0, NUM_PITS - 1);
		if(Variant == PIT_TELEPORT && !Teles)
			Variant = PIT_ZIGZAG;
		const int PitW = Variant == PIT_TELEPORT ? 6 : 7;
		const int PitY = RoomY1 - (Variant == PIT_TELEPORT ? 5 : 4);
		BuildFinishPit(Part, Info, Variant, PitX, PitW, RoomY0, PitY, RoomY1);
		for(int y = RoomY0; y <= RoomY1; y++)
		{
			if(Info.m_Last)
				Part.Set(6, y, TILE_FINISH);
			else
				Part.Tele(6, y, TILE_TELEINEVIL, Info.m_ExitNumber);
		}
		if(Info.m_pChecks)
		{
			Info.m_pChecks->push_back({Part.m_X0, Part.m_Y0, W, H, Part.GlobalX(9), Part.m_Y0 + Lane - 1,
				Part.GlobalX(3), Part.m_Y0 + Floor - 1,
				Teles ? Part.GlobalX(8) : -1, Teles ? Part.m_Y0 + Floor - 1 : -1,
				std::min(Part.GlobalX(Gate - 1), Part.GlobalX(Gate + 3)), Part.m_Y0 + RoomY0,
				std::max(Part.GlobalX(Gate - 1), Part.GlobalX(Gate + 3)), Part.m_Y0 + RoomY0, STYLE_OVERHEAD});
		}
	}

	// ---------------------------------------------------------------- generated solo parts
	// New solo parts which are built from scratch: floors with freeze posts, pits and walls, seas of freeze
	// with small islands and shafts which are climbed up and down. Every freeze which one could get stuck in
	// teleports back to the last checkpoint.

	// a freeze tile which sends back to the checkpoint with the given number
	void Trap(CPart &Part, int x, int y, int Number)
	{
		Part.Set(x, y, TILE_FREEZE);
		Part.Tele(x, y, TILE_TELEINEVIL, Number);
	}

	// start line or arrival from the part before, and the number which leads back to the beginning
	int BuildSoloEntry(CPart &Part, const SPartInfo &Info, int Top, int Ground)
	{
		if(Info.m_First)
		{
			Part.Fill(4, 4, Top, Ground, TILE_START);
			Part.Set(1, Ground, ENTITY_OFFSET + ENTITY_SPAWN);
			Part.Set(2, Ground, ENTITY_OFFSET + ENTITY_SPAWN);
			const int Number = (*Info.m_pNextNumber)++;
			Part.Tele(3, Ground, TILE_TELEOUT, Number);
			return Number;
		}
		Part.Set(2, Ground, TILE_UNFREEZE);
		Part.Tele(2, Ground, TILE_TELEOUT, Info.m_EntryNumber);
		return Info.m_EntryNumber;
	}

	// the finish or the way into the next part
	void BuildSoloExit(CPart &Part, const SPartInfo &Info, int x, int Top, int Ground)
	{
		for(int y = Top; y <= Ground; y++)
		{
			if(Info.m_Last)
				Part.Set(x, y, TILE_FINISH);
			else
				Part.Tele(x, y, TILE_TELEINEVIL, Info.m_ExitNumber);
		}
	}

	void AddSoloCheck(const CPart &Part, const SPartInfo &Info, int StartX, int StartY, int GoalX0, int GoalY0, int GoalX1, int GoalY1, int Kind)
	{
		if(!Info.m_pChecks)
			return;
		Info.m_pChecks->push_back({Part.m_X0, Part.m_Y0, Part.m_W, Part.m_H, Part.GlobalX(StartX), Part.m_Y0 + StartY, Part.GlobalX(StartX), Part.m_Y0 + StartY, -1, -1,
			std::min(Part.GlobalX(GoalX0), Part.GlobalX(GoalX1)), Part.m_Y0 + GoalY0, std::max(Part.GlobalX(GoalX0), Part.GlobalX(GoalX1)), Part.m_Y0 + GoalY1, Kind});
	}

	// floors on top of each other, every second one runs the other way
	void BuildFloorsPart(CPart &Part, const SPartInfo &Info, bool Islands)
	{
		const int W = Part.m_W, H = Part.m_H;
		const int Diff = Info.m_Difficulty;
		const bool Flip = Part.Chance(50);
		Part.m_Mirror = false;
		Part.Border();

		const int NumFloors = std::clamp((H - 1) / 11, 1, 5);
		int Top = 1;
		for(int k = 0; k < NumFloors; k++)
		{
			Part.m_Mirror = Flip != ((k & 1) != 0);
			const bool Last = k == NumFloors - 1;
			const int FloorY = (H - 1) * (k + 1) / NumFloors;
			const int Ground = FloorY - 1; // where the tee stands
			const int Height = FloorY - Top;
			if(!Last)
			{
				Part.Fill(1, W - 2, FloorY, FloorY, TILE_SOLID);
				Part.Fill(W - 6, W - 2, FloorY, FloorY, TILE_AIR); // the way down
			}

			int Checkpoint;
			if(k == 0)
				Checkpoint = BuildSoloEntry(Part, Info, Top, Ground);
			else
			{
				Checkpoint = (*Info.m_pNextNumber)++;
				Part.Tele(3, Ground, TILE_TELEOUT, Checkpoint);
			}

			const int End = W - 9;
			if(Islands)
			{
				// the sea lies in the platform, on the lowest floor on top of the border
				const int Sea = Last ? Ground : FloorY;
				int x = 8;
				while(x <= End)
				{
					const int Gap = Part.Rand(3 + Diff, 5 + Diff * 2);
					for(int i = 0; i < Gap && x <= End; i++, x++)
						Trap(Part, x, Sea, Checkpoint);
					if(x > End)
						break;
					const int Width = Part.Rand(2, 4 - Diff / 2);
					const int Rise = Part.Rand(0, std::min(2, Height - 7));
					for(int i = 0; i < Width && x <= End; i++, x++)
						Part.Fill(x, x, Sea - Rise, Sea, TILE_SOLID);
					// a block to hook at above the next gap, on brutal with freeze below it
					if(Height >= 9 && x + 3 <= End && Part.Chance(70))
					{
						const int BlockY = Top + 1;
						Part.Fill(x + 1, x + 2, BlockY, BlockY, TILE_SOLID);
						if(Diff == 2 && Part.Chance(50))
							Trap(Part, x + 1, BlockY + 1, Checkpoint);
					}
				}
			}
			else
			{
				int x = 9;
				int Kind = Part.Rand(0, 4);
				while(x <= End)
				{
					Kind = (Kind + Part.Rand(1, 4)) % 5; // never the same obstacle twice in a row
					int Width = 1;
					if(Kind == 0)
					{
						// a post of freeze standing on the floor
						const int Tall = Part.Rand(1, 2 + Diff / 2);
						for(int i = 0; i < Tall; i++)
							Part.Set(x, Ground - i, TILE_FREEZE);
						Trap(Part, x, Ground, Checkpoint);
					}
					else if(Kind == 1)
					{
						// hanging from the ceiling, one has to stay low
						const int Clear = 4 - Diff / 2;
						Width = Part.Rand(1, 1 + Diff);
						for(int i = 0; i < Width && x + i <= End; i++)
						{
							for(int y = Top; y <= Ground - Clear; y++)
								Part.Set(x + i, y, TILE_FREEZE);
						}
					}
					else if(Kind == 2)
					{
						// a hole in the floor
						Width = Part.Rand(3 + Diff, 5 + Diff * 2);
						for(int i = 0; i < Width && x + i <= End; i++)
						{
							if(Last)
								Trap(Part, x + i, Ground, Checkpoint);
							else
								Trap(Part, x + i, FloorY, Checkpoint);
						}
					}
					else if(Kind == 3 && x + 8 <= End)
					{
						// a wide hole with a narrow pillar to land on in its middle
						Width = 8;
						const int Sea = Last ? Ground : FloorY;
						for(int i = 0; i < Width; i++)
							Trap(Part, x + i, Sea, Checkpoint);
						Part.Fill(x + 3, x + 4, Sea, Sea, TILE_SOLID);
						if(!Last)
							Part.Fill(x + 3, x + 4, FloorY, FloorY, TILE_SOLID);
					}
					else
					{
						// a wall which has to be jumped or hooked over, sometimes one can hook through it
						const int Tall = std::min(Part.Rand(3, 4 + Diff), Height - 4);
						const bool Glass = Part.Chance(35);
						for(int i = 0; i < Tall; i++)
						{
							if(Glass)
								Part.Glass(x, Ground - i);
							else
								Part.Set(x, Ground - i, TILE_SOLID);
						}
					}
					x += Width + Part.Rand(6 - Diff / 2, 8 - Diff);
				}
			}

			if(Last)
			{
				BuildSoloExit(Part, Info, W - 3, Top, Ground);
				AddSoloCheck(Part, Info, 3, Ground, W - 3, Top, W - 3, Ground, Islands ? 21 : 20);
			}
			else
				AddSoloCheck(Part, Info, 3, Ground, W - 6, FloorY, W - 2, FloorY + 3, Islands ? 21 : 20);
			Top = FloorY + 1;
		}
		Part.m_Mirror = false;
	}

	// shafts side by side, climbed up and down in turns
	void BuildShaftsPart(CPart &Part, const SPartInfo &Info)
	{
		const int W = Part.m_W, H = Part.m_H;
		const int Diff = Info.m_Difficulty;
		Part.m_Mirror = Part.Chance(50);
		Part.Border();

		const int NumShafts = std::clamp((W - 1) / 13, 2, 4);
		const int Ground = H - 2;
		for(int k = 1; k < NumShafts; k++)
		{
			const int WallX = (W - 1) * k / NumShafts;
			Part.Fill(WallX, WallX, 1, H - 2, TILE_SOLID);
			// the opening to the next shaft, at the top after going up and at the bottom after going down
			if(k % 2 == 1)
				Part.Fill(WallX, WallX, 1, 5, TILE_AIR);
			else
				Part.Fill(WallX, WallX, H - 6, H - 2, TILE_AIR);
		}

		for(int k = 0; k < NumShafts; k++)
		{
			const int X0 = (W - 1) * k / NumShafts + 1;
			const int X1 = (W - 1) * (k + 1) / NumShafts - 1;
			const int Width = X1 - X0 + 1;
			const bool Up = k % 2 == 0;
			const bool Last = k == NumShafts - 1;
			const int Ledge = std::max(3, Width / 2 - 1);

			// the checkpoint at the entry of the shaft
			int Checkpoint;
			const int EntryY = Up ? Ground : 5;
			if(k == 0)
				Checkpoint = BuildSoloEntry(Part, Info, 1, Ground);
			else
			{
				Checkpoint = (*Info.m_pNextNumber)++;
				if(!Up)
					Part.Fill(X0, X0 + Ledge - 1, 6, 6, TILE_SOLID);
				Part.Tele(X0 + 1, EntryY, TILE_TELEOUT, Checkpoint);
			}

			if(Up)
			{
				// ledges from both walls in turns, the highest one is below the opening
				const int Step = 4 + Diff / 2;
				bool Right = true;
				for(int y = 6; y <= Ground - 4; y += Step, Right = !Right)
				{
					const int LedgeX0 = Right ? X1 - Ledge + 1 : X0;
					Part.Fill(LedgeX0, LedgeX0 + Ledge - 1, y, y, TILE_SOLID);
					// freeze on the ledge at the wall, one has to land near its tip
					if(Diff > 0 && y > 6 && Part.Chance(30 + 30 * Diff))
					{
						const int TrapX = Right ? X1 : X0;
						Trap(Part, TrapX, y - 1, Checkpoint);
						if(Diff == 2)
							Trap(Part, Right ? X1 - 1 : X0 + 1, y - 1, Checkpoint);
					}
				}
			}
			else
			{
				// falling down past freeze which juts out of the walls in turns
				const int Step = 7 - Diff / 2;
				bool Right = true;
				for(int y = 11; y <= Ground - 6; y += Step, Right = !Right)
				{
					const int Length = std::min(Width - 3, Width / 2 + Part.Rand(-1, Diff));
					const int LedgeX0 = Right ? X1 - Length + 1 : X0;
					for(int x = LedgeX0; x < LedgeX0 + Length; x++)
						Trap(Part, x, y, Checkpoint);
					Part.Fill(LedgeX0, LedgeX0 + Length - 1, y + 1, y + 1, TILE_SOLID);
				}
			}

			if(Last)
			{
				const int ExitTop = Up ? 1 : H - 6;
				const int ExitGround = Up ? 5 : Ground;
				if(Up)
					Part.Fill(X0 + 1, X1, 6, 6, TILE_SOLID);
				BuildSoloExit(Part, Info, X1, ExitTop, ExitGround);
				AddSoloCheck(Part, Info, k == 0 ? 3 : X0 + 1, EntryY, X1, ExitTop, X1, ExitGround, 22);
			}
			else
				AddSoloCheck(Part, Info, k == 0 ? 3 : X0 + 1, EntryY, X1 + 2, Up ? 1 : H - 6, X1 + 3, Up ? 5 : Ground, 22);
		}
		Part.m_Mirror = false;
	}

	// ---------------------------------------------------------------- corridors between the parts

	struct SRect
	{
		int m_X0, m_Y0, m_X1, m_Y1;
	};

	// Joins the way out of a part with the way into the next one through the rock between the parts, three
	// tiles wide. Returns false if there is no free way, then the teleporter stays.
	bool BuildCorridor(SDragCourse &Course, int W, int H, const std::vector<SRect> &vParts, std::vector<char> &vTaken, int From, int ExitNumber)
	{
		// where the teleporter of the way out and its counterpart in the next part are
		const SRect &A = vParts[From], &B = vParts[From + 1];
		const auto Inside = [](const SRect &Rect, int x, int y) { return x >= Rect.m_X0 && x <= Rect.m_X1 && y >= Rect.m_Y0 && y <= Rect.m_Y1; };
		int ExitX = -1, ExitY = -1, EntryX = -1, EntryY = -1;
		for(int y = 0; y < H; y++)
		{
			for(int x = 0; x < W; x++)
			{
				const size_t i = (size_t)y * W + x;
				if(Course.m_vTeleNumber[i] != ExitNumber)
					continue;
				if(Course.m_vTeleType[i] == TILE_TELEINEVIL && Inside(A, x, y))
				{
					ExitX = x;
					ExitY = std::max(ExitY, y);
				}
				else if(Course.m_vTeleType[i] == TILE_TELEOUT && Inside(B, x, y))
				{
					EntryX = x;
					EntryY = y;
				}
			}
		}
		if(ExitX < 0 || EntryX < 0)
			return false;

		// both ways leave through the nearer side wall of their part
		const int ExitDir = ExitX - A.m_X0 < A.m_X1 - ExitX ? -1 : 1;
		const int EntryDir = EntryX - B.m_X0 < B.m_X1 - EntryX ? -1 : 1;
		const int ExitSide = ExitDir < 0 ? A.m_X0 : A.m_X1;
		const int EntrySide = EntryDir < 0 ? B.m_X0 : B.m_X1;
		const int Start = (ExitY - 1) * W + ExitSide + 2 * ExitDir;
		const int Goal = (EntryY - 1) * W + EntrySide + 2 * EntryDir;

		// the middle of the corridor needs a free square of three around it
		const auto Free = [&](int x, int y) {
			if(x < 2 || y < 2 || x >= W - 2 || y >= H - 2)
				return false;
			for(int yy = y - 1; yy <= y + 1; yy++)
				for(int xx = x - 1; xx <= x + 1; xx++)
					if(vTaken[(size_t)yy * W + xx])
						return false;
			return true;
		};
		if(!Free(Start % W, Start / W) || !Free(Goal % W, Goal / W))
			return false;
		std::vector<int> vFrom((size_t)W * H, -1);
		std::vector<int> vQueue = {Start};
		vFrom[Start] = Start;
		for(size_t Head = 0; Head < vQueue.size() && vFrom[Goal] < 0; Head++)
		{
			const int Cell = vQueue[Head];
			const int x = Cell % W, y = Cell / W;
			// sideways and downwards first, climbing is the slow way
			const int aaNext[4][2] = {{x + 1, y}, {x - 1, y}, {x, y + 1}, {x, y - 1}};
			for(const auto &aNext : aaNext)
			{
				const int Next = aNext[1] * W + aNext[0];
				if(Free(aNext[0], aNext[1]) && vFrom[Next] < 0)
				{
					vFrom[Next] = Cell;
					vQueue.push_back(Next);
				}
			}
		}
		if(vFrom[Goal] < 0)
			return false;

		const auto Clear = [&](int x, int y) {
			const size_t i = (size_t)y * W + x;
			Course.m_vGame[i] = TILE_AIR;
			Course.m_vFront[i] = TILE_AIR;
			Course.m_vFrontFlags[i] = 0;
			Course.m_vTeleType[i] = 0;
			Course.m_vTeleNumber[i] = 0;
		};
		std::vector<int> vPath;
		for(int Cell = Goal;; Cell = vFrom[Cell])
		{
			vPath.push_back(Cell);
			if(Cell == Start)
				break;
		}
		for(const int Cell : vPath)
			for(int dy = -1; dy <= 1; dy++)
				for(int dx = -1; dx <= 1; dx++)
					Clear(Cell % W + dx, Cell / W + dy);
		// a wall stays between two corridors
		for(const int Cell : vPath)
			for(int y = std::max(0, Cell / W - 2); y <= std::min(H - 1, Cell / W + 2); y++)
				for(int x = std::max(0, Cell % W - 2); x <= std::min(W - 1, Cell % W + 2); x++)
					vTaken[(size_t)y * W + x] = 1;

		// the openings: the teleporter of the way out goes, and the walls open at floor height
		for(int y = A.m_Y0; y <= A.m_Y1; y++)
		{
			const size_t i = (size_t)y * W + ExitX;
			if(Course.m_vTeleType[i] == TILE_TELEINEVIL && Course.m_vTeleNumber[i] == ExitNumber)
				Clear(ExitX, y);
		}
		for(int y = ExitY - 2; y <= ExitY; y++)
			for(int x = std::min(ExitX, ExitSide); x <= std::max(ExitX, ExitSide); x++)
				Clear(x, y);
		// the arrival tile and the things behind it stay
		for(int y = EntryY - 2; y <= EntryY; y++)
			for(int x = std::min(EntrySide, EntryX + EntryDir); x <= std::max(EntrySide, EntryX + EntryDir); x++)
				Clear(x, y);
		return true;
	}

	// Copies a hand made part with its walls, possibly mirrored. Its start, spawns and finish are only
	// kept at the ends of the course, everywhere else they become the teleporters between the parts.
	void BuildPiece(CPart &Part, const SPartInfo &Info, const SPieceTile *pTiles, size_t NumTiles, int Width, int Height)
	{
		Part.m_Mirror = false;
		Part.Fill(0, Part.m_W - 1, 0, Part.m_H - 1, TILE_SOLID);
		Part.Fill(1, Width - 2, 1, Height - 2, TILE_AIR);

		const int PartWidth = Part.m_W, PartHeight = Part.m_H;
		Part.m_W = Width;
		Part.m_H = Height;
		Part.m_Mirror = Part.Chance(50);

		// the numbers of the example map are replaced by unused ones
		int aTeleNumbers[256] = {0};
		int aSwitchNumbers[256] = {0};
		bool Entered = false;
		for(size_t i = 0; i < NumTiles; i++)
		{
			const SPieceTile &Tile = pTiles[i];
			int Game = Tile.m_Game;
			int Front = Tile.m_Front;
			if(!Info.m_First && Game == TILE_START)
				Game = TILE_AIR;
			if(!Info.m_First && Front == TILE_START)
				Front = TILE_AIR;
			const bool Exit = !Info.m_Last && (Game == TILE_FINISH || Front == TILE_FINISH);
			const bool Spawn = !Info.m_First && Game == ENTITY_OFFSET + ENTITY_SPAWN;
			if(Exit)
			{
				Game = Game == TILE_FINISH ? TILE_AIR : Game;
				Front = Front == TILE_FINISH ? TILE_AIR : Front;
			}
			if(Spawn)
			{
				// the partner arrives here without the weapons of the part before
				Game = Entered ? TILE_AIR : ENTITY_OFFSET + ENTITY_ARMOR_1;
			}

			Part.Set(Tile.m_X, Tile.m_Y, Game);
			if(Front)
			{
				int Flags = Tile.m_FrontFlags;
				// a stopper to the left becomes one to the right
				if(Part.m_Mirror && Front == TILE_STOP && (Flags == ROTATION_90 || Flags == ROTATION_270))
					Flags ^= ROTATION_90 ^ ROTATION_270;
				Part.Front(Tile.m_X, Tile.m_Y, Front, Flags);
			}
			if(Tile.m_TeleType)
			{
				int &Number = aTeleNumbers[Tile.m_TeleNumber];
				if(Number == 0)
					Number = (*Info.m_pNextNumber)++;
				Part.Tele(Tile.m_X, Tile.m_Y, Tile.m_TeleType, Number);
			}
			if(Exit)
				Part.Tele(Tile.m_X, Tile.m_Y, TILE_TELEINEVIL, Info.m_ExitNumber);
			if(Spawn && !Entered)
			{
				Part.Tele(Tile.m_X, Tile.m_Y, TILE_TELEOUT, Info.m_EntryNumber);
				Entered = true;
			}
			if(Tile.m_SwitchType)
			{
				int &Number = aSwitchNumbers[Tile.m_SwitchNumber];
				if(Number == 0)
					Number = (*Info.m_pNextSwitch)++;
				Part.Switch(Tile.m_X, Tile.m_Y, Tile.m_SwitchType, Number, Tile.m_SwitchFlags, Tile.m_SwitchDelay);
			}
		}
		Part.m_W = PartWidth;
		Part.m_H = PartHeight;
	}

	// one of the hand made solo rooms, possibly mirrored
	void BuildSoloPart(CPart &Part, const SPartInfo &Info, int Room)
	{
		if(Room == ROOM_WEAPONS)
		{
			BuildPiece(Part, Info, s_aWeaponsPiece, std::size(s_aWeaponsPiece), WEAPONS_PIECE_WIDTH, WEAPONS_PIECE_HEIGHT);
			return;
		}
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
	// the parts are smaller than this because of the rock between them, so this stays an upper bound
	const int PartWidth = (W - 1) / Columns + 2;
	const int PartHeight = (H - 1) / Rows + 2;
	// every part needs one to lead on and one per checkpoint
	return Columns * Rows * (std::max(PartHeight / 11, std::min(PartWidth / 13, 4)) + 2) + 8;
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

	// which kind each part is: duo parts at both ends, solo parts in every second one in between
	std::vector<int> vKinds(NumParts, PART_DUO);
	std::vector<int> vSolo;
	for(int i = 1; i + 1 < NumParts; i += 2)
		vSolo.push_back(i);
	int aStyles[3] = {PART_FLOORS, PART_ISLANDS, PART_SHAFTS};
	std::shuffle(std::begin(aStyles), std::end(aStyles), Rng);
	for(size_t i = 0; i < vSolo.size(); i++)
		vKinds[vSolo[i]] = aStyles[i % 3];
	// one of them can be a weapon room, if there are others and the parts are about its size
	const int Gutter = NumParts > 1 ? GUTTER : 0;
	const int PartW = NumParts > 1 ? (W - Gutter) / Columns - Gutter : W;
	const int PartH = NumParts > 1 ? (H - Gutter) / Rows - Gutter : H;
	const bool RoomsFit = PartW >= ROOM_SIZE && PartW <= ROOM_SIZE + 10 && PartH >= ROOM_SIZE && PartH <= ROOM_SIZE + 12;
	if(RoomsFit && vSolo.size() >= 2)
		vKinds[vSolo[Rng() % vSolo.size()]] = Rng() % NUM_ROOMS;

	int NextNumber = Settings.m_FirstTeleNumber;
	int NextSwitch = Settings.m_FirstSwitchNumber;
	int EntryNumber = 0;
	std::vector<SRect> vRects;
	std::vector<int> vExits;
	for(int i = 0; i < NumParts; i++)
	{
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
		EntryNumber = Info.m_ExitNumber;

		// the parts are passed row by row in turns, neighbouring parts share their walls
		const int Row = i / Columns;
		const int Column = (Row % 2 == 0) ? i % Columns : Columns - 1 - i % Columns;
		int X0 = 0, X1 = W - 1, Y0 = 0, Y1 = H - 1;
		if(NumParts > 1)
		{
			X0 = Gutter + (W - Gutter) * Column / Columns;
			X1 = (W - Gutter) * (Column + 1) / Columns - 1;
			Y0 = Gutter + (H - Gutter) * Row / Rows;
			Y1 = (H - Gutter) * (Row + 1) / Rows - 1;
		}
		vRects.push_back({X0, Y0, X1, Y1});
		vExits.push_back(Info.m_ExitNumber);
		CPart Part(Course, W, Rng, X0, Y0, X1 - X0 + 1, Y1 - Y0 + 1);
		// duo parts are sticks or the drag under the see-through floor
		if(vKinds[i] == PART_DUO && Part.m_W >= OVERHEAD_MIN_WIDTH && Part.m_H >= OVERHEAD_MIN_HEIGHT && Part.Chance(45))
			BuildOverheadPart(Part, Info);
		else if(vKinds[i] == PART_DUO)
			BuildDuoPart(Part, Info);
		else if(vKinds[i] == PART_FLOORS)
			BuildFloorsPart(Part, Info, false);
		else if(vKinds[i] == PART_ISLANDS)
			BuildFloorsPart(Part, Info, true);
		else if(vKinds[i] == PART_SHAFTS)
			BuildShaftsPart(Part, Info);
		else
			BuildSoloPart(Part, Info, vKinds[i]);
	}

	// rock between the parts, with the corridors which join them
	if(NumParts > 1)
	{
		std::vector<char> vTaken(Size, 0);
		for(const SRect &Rect : vRects)
			for(int y = Rect.m_Y0; y <= Rect.m_Y1; y++)
				std::fill_n(vTaken.begin() + (size_t)y * W + Rect.m_X0, Rect.m_X1 - Rect.m_X0 + 1, 1);
		for(size_t i = 0; i < Size; i++)
			if(!vTaken[i])
				Course.m_vGame[i] = TILE_SOLID;
		for(int i = 0; i + 1 < NumParts; i++)
			BuildCorridor(Course, W, H, vRects, vTaken, i, vExits[i]);
	}

	// checkpoints which no trap leads to are removed again
	bool aUsed[256] = {false};
	for(size_t i = 0; i < Size; i++)
	{
		if(Course.m_vTeleType[i] && Course.m_vTeleType[i] != TILE_TELEOUT)
			aUsed[Course.m_vTeleNumber[i]] = true;
	}
	for(size_t i = 0; i < Size; i++)
	{
		if(Course.m_vTeleType[i] == TILE_TELEOUT && !aUsed[Course.m_vTeleNumber[i]])
		{
			Course.m_vTeleType[i] = 0;
			Course.m_vTeleNumber[i] = 0;
		}
	}
	return true;
}
