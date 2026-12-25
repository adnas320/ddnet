#include "drag_course.h"

#include <game/mapitems.h>

#include <algorithm>
#include <random>

namespace
{
	enum
	{
		PART_PLAIN = 0,
		PART_GRENADE,
		PART_LASER,
		PART_SHOTGUN,
		PART_DUO,
	};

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
		PIT_TELEPORT,
		PIT_WALL,
		PIT_ROOF,
		PIT_WINDOW,
		PIT_COMB,
		NUM_PITS,
	};

	constexpr int PART_SIZE = 50;
	constexpr int MAX_PARTS = 36;

	// how many parts the zone is split into along one side
	int PartsAlong(int Size)
	{
		return std::max(1, std::min((Size - 1 + PART_SIZE / 2) / PART_SIZE, (Size - 1) / 39));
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
		std::vector<SDragCheck> *m_pChecks = nullptr;
	};

	// The freeze pit in the finish room: the player who arrived first stands on the low x side,
	// the other one is behind the pit and has to be dragged to the column PitX - 1.
	void BuildFinishPit(CPart &Part, const SPartInfo &Info, int Variant, int PitX, int PitW, int RoomY0, int PitY, int RoomY1)
	{
		const bool Deep = Info.m_Difficulty == 2 && Part.Chance(60);
		const int Freeze = Deep ? TILE_DFREEZE : TILE_FREEZE;
		const int Right = PitX + PitW - 1;
		if(PitY > RoomY0)
			Part.Fill(PitX, Right, RoomY0, PitY - 1, TILE_SOLID);
		Part.Fill(PitX, Right, PitY, RoomY1, Freeze);
		switch(Variant)
		{
		case PIT_ZIGZAG:
		{
			// below and above pillars in turns
			bool Top = true;
			for(int x = PitX; x <= Right; x += 3, Top = !Top)
				Part.GlassFill(x, x, Top ? PitY : PitY + 2, Top ? RoomY1 - 2 : RoomY1);
			break;
		}
		case PIT_TELEPORT:
		{
			// two full pillars in the middle, the only way past them is the teleporter
			const int Number = (*Info.m_pNextNumber)++;
			const int Mid = PitX + PitW / 2;
			Part.GlassFill(PitX, PitX, PitY, RoomY1 - 2);
			Part.GlassFill(Mid - 1, Mid, PitY, RoomY1);
			Part.GlassFill(Right, Right, PitY, RoomY1 - 2);
			Part.Tele(Mid + 1, PitY, TILE_TELEINEVIL, Number);
			Part.Tele(Mid - 2, PitY, TILE_TELEOUT, Number);
			break;
		}
		case PIT_WALL:
		{
			// walls which have to be crossed over the top
			const int Mid = PitX + PitW / 2;
			Part.GlassFill(Mid, Mid, PitY + 2, RoomY1);
			if(PitW >= 9)
			{
				Part.GlassFill(PitX + 1, PitX + 1, PitY + 3, RoomY1);
				Part.GlassFill(Right - 1, Right - 1, PitY + 3, RoomY1);
			}
			break;
		}
		case PIT_ROOF:
		{
			// a low tunnel below a glass roof, the helper walks on top of it
			Part.Fill(PitX, Right, PitY, RoomY1 - 3, TILE_AIR);
			Part.GlassFill(PitX, Right, RoomY1 - 2, RoomY1 - 2);
			break;
		}
		case PIT_WINDOW:
		{
			// a thick wall with one window in it
			const int Mid = PitX + PitW / 2;
			Part.GlassFill(Mid - 1, Mid, PitY, RoomY1);
			const int WindowY = Part.Rand(PitY + 1, RoomY1 - 2);
			Part.Fill(Mid - 1, Mid, WindowY, WindowY + 1, Freeze);
			break;
		}
		default:
		{
			// teeth from below with a free gap above them
			for(int x = PitX + 1; x < Right; x += 2)
				Part.GlassFill(x, x, RoomY1 - Part.Rand(0, 2), RoomY1);
			break;
		}
		}
		if(Deep)
		{
			// deep freeze is only taken off by deep unfreeze, right before the exit of the pit
			for(int y = PitY; y <= RoomY1; y++)
			{
				Part.Set(PitX - 1, y, TILE_UNFREEZE);
				Part.Front(PitX - 1, y, TILE_DUNFREEZE, 0);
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

		const int RoomHeight = H >= 40 ? 8 : 6;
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
		const int PitY = std::max(RoomY0, RoomY1 - 5);
		const int PitX = LastGate + 5;
		int Variant = Part.Rand(0, NUM_PITS - 1);
		if(Variant == PIT_TELEPORT && !Teles)
			Variant = PIT_ZIGZAG;
		const int PitW = Part.Rand(7, 9); // the hook has to reach across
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
			Info.m_pChecks->push_back({Part.m_X0, Part.m_Y0, W, H, Part.GlobalX(PitX + PitW - 1), Part.m_Y0 + RoomY1,
				Part.GlobalX(PitX - 3), Part.m_Y0 + RoomY1,
				Tele ? Part.GlobalX(PitX + PitW / 2 - 2) : -1, Tele ? Part.m_Y0 + PitY : -1,
				Part.GlobalX(PitX - 1), Part.m_Y0 + RoomY0, Part.GlobalX(PitX - 1), Part.m_Y0 + RoomY1, 10 + Variant});
		}
	}

	// corridors below each other which are passed alone: freeze obstacles, partly with a weapon
	void BuildSoloPart(CPart &Part, const SPartInfo &Info, int Theme)
	{
		const int W = Part.m_W, H = Part.m_H;
		const int Diff = Info.m_Difficulty;
		const bool Flip = Part.Chance(50);
		Part.m_Mirror = false;
		Part.Border();

		const int NumCorridors = std::max(2, (H - 1) / 12);
		int Number = Info.m_EntryNumber;
		for(int c = 0; c < NumCorridors; c++)
		{
			Part.m_Mirror = Flip != ((c & 1) != 0);
			const bool Last = c == NumCorridors - 1;
			const int Top = 1 + (H - 1) * c / NumCorridors;
			const int Floor = (H - 1) * (c + 1) / NumCorridors;
			Part.Fill(1, W - 2, Floor, Floor, TILE_SOLID);
			if(c > 0)
				Number = (*Info.m_pNextNumber)++;
			// the checkpoint of this corridor
			Part.Set(2, Floor - 1, TILE_UNFREEZE);
			Part.Tele(2, Floor - 1, TILE_TELEOUT, Number);
			if(c == 0 && Theme != PART_PLAIN)
				Part.Set(4, Floor - 1, ENTITY_OFFSET + (Theme == PART_GRENADE ? ENTITY_WEAPON_GRENADE : (Theme == PART_LASER ? ENTITY_WEAPON_LASER : ENTITY_WEAPON_SHOTGUN)));

			// a freeze pool on the ground, falling into it leads back to the checkpoint
			const auto Pool = [&](int x0, int x1) {
				Part.Fill(x0, x1, Floor - 2, Floor - 1, TILE_FREEZE);
				for(int xx = x0; xx <= x1; xx++)
					Part.Tele(xx, Floor - 1, TILE_TELEINEVIL, Number);
			};
			const auto NoHookCeiling = [&](int x0, int x1) {
				Part.Fill(x0, x1, Top - 1, Top - 1, TILE_NOHOOK);
			};
			// a freeze field over the whole height with unfreeze behind it
			const auto Field = [&](int x0, int Width) {
				Part.Fill(x0, x0 + Width - 1, Top, Floor - 1, TILE_FREEZE);
				for(int xx = x0; xx < x0 + Width; xx++)
					Part.Tele(xx, Floor - 1, TILE_TELEINEVIL, Number);
				Part.Fill(x0 + Width, x0 + Width, Top, Floor - 1, TILE_UNFREEZE);
			};

			const int End = W - 9;
			int x = 8;
			int Prev = -1;
			// some corridors are almost empty
			const bool Empty = Part.Chance(15);
			while(x < End)
			{
				int Kind = Empty ? 5 : Part.Rand(0, 5);
				if(Kind == Prev)
					Kind = (Kind + 1) % 6;
				Prev = Kind;
				const int Space = End - x;
				int Used = 0;
				if(Kind == 5)
				{
					// open space with a few small things
					Used = std::min(Space, Part.Rand(6, 12));
					if(Used >= 4)
					{
						const int Fx = x + Part.Rand(1, Used - 3);
						const int Fy = Part.Rand(Top + 1, Floor - 5);
						Part.Fill(Fx, Fx + 1, Fy, Fy, TILE_FREEZE);
					}
				}
				else if(Kind == 4)
				{
					// freeze hanging from the ceiling, pass below it
					Used = std::min(Space, Part.Rand(2, 6));
					Part.Fill(x, x + Used - 1, Top, Floor - 4 - Part.Rand(0, 1), TILE_FREEZE);
				}
				else if(Kind == 3)
				{
					// glass blocks to jump over, freeze hanging above the gap between them
					Used = std::min(Space, 7);
					if(Used >= 7)
					{
						Part.GlassFill(x, x, Floor - Part.Rand(2, 3), Floor - 1);
						Part.GlassFill(x + 6, x + 6, Floor - Part.Rand(2, 3), Floor - 1);
						Part.Fill(x + 2, x + 4, Top, Top + 1, TILE_FREEZE);
						Pool(x + 2, x + 4);
					}
				}
				else if(Theme == PART_GRENADE && Kind < 2 && Space >= 10)
				{
					if(Kind == 0)
					{
						const int Width = Part.Rand(6 + Diff, std::min(9 + Diff, Space - 2));
						Field(x, Width);
						Used = Width + 1;
					}
					else
					{
						Used = std::min(Space, Part.Rand(13 + Diff, 17 + Diff));
						NoHookCeiling(x, x + Used - 1);
						Pool(x, x + Used - 1);
					}
				}
				else if(Theme == PART_SHOTGUN && Kind < 2 && Space >= 9)
				{
					if(Kind == 0)
					{
						const int Width = Part.Rand(4, std::min(5 + Diff, Space - 2));
						Field(x, Width);
						Used = Width + 1;
					}
					else
					{
						Used = std::min(Space, Part.Rand(9 + Diff, 12 + Diff));
						NoHookCeiling(x, x + Used - 1);
						Pool(x, x + Used - 1);
					}
				}
				else if(Theme == PART_LASER && Kind < 3)
				{
					// thin freeze curtains, unfreeze yourself after flying through
					Used = 1 + (Diff > 1 && Part.Chance(50) ? 1 : 0);
					Used = std::min(Used, Space);
					Part.Fill(x, x + Used - 1, Top, Floor - 1, TILE_FREEZE);
					for(int xx = x; xx < x + Used; xx++)
						Part.Tele(xx, Floor - 1, TILE_TELEINEVIL, Number);
					Used += std::min(Space - Used, 4);
				}
				else if(Kind == 1)
				{
					// a wide pool to swing over with the hook
					Used = std::min(Space, Part.Rand(8 + 2 * Diff, 11 + 2 * Diff));
					Pool(x, x + Used - 1);
				}
				else
				{
					Used = std::min(Space, Part.Rand(3 + Diff, 5 + Diff));
					Pool(x, x + Used - 1);
				}
				x += Used + Part.Rand(4, 6);
			}

			if(!Last)
			{
				// drop into the next corridor
				Part.Fill(W - 5, W - 2, Floor, Floor, TILE_AIR);
			}
			else
			{
				// take the weapons away and leave
				if(Theme != PART_PLAIN)
					Part.Set(W - 6, Floor - 1, ENTITY_OFFSET + ENTITY_ARMOR_1);
				for(int y = Top; y < Floor; y++)
					Part.Tele(W - 3, y, TILE_TELEINEVIL, Info.m_ExitNumber);
			}
		}
	}
}

int DragCourseTeleNumbers(int W, int H)
{
	int Columns, Rows;
	PartGrid(W, H, Columns, Rows);
	const int PartHeight = (H - 1) / Rows + 2;
	return Columns * Rows * (PartHeight / 12 + 3);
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
	if(pChecks)
		pChecks->clear();

	int Columns = 1, Rows = 1;
	if(Settings.m_Parts)
		PartGrid(W, H, Columns, Rows);
	const int NumParts = Columns * Rows;

	// which kind each part is: duo parts at both ends, solo parts with all themes in between
	std::vector<int> vKinds(NumParts, PART_DUO);
	int aThemes[4] = {PART_PLAIN, PART_GRENADE, PART_LASER, PART_SHOTGUN};
	std::shuffle(std::begin(aThemes), std::end(aThemes), Rng);
	int NumSolo = 0;
	for(int i = 1; i + 1 < NumParts; i++)
	{
		if(i % 2 == 1 || (vKinds[i - 1] == PART_DUO && std::uniform_int_distribution<int>(0, 2)(Rng) == 0))
			vKinds[i] = aThemes[NumSolo++ % 4];
	}

	int NextNumber = Settings.m_FirstTeleNumber;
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
		Info.m_pChecks = pChecks;
		if(vKinds[i] == PART_DUO)
			BuildDuoPart(Part, Info);
		else
			BuildSoloPart(Part, Info, vKinds[i]);
		EntryNumber = Info.m_ExitNumber;
	}
	return true;
}
