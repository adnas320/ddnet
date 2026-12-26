#include "editor.h"
#include "drag_course.h"
#include "editor_actions.h"

#include <engine/keys.h>

#include <game/client/gameclient.h>
#include <game/mapitems.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <iterator>
#include <queue>
#include <random>

void CEditor::FillGameTiles(EGameTileOp FillTile) const
{
	std::shared_ptr<CLayerTiles> pTileLayer = std::static_pointer_cast<CLayerTiles>(Map()->SelectedLayerType(0, LAYERTYPE_TILES));
	if(pTileLayer)
		pTileLayer->FillGameTiles(FillTile);
}

bool CEditor::CanFillGameTiles() const
{
	std::shared_ptr<CLayerTiles> pTileLayer = std::static_pointer_cast<CLayerTiles>(Map()->SelectedLayerType(0, LAYERTYPE_TILES));
	if(pTileLayer)
		return pTileLayer->CanFillGameTiles();
	return false;
}

// Generates a DDRace course in a zone of the game layer. The course runs from a start room (spawn and
// start line) to a finish room (finish line) and is built from sections: open chambers with platforms,
// fields of blocks, zigzag walls, freeze floors, freeze pits, vertical shafts, hook sections with
// stalactites, staircases, narrow freeze tunnels and (optionally) teleporter parts. Difficulty and
// block style (1x1 or 3x3) change sizes, freeze density and which sections are used.
void CEditor::GenerateGameplay(int X0, int Y0, int X1, int Y1, int Stage)
{
	std::shared_ptr<CLayerTiles> pGameLayer = Map()->m_pGameLayer;
	if(!pGameLayer || !Map()->m_pGameGroup)
		return;

	// clip to the layer
	X0 = std::max(X0, 0);
	Y0 = std::max(Y0, 0);
	X1 = std::min(X1, pGameLayer->m_Width - 1);
	Y1 = std::min(Y1, pGameLayer->m_Height - 1);
	const int W = X1 - X0 + 1;
	const int H = Y1 - Y0 + 1;
	if(W < 32 || H < 16)
	{
		ShowFileDialogError("The zone is too small. It has to be at least 32 x 16 tiles.");
		return;
	}

	if(m_GeneratorCracks)
	{
		// two player course out of sticks: built directly by its own generator, no search is needed
		std::shared_ptr<CLayerTele> pCourseTele = Map()->m_pTeleLayer;
		std::shared_ptr<CLayerFront> pCourseFront = Map()->m_pFrontLayer;
		SDragCourseSettings Settings;
		Settings.m_Difficulty = m_GeneratorDifficulty;
		Settings.m_Seed = m_GeneratorSeed++ * 2654435761u + (unsigned)std::chrono::steady_clock::now().time_since_epoch().count();
		// teleporters and front tiles need layers which cover the zone
		const bool TeleFits = !pCourseTele || (pCourseTele->m_Width > X1 && pCourseTele->m_Height > Y1);
		Settings.m_Teleports = m_GeneratorTeleports && TeleFits;
		Settings.m_Parts = TeleFits;
		if(pCourseFront && (pCourseFront->m_Width <= X1 || pCourseFront->m_Height <= Y1))
		{
			ShowFileDialogError("The front layer is smaller than the zone.");
			return;
		}
		// numbers which the rest of the map does not use yet
		if(pCourseTele)
		{
			for(int y = 0; y < pCourseTele->m_Height; y++)
			{
				for(int x = 0; x < pCourseTele->m_Width; x++)
				{
					if(x >= X0 && x <= X1 && y >= Y0 && y <= Y1)
						continue;
					const CTeleTile &Tele = pCourseTele->m_pTeleTile[(size_t)y * pCourseTele->m_Width + x];
					if(Tele.m_Type != 0)
						Settings.m_FirstTeleNumber = std::max(Settings.m_FirstTeleNumber, Tele.m_Number + 1);
				}
			}
		}
		std::shared_ptr<CLayerSwitch> pCourseSwitch = Map()->m_pSwitchLayer;
		if(pCourseSwitch && (pCourseSwitch->m_Width <= X1 || pCourseSwitch->m_Height <= Y1))
		{
			ShowFileDialogError("The switch layer is smaller than the zone.");
			return;
		}
		if(pCourseSwitch)
		{
			for(int y = 0; y < pCourseSwitch->m_Height; y++)
			{
				for(int x = 0; x < pCourseSwitch->m_Width; x++)
				{
					if(x >= X0 && x <= X1 && y >= Y0 && y <= Y1)
						continue;
					const CSwitchTile &Switch = pCourseSwitch->m_pSwitchTile[(size_t)y * pCourseSwitch->m_Width + x];
					if(Switch.m_Type != 0)
						Settings.m_FirstSwitchNumber = std::max(Settings.m_FirstSwitchNumber, Switch.m_Number + 1);
				}
			}
		}
		// a course has at most a few switches per part
		if(Settings.m_FirstSwitchNumber > 200)
		{
			ShowFileDialogError("The map already uses too many switch numbers.");
			return;
		}
		if(Settings.m_FirstTeleNumber + DragCourseTeleNumbers(W, H) > 255)
		{
			ShowFileDialogError("The map already uses too many teleporter numbers.");
			return;
		}

		SDragCourse Course;
		if(!BuildDragCourse(W, H, Settings, Course))
		{
			ShowFileDialogError("The zone is too small for the drag course. It has to be at least 40 x 24 tiles.");
			return;
		}

		SGeneratorJob &Job = m_GeneratorJob;
		Job = SGeneratorJob();
		Job.m_Running = true;
		Job.m_X0 = X0;
		Job.m_Y0 = Y0;
		Job.m_W = W;
		Job.m_H = H;
		Job.m_vTile = std::move(Course.m_vGame);
		Job.m_vTeleType = std::move(Course.m_vTeleType);
		Job.m_vTeleNum = std::move(Course.m_vTeleNumber);
		Job.m_vFront = std::move(Course.m_vFront);
		Job.m_vFrontFlags = std::move(Course.m_vFrontFlags);
		Job.m_GameGroupIndex = std::find(Map()->m_vpGroups.begin(), Map()->m_vpGroups.end(), Map()->m_pGameGroup) - Map()->m_vpGroups.begin();

		const auto AddLayer = [&](const std::shared_ptr<CLayer> &pLayer) {
			Map()->m_pGameGroup->AddLayer(pLayer);
			Job.m_vpActions.push_back(std::make_shared<CEditorActionAddLayer>(Map(), Job.m_GameGroupIndex, (int)Map()->m_pGameGroup->m_vpLayers.size() - 1));
		};
		if(!pCourseFront)
		{
			pCourseFront = std::make_shared<CLayerFront>(Map(), pGameLayer->m_Width, pGameLayer->m_Height);
			Map()->MakeFrontLayer(pCourseFront);
			AddLayer(pCourseFront);
		}
		Job.m_pFrontLayer = pCourseFront;
		const bool HasTeles = std::any_of(Job.m_vTeleType.begin(), Job.m_vTeleType.end(), [](unsigned char Type) { return Type != 0; });
		if(!pCourseTele && HasTeles)
		{
			pCourseTele = std::make_shared<CLayerTele>(Map(), pGameLayer->m_Width, pGameLayer->m_Height);
			Map()->MakeTeleLayer(pCourseTele);
			AddLayer(pCourseTele);
		}
		// old teleporters inside the zone are removed
		if(pCourseTele && pCourseTele->m_Width > X1 && pCourseTele->m_Height > Y1)
			Job.m_pTeleLayer = pCourseTele;
		const bool HasSwitches = std::any_of(Course.m_vSwitchType.begin(), Course.m_vSwitchType.end(), [](unsigned char Type) { return Type != 0; });
		if(!pCourseSwitch && HasSwitches)
		{
			pCourseSwitch = std::make_shared<CLayerSwitch>(Map(), pGameLayer->m_Width, pGameLayer->m_Height);
			Map()->MakeSwitchLayer(pCourseSwitch);
			AddLayer(pCourseSwitch);
		}
		Job.m_pSwitchLayer = pCourseSwitch;
		if(pCourseSwitch)
		{
			Job.m_vSwitch.resize((size_t)W * H);
			for(size_t i = 0; i < Job.m_vSwitch.size(); i++)
				Job.m_vSwitch[i] = {Course.m_vSwitchNumber[i], Course.m_vSwitchType[i], Course.m_vSwitchFlags[i], Course.m_vSwitchDelay[i]};
		}

		Job.m_Duration = std::clamp((float)W * (float)H * 0.0015f, 2.0f, 8.0f);
		return;
	}

	if(Stage == 0)
	{
		// start the search: it runs over several seconds, a few candidates per frame, and cannot be skipped
		SGeneratorSearch &Search = m_GeneratorSearch;
		Search = SGeneratorSearch();
		Search.m_Active = true;
		Search.m_X0 = X0;
		Search.m_Y0 = Y0;
		Search.m_X1 = X1;
		Search.m_Y1 = Y1;
		const float aBudget[3] = {1.5f, 60.0f, 300.0f};
		Search.m_Budget = aBudget[std::clamp(m_GeneratorThink, 0, 2)];
		// the wall thickness of the existing map: the most common length of rock between two open tiles
		int aRuns[5] = {0, 0, 0, 0, 0};
		const int LW = pGameLayer->m_Width, LH = pGameLayer->m_Height;
		const auto IsRockAt = [&](int xx, int yy) {
			const int Tile = pGameLayer->m_pTiles[(size_t)yy * LW + xx].m_Index;
			return Tile == TILE_SOLID || Tile == TILE_NOHOOK;
		};
		const auto InZone = [&](int xx, int yy) { return xx >= X0 && xx <= X1 && yy >= Y0 && yy <= Y1; };
		for(int Dir = 0; Dir < 2; Dir++)
		{
			const int Outer = Dir == 0 ? LH : LW, Inner = Dir == 0 ? LW : LH;
			for(int a = 0; a < Outer; a += 2)
			{
				int Run = 0;
				for(int b = 0; b < Inner; b++)
				{
					const int xx = Dir == 0 ? b : a, yy = Dir == 0 ? a : b;
					if(!InZone(xx, yy) && IsRockAt(xx, yy))
						Run++;
					else
					{
						if(Run >= 1 && Run <= 4 && b - Run - 1 >= 0 && !InZone(xx, yy))
						{
							const int px = Dir == 0 ? b - Run - 1 : a, py = Dir == 0 ? a : b - Run - 1;
							if(!IsRockAt(px, py) && !IsRockAt(xx, yy))
								aRuns[Run]++;
						}
						Run = 0;
					}
				}
			}
		}
		int Best = 1;
		for(int Thick = 2; Thick <= 3; Thick++)
			if(aRuns[Thick] > aRuns[Best])
				Best = Thick;
		Search.m_DetectedThickness = aRuns[1] + aRuns[2] + aRuns[3] + aRuns[4] >= 12 ? Best : 0;
		return;
	}

	std::mt19937 Rng(m_GeneratorSeed++ * 2654435761u + (unsigned)std::chrono::steady_clock::now().time_since_epoch().count());
	const auto Rand = [&](int Min, int Max) {
		if(Max < Min)
			Max = Min;
		return std::uniform_int_distribution<int>(Min, Max)(Rng);
	};

	// ---- settings ----
	const int Diff = std::clamp(m_GeneratorDifficulty, 0, 2); // 0 novice, 1 moderate, 2 brutal
	const int DetectedThickness = m_GeneratorSearch.m_DetectedThickness;
	const bool MixThickness = m_GeneratorStyle == 1 && DetectedThickness == 0; // 3x3 mostly, with strips between
	const int BaseB = DetectedThickness > 0 ? DetectedThickness : (m_GeneratorStyle == 1 ? 3 : 1);
	int B = BaseB; // thickness of blocks and walls
	// the halls use the whole height of the zone: tall zones get tall halls
	const int Avail0 = std::max(10, H - 6);
	const int aHMin[3] = {std::max(12, Avail0 * 40 / 100), std::max(8, Avail0 * 30 / 100), 6};
	const int aHMax[3] = {std::max(20, Avail0 * 90 / 100), std::max(14, Avail0 * 70 / 100), std::min(12, std::max(8, Avail0 * 40 / 100))};

	// teleporters are only possible when the tele layer (if there is one) covers the zone
	std::shared_ptr<CLayerTele> pTeleLayer = Map()->m_pTeleLayer;
	const int FlyLevel = std::clamp(m_GeneratorFlyLevel, 0, 2), DuoLevel = std::clamp(m_GeneratorDuoLevel, 0, 2);
	const bool Fly = FlyLevel > 0;
	const bool Duo = DuoLevel > 0;
	const bool Part = m_GeneratorPart;

	// a part has to fit in: the rows where the neighbours on the left and on the right are open are read from the map
	// and the share of unhookable and hookable rock around the zone sets the style
	int PartEntryC = H / 2 - 3, PartEntryF = H / 2 + 2, PartExitC = H / 2 - 3, PartExitF = H / 2 + 2;
	int HookPercent = Diff == 0 ? 35 : (Diff == 1 ? 20 : 12);
	{
		const auto TileAt = [&](int xx, int yy) -> int {
			if(xx < 0 || yy < 0 || xx >= pGameLayer->m_Width || yy >= pGameLayer->m_Height)
				return -1;
			return pGameLayer->m_pTiles[(size_t)yy * pGameLayer->m_Width + xx].m_Index;
		};
		const auto FindRun = [&](int Column, int &C, int &F) {
			int BestStart = -1, BestLen = 0, Start = -1;
			for(int yy = Y0; yy <= Y1 + 1; yy++)
			{
				const bool Air = yy <= Y1 && TileAt(Column, yy) == TILE_AIR;
				if(Air && Start < 0)
					Start = yy;
				if(!Air && Start >= 0)
				{
					if(yy - Start > BestLen)
					{
						BestLen = yy - Start;
						BestStart = Start;
					}
					Start = -1;
				}
			}
			if(BestStart >= 0 && BestLen >= 3)
			{
				C = BestStart - Y0;
				F = std::min(H - 3, BestStart - Y0 + std::max(BestLen, 5) - 1);
				C = std::max(2, std::min(C, H - 8));
				F = std::max(F, C + 4);
			}
		};
		if(Part)
		{
			FindRun(X0 - 1, PartEntryC, PartEntryF);
			FindRun(X1 + 1, PartExitC, PartExitF);
			PartEntryF = std::min(PartEntryF, H - 3);
			PartExitF = std::min(PartExitF, H - 3);
			int Solid = 0, NoHook = 0;
			for(int Band = 1; Band <= 8; Band++)
				for(int yy = Y0; yy <= Y1; yy += 2)
					for(const int Column : {X0 - Band, X1 + Band})
					{
						const int Tile = TileAt(Column, yy);
						Solid += Tile == TILE_SOLID;
						NoHook += Tile == TILE_NOHOOK;
					}
			if(Solid + NoHook > 20)
				HookPercent = std::clamp(100 * Solid / (Solid + NoHook), 3, 95);
		}
	}
	bool Teleports = m_GeneratorTeleports && W >= 64;
	if(pTeleLayer && (pTeleLayer->m_Width <= X1 || pTeleLayer->m_Height <= Y1))
		Teleports = false;
	int TeleBase = 1;
	if(pTeleLayer)
		TeleBase = std::clamp(pTeleLayer->FindNextFreeNumber(false), 1, 240);

	// With more thinking time several complete candidates are built and the best one is kept: it has to be
	// connected from the spawn to the finish and is rated by variety.
	std::vector<unsigned char> &vOutBuf = m_GeneratorSearch.m_vBuf;
	std::vector<unsigned char> &vOutTeleType = m_GeneratorSearch.m_vTeleType;
	std::vector<unsigned char> &vOutTeleNum = m_GeneratorSearch.m_vTeleNum;
	float &BestScore = m_GeneratorSearch.m_BestScore;
	const int Attempts = Stage == 1 ? 1 : 0;
	for(int Attempt = 0; Attempt < Attempts; Attempt++)
	{
	unsigned CurrentSeed = 0;
	// ---- local buffers, everything starts as solid ----
	enum
	{
		T_AIR = TILE_AIR,
		T_SOLID = TILE_SOLID,
		T_DEATH = TILE_DEATH,
		T_NOHOOK = TILE_NOHOOK,
		T_HOOKTHROUGH = TILE_THROUGH_CUT,
		T_FREEZE = TILE_FREEZE,
		T_UNFREEZE = TILE_UNFREEZE,
		T_START = TILE_START,
		T_FINISH = TILE_FINISH,
		T_SPAWN = ENTITY_OFFSET + ENTITY_SPAWN,
		T_STICK = 250, // hookable thin parts, they become plain solid tiles at the end
	};
	std::vector<unsigned char> vBuf((size_t)W * H, (unsigned char)T_SOLID);
	std::vector<unsigned char> vTeleType((size_t)W * H, 0);
	std::vector<unsigned char> vTeleNum((size_t)W * H, 0);
	const auto At = [&](int x, int y) -> unsigned char & { return vBuf[(size_t)y * W + x]; };
	// the outermost ring of the zone always stays solid
	const auto Inside = [&](int x, int y) { return x >= 1 && x < W - 1 && y >= 1 && y < H - 1; };
	const auto Put = [&](int x, int y, int Tile) {
		if(Inside(x, y))
			At(x, y) = (unsigned char)Tile;
	};
	const auto PutIfAir = [&](int x, int y, int Tile) {
		if(Inside(x, y) && At(x, y) == T_AIR)
			At(x, y) = (unsigned char)Tile;
	};
	const auto Fill = [&](int x, int y, int w, int h, int Tile) {
		for(int yy = y; yy < y + h; yy++)
			for(int xx = x; xx < x + w; xx++)
				Put(xx, yy, Tile);
	};

	// vertical limits of the air of the course
	const int MinC = 2, MaxF = H - 3;

	// chooses the rows (c to f) of the next chamber, it wanders up and down and overlaps the previous one
	const auto ChooseRange = [&](int PrevC, int PrevF, int HMin, int HMax, bool NeedOverlap, int &c, int &f) {
		const int Avail = MaxF - MinC + 1;
		HMax = std::min(HMax, Avail);
		HMin = std::min(HMin, HMax);
		for(int Try = 0; Try < 60; Try++)
		{
			const int h = Rand(HMin, HMax);
			const int Center = (PrevC + PrevF) / 2 + Rand(-std::max(7, H / 7), std::max(7, H / 7));
			c = std::clamp(Center - h / 2, MinC, MaxF - h + 1);
			f = c + h - 1;
			if(!NeedOverlap || std::min(f, PrevF) - std::max(c, PrevC) + 1 >= 3)
				return;
		}
		c = PrevC;
		f = PrevF;
	};

	// ---- sections ----
	enum
	{
		S_OPEN,
		S_PLATFORMS,
		S_BLOCKS,
		S_ZIGZAG,
		S_FREEZEFLOOR,
		S_PIT,
		S_SHAFT,
		S_HOOK,
		S_STAIRS,
		S_SQUEEZE,
		S_NOHOOK,
		S_FREEZELINED,
		S_CAVE,
		S_FREEZEROOM,
		S_LADDER,
		S_FRLINES,
		S_TELELINE,
		S_HALL,
		S_FLY,
		S_PSEUDO,
		S_DUMMYGAP,
		S_PSEUDOV,
		S_STICKS,
		S_EDGE,
		S_ALED,
		S_FLYRUN,
		S_DUOSPLIT,
		S_DUOSYNC,
		S_DUOGAP,
		S_FLYGATES,
		S_SNAKE,
		S_TOWERS,
		S_HANGERS,
		NUM_SECTIONS,
	};
	// minimum height of the chamber a section needs
	const int aNeedHeight[NUM_SECTIONS] = {5, 9, 7, 8, 6, 6, 5, 9, 9, 5, 7, 6, 10, 10, 12, 13, 10, 10, 14, 10, 12, 17, 10, 10, 10, 9, 13, 12, 10, 12, 14, 20, 20};
	// Novice: mostly a snake of bars (like the sketch of the map maker): thin hookable bars joined corner to corner, so that the tee
	// hooks from bar to bar over the cracks. Only parts that can be played alone, no dummy parts.
	static const int s_aNovice[] = {S_TOWERS, S_TOWERS, S_TOWERS, S_TOWERS, S_HANGERS, S_HANGERS, S_HANGERS, S_SNAKE, S_SNAKE, S_STICKS, S_EDGE};
	static const int s_aModerate[] = {S_ALED, S_FLYRUN, S_STICKS, S_EDGE, S_TELELINE, S_HALL, S_TELELINE, S_FRLINES, S_FREEZEROOM, S_FRLINES, S_CAVE, S_PLATFORMS, S_BLOCKS, S_ZIGZAG, S_FREEZEFLOOR, S_PIT, S_SHAFT, S_HOOK, S_STAIRS, S_NOHOOK, S_FREEZELINED, S_SQUEEZE, S_BLOCKS};
	static const int s_aBrutal[] = {S_ALED, S_FLYRUN, S_ALED, S_FLYRUN, S_EDGE, S_STICKS, S_TELELINE, S_LADDER, S_LADDER, S_LADDER, S_FRLINES, S_BLOCKS, S_ZIGZAG, S_PIT, S_SHAFT, S_HOOK, S_SQUEEZE, S_FREEZELINED, S_SQUEEZE, S_PIT, S_PLATFORMS, S_BLOCKS};
	const int *pPool = Diff == 0 ? s_aNovice : (Diff == 1 ? s_aModerate : s_aBrutal);
	const int PoolSize = Diff == 0 ? (int)std::size(s_aNovice) : (Diff == 1 ? (int)std::size(s_aModerate) : (int)std::size(s_aBrutal));

	static const int s_aFlyPool[] = {S_PSEUDO, S_DUMMYGAP, S_PSEUDOV, S_FLY, S_FLYRUN, S_ALED, S_FLYGATES, S_FLYGATES, S_FLY, S_FLYRUN};
	static const int s_aDuoPool[] = {S_DUOSPLIT, S_DUOSYNC, S_DUOGAP, S_DUOSPLIT, S_DUOSYNC, S_DUOGAP};
	// how hard a section is (1 to 5), the course should get harder towards the end
	static const int s_aHard[NUM_SECTIONS] = {1, 2, 2, 3, 2, 3, 3, 3, 2, 4, 2, 4, 2, 3, 5, 4, 4, 2, 4, 4, 4, 5, 3, 3, 4, 4, 4, 5, 4, 4, 2, 3, 3};
	const auto IsFlyId = [](int Id) { return Id == S_PSEUDO || Id == S_DUMMYGAP || Id == S_PSEUDOV || Id == S_FLY || Id == S_FLYRUN || Id == S_ALED || Id == S_FLYGATES; };
	const auto IsDuoId = [](int Id) { return Id == S_DUOSPLIT || Id == S_DUOSYNC || Id == S_DUOGAP; };
	const int FlyChance = FlyLevel == 0 ? 0 : (FlyLevel == 1 ? 22 : 45);
	const int DuoChance = DuoLevel == 0 ? 0 : (DuoLevel == 1 ? 20 : 40);

	int TeleUsed = 0;
	int DummyParts = 0;
	int DuoParts = 0;
	unsigned UsedMask = 0;
	bool UsedFreeze = false;
	const auto FreezeAir = [&](int x, int y) {
		if(Inside(x, y) && At(x, y) == T_AIR)
		{
			At(x, y) = T_FREEZE;
			UsedFreeze = true;
		}
	};
	// rough patches of unhookable tiles in the ceiling
	const auto NoHookCeiling = [&](int x0, int x1, int c) {
		for(int x = x0 + 1; x < x1 - 1;)
		{
			const int Run = Rand(4, 8);
			if(Rand(0, 1))
				for(int i = 0; i < Run && x + i < x1 - 1; i++)
					Put(x + i, c - 1, T_NOHOOK);
			x += Run + Rand(2, 5);
		}
	};

	// Builds the content of one chamber. The air (rows c to f, columns x0 to x1 - 1) is already carved.
	const auto Section = [&](int Id, int x0, int x1, int c, int f) {
		const int Height = f - c + 1;
		switch(Id)
		{
		case S_NOHOOK:
			NoHookCeiling(x0, x1, c);
			[[fallthrough]];
		case S_OPEN:
			if(Diff == 0 && Height >= 8)
			{
				// low mounds on the floor
				for(int mx = x0 + 4; mx < x1 - 12; mx += Rand(10, 14))
				{
					const int w = 4 * B + Rand(2, 4);
					Fill(mx, f - B + 1, w, B, T_SOLID);
					Fill(mx + B, f - 2 * B + 1, w - 2 * B, B, T_SOLID);
				}
			}
			break;
		case S_PLATFORMS:
		{
			int Index = 0;
			for(int px = x0 + 3; px + 7 < x1; px += Rand(8, 11), Index++)
			{
				const int w = Rand(4, 7) + (B == 3 ? 2 : 0);
				const int py = Rand(c + 2, std::max(c + 2, f - B - 2));
				const int Tile = (Diff == 2 && Index % 3 == 2) ? T_HOOKTHROUGH : T_SOLID;
				Fill(px, py, w, B, Tile);
				if(Diff >= 1)
				{
					for(int xx = px; xx < px + w; xx++)
					{
						FreezeAir(xx, py + B);
						if(Diff == 2)
							FreezeAir(xx, py - 1);
					}
				}
			}
			break;
		}
		case S_BLOCKS:
		{
			// staggered field of blocks, with freeze above and below them on harder difficulties
			const int Gap = Diff == 0 ? 4 : (Diff == 1 ? 3 : 2);
			const int P = B + Gap;
			for(int i = 0;; i++)
			{
				const int bx = x0 + 3 + i * P;
				if(bx + B > x1 - 3)
					break;
				const int Offset = (i % 2) * (P / 2);
				for(int by = c + 1 + Offset; by + B <= f; by += P)
				{
					if(Rand(0, 99) >= (Diff == 0 ? 55 : 80))
						continue;
					Fill(bx, by, B, B, T_SOLID);
					if(Diff >= 1 && (Diff == 2 || Rand(0, 1)))
					{
						for(int xx = bx; xx < bx + B; xx++)
						{
							FreezeAir(xx, by - 1);
							FreezeAir(xx, by + B);
						}
					}
				}
			}
			break;
		}
		case S_ZIGZAG:
		{
			int Passage = Diff == 0 ? 6 : (Diff == 1 ? 4 : 3);
			Passage = std::min(Passage, std::max(3, Height - 3));
			const int Len = Height - Passage;
			const int Pitch = B + Rand(5, 7);
			for(int i = 0;; i++)
			{
				const int bx = x0 + 3 + i * Pitch;
				if(bx + B > x1 - 3)
					break;
				const bool FromTop = i % 2 == 0;
				if(FromTop)
					Fill(bx, c, B, Len, T_SOLID);
				else
					Fill(bx, f - Len + 1, B, Len, T_SOLID);
				if(Diff >= 1)
					for(int xx = bx; xx < bx + B; xx++)
						FreezeAir(xx, FromTop ? c + Len : f - Len);
			}
			break;
		}
		case S_FREEZEFLOOR:
		case S_FREEZELINED:
		case S_HOOK:
		{
			// freeze on the floor with safe landings, in the lined variant also on the ceiling
			for(int x = x0 + 1; x < x1 - 1; x++)
			{
				const int Rel = (x - x0) % 9;
				if(Id != S_HOOK && Rel >= 7)
					continue;
				FreezeAir(x, f);
				if(Id == S_FREEZELINED || (Id == S_HOOK && Diff == 2))
					FreezeAir(x, c);
			}
			// stalactites to hook on
			for(int px = x0 + 4; px + B < x1 - 3; px += Rand(6, 9))
				Fill(px, c, B, Rand(2, std::max(2, Height / 2 - 1)), T_SOLID);
			if(Id == S_HOOK && Diff >= 1)
				NoHookCeiling(x0, x1, c);
			if(Id == S_FREEZELINED)
			{
				// a few platforms in the middle give something to land on
				for(int px = x0 + 5; px + 6 < x1; px += Rand(9, 13))
					Fill(px, (c + f) / 2, Rand(3, 5), B, T_SOLID);
			}
			break;
		}
		case S_PIT:
		{
			const int Depth = std::min(3, H - 3 - f);
			if(Depth < 2)
				break;
			const int w = Rand(4, 6) + (B == 3 ? 2 : 0);
			for(int px = x0 + 4; px + w + 3 < x1; px += w + Rand(6, 9))
			{
				for(int dx = 0; dx < w; dx++)
					for(int y = f; y <= f + Depth; y++)
						Put(px + dx, y, (Diff == 2 && y == f + Depth) ? T_DEATH : T_FREEZE);
				UsedFreeze = true;
			}
			break;
		}
		case S_STAIRS:
		{
			const int StepH = B == 3 ? 3 : 2;
			const int StepW = B + 2;
			const int N = std::min((Height - 5) / StepH, (x1 - x0 - 6) / (2 * StepW));
			if(N < 2)
				break;
			for(int k = 0; k < N; k++)
			{
				const int Up = x0 + 2 + k * StepW;
				const int Down = x0 + 2 + (N + k) * StepW;
				const int HUp = (k + 1) * StepH;
				const int HDown = (N - k) * StepH;
				Fill(Up, f - HUp + 1, StepW, HUp, T_SOLID);
				Fill(Down, f - HDown + 1, StepW, HDown, T_SOLID);
				if(Diff >= 1 && k % 2 == 0)
				{
					for(int xx = 0; xx < StepW; xx++)
					{
						FreezeAir(Up + xx, f - HUp);
						FreezeAir(Down + xx, f - HDown);
					}
				}
			}
			break;
		}
		case S_STICKS:
		{
			// hookable sticks over a freeze floor under an unhookable ceiling: hook from stick to stick
			Fill(x0 + 1, c, x1 - x0 - 2, 2, T_NOHOOK);
			for(int xx = x0 + 2; xx < x1 - 2; xx++)
			{
				FreezeAir(xx, f);
				FreezeAir(xx, f - 1);
				if(Diff >= 1)
					FreezeAir(xx, f - 2);
			}
			int px = x0 + 4;
			int py = Rand(c + 4, std::max(c + 4, f - 5));
			while(px + 8 < x1 - 3)
			{
				if(Rand(0, 1))
				{
					const int L = Rand(5, 9);
					Fill(px, py, L, 1, Rand(0, 99) < 18 ? T_HOOKTHROUGH : T_STICK);
					px += L + Rand(3, 5);
				}
				else
				{
					const int L = Rand(4, 7);
					Fill(px, py, 1, L, Rand(0, 99) < 18 ? T_HOOKTHROUGH : T_STICK);
					px += 1 + Rand(3, 5);
				}
				py = std::clamp(py + Rand(-3, 3), c + 4, std::max(c + 4, f - 8));
			}
			break;
		}
		case S_EDGE:
		{
			// rising and falling blocks with gaps of freeze between them: jump to the edge and catch it with the hook
			for(int xx = x0 + 1; xx < x1 - 1; xx++)
				FreezeAir(xx, f);
			int px = x0 + 2;
			int h = 2;
			while(px + 4 < x1 - 2)
			{
				const int w = Rand(3, 6);
				Fill(px, f - h + 1, w, h, Rand(0, 99) < 15 ? T_HOOKTHROUGH : T_STICK);
				px += w + Rand(3, 5);
				h = std::clamp(h + Rand(-2, 3), 2, std::max(2, Height - 5));
			}
			break;
		}
		case S_PSEUDO:
		{
			// pseudofly corridor: 3 tiles high with freeze on the floor and the ceiling, nothing to hook.
			// It cannot be passed alone, the tee has to be flown by hammering a partner (dummy).
			DummyParts++;
			const int Top = f - 4;
			Fill(x0 + 2, c, x1 - x0 - 4, std::max(0, Top - c), T_SOLID);
			for(int xx = x0 + 2; xx < x1 - 2; xx++)
			{
				Put(xx, Top, T_FREEZE);
				Put(xx, f, T_FREEZE);
			}
			// the tee waits in a small pocket before and after the corridor
			Put(x0 + 1, f, T_UNFREEZE);
			Put(x1 - 2, f, T_UNFREEZE);
			UsedFreeze = true;
			break;
		}
		case S_DUMMYGAP:
		{
			// a wide gap of freeze under an unhookable ceiling, it is too wide to jump and there is nothing to hook.
			// The partner hooks the tee over it.
			DummyParts++;
			const int Plat = 6;
			Fill(x0 + 1, c, x1 - x0 - 2, std::max(2, Height / 3), T_NOHOOK);
			for(int xx = x0 + 1 + Plat; xx < x1 - 1 - Plat; xx++)
			{
				Fill(xx, f - 1, 1, 2, T_FREEZE);
				Put(xx, f + 1, T_NOHOOK);
			}
			// a nohook bar and a freeze block floating above the gap make it look like a real part
			const int Mid = (x0 + x1) / 2;
			Fill(Mid - 3, (c + f) / 2, 6, 1, T_NOHOOK);
			Fill(Mid, (c + f) / 2 + 2, 3, 3, T_FREEZE);
			UsedFreeze = true;
			break;
		}
		case S_PSEUDOV:
		{
			// stacked pseudofly corridors, 3 tiles high with freeze above and below, joined at alternating ends
			DummyParts++;
			Fill(x0 + 1, c, x1 - x0 - 2, Height, T_SOLID);
			const int Lanes = std::max(1, (Height - 2) / 7);
			for(int Lane = 0; Lane < Lanes; Lane++)
			{
				const int yy = c + 1 + Lane * 7;
				Fill(x0 + 2, yy, x1 - x0 - 4, 3, T_AIR);
				for(int xx = x0 + 2; xx < x1 - 2; xx++)
				{
					Put(xx, yy - 1, T_FREEZE);
					Put(xx, yy + 3, T_FREEZE);
				}
			}
			for(int Lane = 0; Lane + 1 < Lanes; Lane++)
			{
				const int yy = c + 1 + Lane * 7;
				const int Cx = Lane % 2 == 0 ? x1 - 5 : x0 + 2;
				Fill(Cx, yy + 3, 3, 5, T_AIR);
			}
			// open the first and the last lane towards the neighbours
			Fill(x0 + 1, c + 1, 1, 3, T_AIR);
			Fill(x1 - 2, c + 1 + (Lanes - 1) * 7, 1, 3, T_AIR);
			UsedFreeze = true;
			break;
		}
		case S_FLY:
		{
			// a fly hall for a dummy: a big open space with freeze on the ceiling and floor and freeze obstacles to fly around
			if(Height < 12)
			{
				for(int xx = x0 + 1; xx < x1 - 1; xx++)
					FreezeAir(xx, f);
				break;
			}
			DummyParts++;
			for(int xx = x0 + 2; xx < x1 - 2; xx++)
			{
				for(int Layer = 0; Layer < 3; Layer++)
				{
					FreezeAir(xx, c + Layer);
					FreezeAir(xx, f - Layer);
				}
			}
			int Side = Rand(0, 1);
			for(int px = x0 + 7; px + 8 < x1 - 3; px += Rand(9, 13))
			{
				const int Len = Rand(4, std::max(4, Height - 9));
				const int Top = Side ? c + 3 : f - 2 - Len;
				for(int dx = 0; dx < 3; dx++)
					for(int yy = Top; yy < Top + Len; yy++)
						FreezeAir(px + dx, yy);
				Side ^= 1;
				// a loose block of freeze in the middle of the free part
				if(Rand(0, 99) < 55)
				{
					const int by = Side ? c + 4 : f - 6;
					for(int dx = 0; dx < 3; dx++)
						for(int dy = 0; dy < 3; dy++)
							FreezeAir(px + 5 + dx, by + dy);
				}
			}
			break;
		}
		case S_ALED:
		{
			// aled: a river of freeze that is too wide to jump and has an unhookable ceiling. The tee stands on the bank and has to
			// hit (hammer) through the freeze to get the unfreeze that waits on the other side, then crosses it together with the partner.
			DummyParts++;
			const int Bank = 6;
			const int Gap = Diff == 2 ? 4 : 5;
			const int Mid = (x0 + x1) / 2;
			const int Gx0 = Mid - Gap / 2, Gx1 = Gx0 + Gap;
			Fill(x0 + 1, c, x1 - x0 - 2, 2, T_NOHOOK);
			for(int xx = x0 + 2; xx < x1 - 2; xx++)
				Put(xx, f + 1, T_SOLID);
			// the freeze fills the gap from the floor up to just under the ceiling, so that nothing can pass over it
			for(int xx = Gx0; xx < Gx1; xx++)
				for(int yy = c + 2; yy <= f; yy++)
					Put(xx, yy, T_FREEZE);
			// small pillars on the banks: freeze on the side that faces the river, unfreeze pads on the far bank
			for(int yy = f - 2; yy <= f; yy++)
			{
				Put(Gx0 - 1, yy, T_FREEZE);
				Put(Gx1, yy, T_FREEZE);
			}
			Put(Gx1 + 1, f, T_UNFREEZE);
			Put(Gx1 + 2, f, T_UNFREEZE);
			Put(Gx0 - 2, f, T_UNFREEZE);
			// a hookable stick over each bank to hang on
			if(Height >= 10)
			{
				Fill(Gx0 - Bank, f - 5, 4, 1, T_STICK);
				Fill(Gx1 + 2, f - 5, 4, 1, T_STICK);
			}
			UsedFreeze = true;
			break;
		}
		case S_FLYRUN:
		{
			// a fly slalom: 3 tiles of free air between freeze blocks that come from the ceiling and from the floor in turn.
			// The tee has to fly through it with speed; a pad of unfreeze waits at both ends.
			DummyParts++;
			Fill(x0 + 1, c, x1 - x0 - 2, 2, T_NOHOOK);
			for(int xx = x0 + 2; xx < x1 - 2; xx++)
			{
				FreezeAir(xx, c + 2);
				FreezeAir(xx, f);
			}
			bool FromTop = Rand(0, 1) == 1;
			for(int px = x0 + 9; px + 6 < x1 - 3; px += Rand(7, 9))
			{
				const int Len = std::max(2, Height - 6);
				for(int dx = 0; dx < 2; dx++)
					for(int dy = 0; dy < Len; dy++)
						FreezeAir(px + dx, FromTop ? c + 2 + dy : f - dy);
				FromTop = !FromTop;
			}
			Put(x0 + 2, f - 1, T_UNFREEZE);
			Put(x1 - 3, f - 1, T_UNFREEZE);
			UsedFreeze = true;
			break;
		}
		case S_HALL:
		{
			// long freeze bars across the hall, like the crosses of the studied maps
			if(Diff >= 1)
			{
				for(int px = x0 + 6; px + 4 < x1 - 3; px += Rand(12, 20))
				{
					const bool Down = Rand(0, 1);
					const int Len = Rand(Height / 2, std::max(Height / 2, Height - 3));
					for(int yy = 0; yy < Len; yy++)
						FreezeAir(px, Down ? c + yy : f - yy);
					if(Rand(0, 99) < 40)
						for(int dx = 0; dx < Rand(8, 18); dx++)
							FreezeAir(px + dx, Down ? c + Len : f - Len);
				}
			}
			// a big hall: notched ledges on the walls, ceiling and floor like stacked blocks, an unhookable strip in the ceiling
			for(int px = x0 + 2; px < x1 - 8; px += Rand(8, 14))
			{
				const int w = Rand(3, 7) * (B == 3 ? 2 : 1);
				const int h = Rand(1, 2) * B;
				Fill(px, c, w, h, T_SOLID);
				if(Rand(0, 1))
					Fill(px + B, c + h, std::max(1, w - 2 * B), B, T_SOLID);
			}
			for(int px = x0 + 3; px < x1 - 8; px += Rand(9, 15))
			{
				const int w = Rand(3, 8) * (B == 3 ? 2 : 1);
				const int h = Rand(1, 3);
				Fill(px, f - h + 1, w, h, T_SOLID);
				if(Diff >= 1)
					for(int xx = px; xx < px + w; xx++)
						FreezeAir(xx, f - h);
			}
			for(int px = x0 + 6; px + 10 < x1 - 3; px += Rand(14, 20))
				Fill(px, (c + f) / 2 + Rand(-2, 2), Rand(6, 10), B, Diff == 0 ? T_NOHOOK : T_SOLID);
			NoHookCeiling(x0, x1, c);
			break;
		}
		case S_TELELINE:
		{
			// the floor is a plate with a line of teleporters on top that throws you back to the start of the hall
			if(!Teleports || Diff == 0 || TeleBase + TeleUsed >= 250 || Height < 8)
			{
				for(int xx = x0 + 1; xx < x1 - 1; xx++)
					FreezeAir(xx, f);
				break;
			}
			const int Plate = Diff == 2 ? 2 : 1;
			const int Line = f - Plate;
			const int Number = TeleBase + TeleUsed++;
			Fill(x0, Line + 1, x1 - x0, Plate, T_SOLID);
			for(int xx = x0 + 4; xx < x1 - 1; xx++)
			{
				vTeleType[(size_t)Line * W + xx] = TILE_TELEIN;
				vTeleNum[(size_t)Line * W + xx] = (unsigned char)Number;
			}
			vTeleType[(size_t)(Line - 2) * W + x0 + 2] = TILE_TELEOUT;
			vTeleNum[(size_t)(Line - 2) * W + x0 + 2] = (unsigned char)Number;
			// ledges that reach over the line so it can be passed by hooking
			for(int px = x0 + 8; px + 6 < x1 - 3; px += Rand(10, 14))
				Fill(px, c, Rand(3, 6), Rand(2, std::max(2, Height / 3)), T_SOLID);
			for(int px = x0 + 10; px + 8 < x1 - 3; px += Rand(12, 18))
				Fill(px, Rand(c + 3, std::max(c + 3, Line - 4)), Rand(4, 8), B, T_SOLID);
			break;
		}
		case S_CAVE:
		{
			// a big cave: uneven ceiling and floor, pools of freeze and floating unhookable bars
			for(int px = x0 + 2; px < x1 - 2; px += Rand(3, 6))
			{
				Fill(px, c, Rand(2, 4), Rand(1, std::max(1, Height / 4)), T_SOLID);
				if(Rand(0, 99) < 60)
					Fill(px + Rand(0, 2), f - Rand(0, std::max(1, Height / 5)), Rand(2, 5), 6, T_SOLID);
			}
			for(int px = x0 + 4; px + 9 < x1 - 2; px += Rand(11, 16))
			{
				const int w = Rand(5, 9);
				for(int dx = 0; dx < w; dx++)
				{
					FreezeAir(px + dx, f);
					FreezeAir(px + dx, f - 1);
					if(Diff >= 1)
						FreezeAir(px + dx, f - 2);
				}
			}
			for(int bx = x0 + 5; bx + 9 < x1 - 3; bx += Rand(9, 14))
			{
				const int w = Rand(5, 9);
				const int by = Rand(c + 3, std::max(c + 3, f - 4));
				Fill(bx, by, w, B, T_NOHOOK);
				if(Diff >= 1)
					for(int dx = 0; dx < w; dx++)
					{
						FreezeAir(bx + dx, by - 1);
						FreezeAir(bx + dx, by + B);
					}
			}
			break;
		}
		case S_FREEZEROOM:
		{
			// the lower part of the room is a freeze field with solid islands and pillars, unhookable bars hang above
			const int Depth = std::max(3, Height / 2 - 1);
			for(int xx = x0 + 1; xx < x1 - 1; xx++)
				for(int yy = f - Depth + 1; yy <= f; yy++)
					FreezeAir(xx, yy);
			for(int px = x0 + 3; px + 6 < x1 - 2; px += Rand(8, 12))
			{
				if(Rand(0, 1))
					Fill(px, f - Depth + 1, Rand(2, 3) * (B == 3 ? 2 : 1), Depth, T_SOLID); // pillar
				else
					Fill(px, f - Depth + 2 + Rand(0, Depth / 2), Rand(4, 6), B, T_SOLID); // island
			}
			for(int bx = x0 + 4; bx + 10 < x1 - 3; bx += Rand(9, 13))
				Fill(bx, Rand(c + 1, std::max(c + 1, f - Depth - 2)), Rand(5, 9), B, T_NOHOOK);
			break;
		}
		case S_LADDER:
		{
			// a diagonal ladder of blocks, every block is wrapped in freeze and the ceiling and floor are freeze too
			const int Pitch = B + 3;
			const int Span = std::max(1, Height - B - 2);
			for(int i = 0;; i++)
			{
				const int bx = x0 + 3 + i * Pitch;
				if(bx + B > x1 - 3)
					break;
				const int by = f - B - ((i * (B + 1)) % Span);
				Fill(bx, by, B, B, T_SOLID);
				for(int xx = bx - 1; xx <= bx + B; xx++)
				{
					FreezeAir(xx, by - 1);
					FreezeAir(xx, by + B);
				}
				for(int yy = by; yy < by + B; yy++)
				{
					FreezeAir(bx - 1, yy);
					FreezeAir(bx + B, yy);
				}
			}
			for(int xx = x0 + 1; xx < x1 - 1; xx++)
			{
				if((xx - x0) % 11 < 8)
				{
					FreezeAir(xx, c);
					FreezeAir(xx, f);
				}
			}
			break;
		}
		case S_FRLINES:
		{
			// serpentine: floors with a line of freeze on top, gaps alternate between the left and the right side
			const int Step = 4 + B;
			int Index = 0;
			for(int yy = c + 2; yy + B < f; yy += Step, Index++)
			{
				const int GapW = Diff == 2 ? 4 : 6;
				const bool GapLeft = Index % 2 == 0;
				for(int xx = x0 + 1; xx < x1 - 1; xx++)
				{
					const bool InGap = GapLeft ? xx < x0 + 1 + GapW : xx >= x1 - 1 - GapW;
					if(InGap)
						continue;
					Fill(xx, yy + 1, 1, B, T_SOLID);
					FreezeAir(xx, yy);
					if(Diff == 2)
						FreezeAir(xx, yy + 1 + B);
				}
			}
			break;
		}
		case S_DUOGAP:
		{
			// two players: a lake of freeze that is too wide to cross and has a small island in the middle.
			// One tee waits on the island and pulls the other one over, then they swap.
			DuoParts++;
			const int Bank = 5;
			Fill(x0 + 1, c, x1 - x0 - 2, 2, T_NOHOOK);
			for(int xx = x0 + 2; xx < x1 - 2; xx++)
				Put(xx, f + 1, T_SOLID);
			const int Mid = (x0 + x1) / 2;
			for(int xx = x0 + 1 + Bank; xx < x1 - 1 - Bank; xx++)
				for(int yy = f - 2; yy <= f; yy++)
					Put(xx, yy, T_FREEZE);
			Fill(Mid - 2, f - 1, 5, 2, T_SOLID);
			for(int dx = -1; dx <= 1; dx++)
				Put(Mid + dx, f - 2, T_UNFREEZE);
			Put(x0 + 2, f, T_UNFREEZE);
			Put(x1 - 3, f, T_UNFREEZE);
			// an unhookable bar above the island: it can be used to swing, not to hold on
			if(Height >= 10)
				Fill(Mid - 4, c + 4, 8, 1, T_NOHOOK);
			UsedFreeze = true;
			break;
		}
		case S_DUOSPLIT:
		{
			// two players: a hookthrough wall splits the hall into an upper and a lower lane, each tee walks its own lane
			// and they have to hook each other through the wall to get past the freeze.
			DuoParts++;
			if(Height < 12)
			{
				for(int xx = x0 + 1; xx < x1 - 1; xx++)
					FreezeAir(xx, f);
				break;
			}
			const int Div = c + Height / 2;
			for(int xx = x0 + 2; xx < x1 - 2; xx++)
			{
				Put(xx, Div, T_HOOKTHROUGH);
				if((xx - x0) % 9 < 6)
					FreezeAir(xx, f);
				if((xx - x0 + 4) % 10 < 4)
					FreezeAir(xx, Div + 1);
			}
			for(int px = x0 + 5; px + 4 < x1 - 3; px += Rand(7, 10))
			{
				const int h = Rand(2, std::max(2, Div - c - 3));
				Fill(px, Div - h, 2, h, T_SOLID);
				FreezeAir(px, Div - h - 1);
				FreezeAir(px + 1, Div - h - 1);
			}
			for(int px = x0 + 7; px + 4 < x1 - 3; px += Rand(9, 13))
			{
				const int h = Rand(2, std::max(2, f - Div - 3));
				Fill(px, f - h + 1, 2, h, T_SOLID);
			}
			UsedFreeze = true;
			break;
		}
		case S_DUOSYNC:
		{
			// two players: two narrow tunnels on top of each other, joined by hookthrough windows.
			// The freeze patches of the two tunnels are shifted, so the tees have to help each other across.
			DuoParts++;
			if(Height < 11)
			{
				for(int xx = x0 + 1; xx < x1 - 1; xx++)
					FreezeAir(xx, f);
				break;
			}
			const int LaneH = 4;
			const int TopY = c + 1, BotY = f - LaneH;
			Fill(x0 + 2, c, x1 - x0 - 4, Height, T_SOLID);
			Fill(x0 + 2, TopY, x1 - x0 - 4, LaneH, T_AIR);
			Fill(x0 + 2, BotY, x1 - x0 - 4, LaneH, T_AIR);
			for(int wx = x0 + 6; wx + 3 < x1 - 4; wx += Rand(6, 9))
				Fill(wx, TopY + LaneH, 2, BotY - (TopY + LaneH), T_HOOKTHROUGH);
			for(int xx = x0 + 3; xx < x1 - 3; xx++)
			{
				if((xx - x0) % 14 >= 4 && (xx - x0) % 14 < 10)
					Put(xx, TopY + LaneH - 1, T_FREEZE);
				if((xx - x0 + 7) % 14 >= 4 && (xx - x0 + 7) % 14 < 10)
					Put(xx, BotY + LaneH - 1, T_FREEZE);
			}
			Put(x0 + 3, TopY + LaneH - 1, T_UNFREEZE);
			Put(x0 + 3, BotY + LaneH - 1, T_UNFREEZE);
			UsedFreeze = true;
			break;
		}
		case S_FLYGATES:
		{
			// fly gates: walls of freeze with a gap that moves up and down, the tee flies through them one after another.
			DummyParts++;
			Fill(x0 + 1, c, x1 - x0 - 2, 2, T_NOHOOK);
			for(int xx = x0 + 2; xx < x1 - 2; xx++)
			{
				FreezeAir(xx, c + 2);
				FreezeAir(xx, f);
			}
			const int GapH = Diff == 2 ? 4 : 5;
			int GapY = Rand(c + 4, std::max(c + 4, f - GapH - 1));
			for(int px = x0 + 6; px + 4 < x1 - 3; px += Rand(6, 8))
			{
				GapY = std::clamp(GapY + Rand(-4, 4), c + 3, std::max(c + 3, f - GapH - 1));
				for(int yy = c + 2; yy <= f; yy++)
					if(yy < GapY || yy >= GapY + GapH)
						for(int dx = 0; dx < 2; dx++)
							FreezeAir(px + dx, yy);
			}
			Put(x0 + 2, f - 1, T_UNFREEZE);
			Put(x1 - 3, f - 1, T_UNFREEZE);
			UsedFreeze = true;
			break;
		}
		case S_SNAKE:
		{
			// a snake of thick bars: horizontal bars and vertical bars joined corner to corner (sometimes with a one tile crack),
			// going down and up. The tee walks on the bars, hooks around the corners and over the cracks. Freeze lies on the floor.
			const int Th = B == 3 ? 3 : 2;
			const int Top = c + 2, Bot = f - 1;
			for(int xx = x0 + 1; xx < x1 - 1; xx++)
				FreezeAir(xx, f);
			if(Bot - Top + 1 < Th * 3 + 2 || x1 - x0 < 24)
				break;
			int X = x0 + 2;
			int Y = Rand(Top, std::min(Top + 4, Bot - Th + 1));
			for(int Piece = 0; Piece < 14; Piece++)
			{
				const int L = Rand(7, 16);
				if(X + L > x1 - 4)
					break;
				Fill(X, Y, L, Th, T_STICK);
				X += L;
				const int MaxDown = Bot - Y - 2 * Th + 1, MaxUp = Y - Th - Top;
				const bool CanDown = MaxDown >= 5, CanUp = MaxUp >= 5;
				if(!CanDown && !CanUp)
					break;
				const bool Down = CanDown && (!CanUp || Rand(0, 1));
				const int Vl = Rand(5, std::min(10, Down ? MaxDown : MaxUp));
				const int Gap = Rand(0, 99) < 30 ? 1 : 0;
				if(X + Gap + Th > x1 - 4)
					break;
				if(Down)
				{
					Fill(X + Gap, Y + Th, Th, Vl, T_STICK);
					Y += Th + Vl;
				}
				else
				{
					Fill(X + Gap, Y - Vl, Th, Vl, T_STICK);
					Y -= Vl + Th;
				}
				X += Gap + Th;
			}
			// everything under the snake is freeze, the bars are only a thin wall on top of it (like on the sketch)
			for(int xx = x0; xx < x1; xx++)
			{
				int Surface = -1;
				for(int yy = c; yy <= f && Surface < 0; yy++)
					if(Inside(xx, yy) && At(xx, yy) == T_STICK)
						Surface = yy;
				if(Surface < 0)
					continue;
				for(int yy = Surface + 1; yy <= f; yy++)
					if(Inside(xx, yy) && At(xx, yy) == T_AIR)
						At(xx, yy) = T_FREEZE;
			}
			// a floating bar to hook onto near the end of the hall
			{
				const int L = Rand(4, 6);
				const int AX = x1 - 6 - L, AY = Rand(Top + 2, std::max(Top + 2, Bot - 4));
				bool Free = AX > x0 + 4;
				for(int yy = AY - 1; yy <= AY + Th && Free; yy++)
					for(int xx = AX - 1; xx <= AX + L && Free; xx++)
						Free = !Inside(xx, yy) || At(xx, yy) == T_AIR || At(xx, yy) == T_FREEZE;
				if(Free)
					Fill(AX, AY, L, Th, T_STICK);
			}
			UsedFreeze = true;
			break;
		}
		case S_TOWERS:
		{
			// like the map of the map maker: tall freeze pillars with air in between. The top of a pillar has a thin hookable cap, one
			// side of the pillar is lined with a two tile wall (the stick), the other side is bare freeze. The tee swings over the
			// pillars and goes down the narrow gaps along the wall.
			if(Height < 14 || x1 - x0 < 26)
				break;
			Fill(x0, f - 1, 4, 2, T_STICK);
			Fill(x1 - 4, f - 1, 4, 2, T_STICK);
			for(int xx = x0 + 4; xx < x1 - 4; xx++)
			{
				FreezeAir(xx, f);
				FreezeAir(xx, f - 1);
			}
			const bool WallRight = Rand(0, 1) == 1;
			int X = x0 + 5;
			for(int Piece = 0; Piece < 12; Piece++)
			{
				const int Gap = Rand(3, 5);
				const int P = Rand(7, 13);
				if(X + Gap + P > x1 - 6)
					break;
				X += Gap;
				const int Ytop = c + Rand(4, 7);
				const int Ph = f - 2 - Ytop + 1;
				if(Ph < 5)
					break;
				Fill(X, Ytop, P, Ph, T_FREEZE);
				Fill(X - (WallRight ? 0 : 1), Ytop, P + 1, 2, T_STICK);
				if(WallRight)
					Fill(X + P - 2, Ytop, 2, Ph, T_STICK);
				else
					Fill(X, Ytop, 2, Ph, T_STICK);
				X += P;
			}
			UsedFreeze = true;
			break;
		}
		case S_HANGERS:
		{
			// open hall: sticks hang from the ceiling, unhookable resting platforms float below them (like the ladder of the map
			// maker), the floor is freeze. The tee swings from stick to stick and rests on the platforms.
			if(Height < 14 || x1 - x0 < 26)
				break;
			Fill(x0, f - 1, 4, 2, T_STICK);
			Fill(x1 - 4, f - 1, 4, 2, T_STICK);
			for(int xx = x0 + 4; xx < x1 - 4; xx++)
			{
				FreezeAir(xx, f);
				FreezeAir(xx, f - 1);
			}
			int X = x0 + 6;
			for(int Piece = 0; Piece < 12; Piece++)
			{
				const int Yp = Rand(c + 8, std::max(c + 8, f - 4));
				const int Hl = Rand(3, std::max(3, std::min(9, Yp - c - 3)));
				const int Pw = Rand(5, 8);
				if(X + Pw + 8 > x1 - 5)
					break;
				Fill(X, c, 2, Hl, T_STICK);
				Fill(X + 5, Yp, Pw, 1, T_NOHOOK);
				X += 5 + Pw + Rand(2, 4);
			}
			UsedFreeze = true;
			break;
		}
		default:
			break;
		}
	};

	// Big halls get extra furniture on several levels so that they are not empty: floating bars, hanging T pillars
	// and a comb of bars on the wall (jump between them, hook the bars), as in the maps that were studied.
	const auto AllAir = [&](int xx, int yy, int w, int h) {
		for(int dy = 0; dy < h; dy++)
			for(int dx = 0; dx < w; dx++)
				if(xx + dx < 0 || yy + dy < 0 || xx + dx >= W || yy + dy >= H || At(xx + dx, yy + dy) != T_AIR)
					return false;
		return true;
	};
	const auto Decorate = [&](int Id, int x0, int x1, int c, int f) {
		const int Height = f - c + 1;
		if(Height < 14 || Id == S_PSEUDO || Id == S_DUMMYGAP || Id == S_PSEUDOV || Id == S_FLY || Id == S_ALED || Id == S_FLYRUN || Id == S_SQUEEZE || Id == S_TELELINE || Id == S_DUOSPLIT || Id == S_DUOSYNC || Id == S_DUOGAP || Id == S_FLYGATES || Id == S_SNAKE || Id == S_TOWERS || Id == S_HANGERS)
			return;
		const int Wd = x1 - x0;
		// floating bars on several levels
		const int Bars = Wd * Height / 170;
		for(int i = 0; i < Bars; i++)
		{
			const int w = Rand(4, 10);
			const int bx = Rand(x0 + 4, std::max(x0 + 4, x1 - 4 - w));
			const int by = Rand(c + 4, std::max(c + 4, f - 5));
			if(!AllAir(bx - 1, by - 2, w + 2, B + 4))
				continue;
			const int Roll = Rand(0, 99);
			Fill(bx, by, w, B, Roll < 55 ? T_NOHOOK : (Roll < 85 ? T_STICK : T_HOOKTHROUGH));
			if(Diff >= 1 && Rand(0, 99) < 40)
				for(int dx = 0; dx < w; dx++)
					Put(bx + dx, by - 1, T_FREEZE);
		}
		// a lake of freeze on the floor with islands, the main thing of the novice parts
		if(Rand(0, 99) < (Diff == 0 ? 65 : 45))
		{
			const int LakeW = Rand(std::min(Wd - 8, 14), std::max(std::min(Wd - 8, 14), Wd * 2 / 3));
			const int LakeX = Rand(x0 + 4, std::max(x0 + 4, x1 - 4 - LakeW));
			const int Depth = Rand(std::max(3, Height / 5), std::max(4, Height / 3));
			for(int xx = LakeX; xx < LakeX + LakeW; xx++)
				for(int yy = f - Depth + 1; yy <= f; yy++)
					if(At(xx, yy) == T_AIR)
						Put(xx, yy, T_FREEZE);
			for(int px = LakeX + 5; px + 8 < LakeX + LakeW; px += Rand(9, 14))
			{
				const int w = Rand(4, 8);
				const int by = f - Rand(Depth / 2, Depth);
				Fill(px, by, w, B, T_STICK);
				for(int dx = 0; dx < w; dx++)
					Put(px + dx, by - 1, T_UNFREEZE);
			}
		}
		// T pillars that hang from the ceiling
		for(int px = x0 + 6; px + 8 < x1 - 3; px += Rand(12, 20))
		{
			const int Stem = Rand(3, std::max(3, Height / 3));
			if(!AllAir(px - 2, c, 5, Stem + B + 1))
				continue;
			Fill(px, c, B, Stem, T_NOHOOK);
			Fill(px - 2, c + Stem, 4 + B, B, T_NOHOOK);
			if(Diff >= 1)
				for(int dx = -2; dx < 2 + B; dx++)
					Put(px + dx, c + Stem + B, T_FREEZE);
		}
		// a comb of bars on the right wall, the top and the bottom stay free for the way on
		if(Height >= 18 && Wd >= 30 && Rand(0, 99) < 50)
		{
			const int Len = Rand(8, 14);
			const int Pitch = B + 2 + (Diff == 0 ? 1 : 0);
			for(int by = c + 5; by + B < f - 4; by += Pitch)
				if(AllAir(x1 - 2 - Len, by, Len, B))
					Fill(x1 - 2 - Len, by, Len, B, T_NOHOOK);
		}
	};

	// ---- start room (or the entrance of a part) ----
	const int StartHeight = Diff == 0 ? 8 : 6;
	int PrevC = std::clamp(H / 2 - StartHeight / 2, MinC, MaxF - StartHeight + 1);
	int PrevF = PrevC + StartHeight - 1;
	if(Part)
	{
		PrevC = PartEntryC;
		PrevF = PartEntryF;
		for(int xx = 0; xx < 3; xx++)
			Fill(xx, PrevC, 1, PrevF - PrevC + 1, T_AIR);
	}
	else
	{
		for(int x = 2; x <= 10; x++)
			Fill(x, PrevC, 1, StartHeight, T_AIR);
		Put(5, PrevF, T_SPAWN);
		for(int y = PrevC; y <= PrevF; y++)
			Put(10, y, T_START);
	}

	// ---- sections ----
	const int FinishStart = Part ? W - 4 : W - 12;
	int x = Part ? 3 : 11;
	int SinceTele = 0;
	int LastId = -1;
	const auto PickId = [&](int Last) {
		int Pick = pPool[Rand(0, PoolSize - 1)];
		if(Pick == Last)
			Pick = pPool[Rand(0, PoolSize - 1)];
		if(FlyChance > 0 && Rand(0, 99) < FlyChance)
			Pick = s_aFlyPool[Rand(0, (int)std::size(s_aFlyPool) - 1)];
		else if(DuoChance > 0 && Rand(0, 99) < DuoChance)
			Pick = s_aDuoPool[Rand(0, (int)std::size(s_aDuoPool) - 1)];
		return Pick;
	};
	// Search: a run of the generator is not only random. After a few tries the plan of the best course so far is changed a
	// little (a section is replaced, swapped, removed, inserted or made longer) and rated again, so a long search keeps improving.
	std::vector<SGenPlanItem> vPlan;
	std::vector<SGenPlanItem> vWant;
	size_t PlanIndex = 0;
	bool Evolve = false;
	{
		SGeneratorSearch &Srch = m_GeneratorSearch;
		Evolve = m_GeneratorThink > 0 && !Srch.m_vBestPlan.empty() && Srch.m_Tries >= 6 && Rand(0, 99) < (m_GeneratorThink == 2 ? 88 : 72);
		unsigned AttemptSeed = (unsigned)Rng();
		if(Evolve)
		{
			vWant = Srch.m_vBestPlan;
			AttemptSeed = Rand(0, 99) < 35 ? AttemptSeed : Srch.m_BestSeed;
			const int Mutations = Rand(1, m_GeneratorThink == 2 ? 3 : 2);
			for(int Mut = 0; Mut < Mutations && !vWant.empty(); Mut++)
			{
				const int Index = Rand(0, (int)vWant.size() - 1);
				const int Kind = Rand(0, 4);
				if(Kind == 0)
					vWant[Index].m_Id = PickId(-1);
				else if(Kind == 1)
					std::swap(vWant[Index], vWant[Rand(0, (int)vWant.size() - 1)]);
				else if(Kind == 2 && vWant.size() > 4)
					vWant.erase(vWant.begin() + Index);
				else if(Kind == 3)
				{
					SGenPlanItem Item;
					Item.m_Id = PickId(-1);
					Item.m_Len = 0;
					vWant.insert(vWant.begin() + Index, Item);
				}
				else
					vWant[Index].m_Len = std::max(14, vWant[Index].m_Len + Rand(-8, 8));
			}
		}
		CurrentSeed = AttemptSeed;
		Rng.seed(AttemptSeed);
	}
	int &NumTele = TeleUsed;
	while(x < FinishStart - 8)
	{
		int Id;
		int PlanLen = -1;
		if(Evolve && PlanIndex < vWant.size())
		{
			Id = vWant[PlanIndex].m_Id;
			PlanLen = vWant[PlanIndex].m_Len;
		}
		else
			Id = PickId(LastId);
		PlanIndex++;
		UsedMask |= 1u << Id;
		LastId = Id;
		int Len = Rand(Diff == 0 ? 18 : 16, Diff == 0 ? 28 : 26) + (B == 3 ? 4 : 0);
		if(Id == S_PSEUDO || Id == S_DUMMYGAP || Id == S_FLY || Id == S_FLYRUN || Id == S_FLYGATES || Id == S_DUOSPLIT || Id == S_DUOSYNC)
			Len = Rand(30, 44);
		else if(Id == S_DUOGAP)
			Len = Rand(26, 34);
		else if(Id == S_SNAKE)
			Len = Rand(36, 54);
		else if(Id == S_TOWERS || Id == S_HANGERS)
			Len = Rand(40, 60);
		else if(Id == S_ALED)
			Len = Rand(26, 34);
		else if(Id == S_PSEUDOV)
			Len = Rand(26, 36);
		if(PlanLen > 0)
			Len = PlanLen;
		vPlan.push_back({Id, Len});
		int End = std::min(x + Len, FinishStart);
		if(FinishStart - End < 14)
			End = FinishStart;
		UsedFreeze = false;

		// teleporter part: a dead end with a teleporter and an arrival room behind a wall
		if(Teleports && SinceTele >= 2 && x + 34 < FinishStart && Rand(0, 99) < 45 && TeleBase + NumTele < 250)
		{
			const int In = TeleBase + NumTele;
			// chamber of the dead end, same rows as before
			int c = PrevC, f = PrevF;
			if(f - c + 1 < 5)
				f = c + 4;
			for(int xx = x; xx < x + 12; xx++)
				Fill(xx, std::min(PrevC, c), 1, std::max(PrevF, f) - std::min(PrevC, c) + 1, T_AIR);
			for(int xx = x + 3; xx < x + 9; xx++)
				FreezeAir(xx, f);
			// tele in tiles at the end, the wall behind them is solid
			for(int xx = x + 10; xx < x + 12; xx++)
				for(int yy = c; yy <= f; yy++)
				{
					vTeleType[(size_t)yy * W + xx] = TILE_TELEIN;
					vTeleNum[(size_t)yy * W + xx] = (unsigned char)In;
				}
			// arrival room
			const int AX = x + 15;
			int c2, f2;
			ChooseRange(PrevC, PrevF, aHMin[Diff], aHMax[Diff], false, c2, f2);
			if(f2 - c2 + 1 < 5)
				f2 = std::min(MaxF, c2 + 4);
			for(int xx = AX; xx < AX + 8; xx++)
				Fill(xx, c2, 1, f2 - c2 + 1, T_AIR);
			vTeleType[(size_t)f2 * W + AX + 2] = TILE_TELEOUT;
			vTeleNum[(size_t)f2 * W + AX + 2] = (unsigned char)In;
			NumTele++;
			SinceTele = 0;
			x = AX + 8;
			PrevC = c2;
			PrevF = f2;
			continue;
		}
		SinceTele++;

		// vertical shaft: the next chamber is far above or below
		if(Id == S_SHAFT)
		{
			const int ShaftW = Diff == 0 ? 6 : 4;
			int c2 = 0, f2 = 0;
			bool Found = false;
			for(int Try = 0; Try < 40 && !Found; Try++)
			{
				ChooseRange(PrevC, PrevF, aHMin[Diff], aHMax[Diff], false, c2, f2);
				Found = std::abs(c2 - PrevC) >= 6;
			}
			if(!Found || x + 5 + ShaftW + 6 >= FinishStart)
				Id = S_OPEN;
			else
			{
				const int Top = std::min(PrevC, c2), Bottom = std::max(PrevF, f2);
				const int SX = x + 5;
				for(int xx = x; xx < SX; xx++)
					Fill(xx, PrevC, 1, PrevF - PrevC + 1, T_AIR);
				for(int xx = SX; xx < SX + ShaftW; xx++)
					Fill(xx, Top, 1, Bottom - Top + 1, T_AIR);
				for(int xx = SX + ShaftW; xx < SX + ShaftW + 6; xx++)
					Fill(xx, c2, 1, f2 - c2 + 1, T_AIR);
				// freeze along the walls of the shaft, outside of the openings of the chambers
				for(int yy = Top; yy <= Bottom; yy++)
				{
					if(Diff >= 1 && (yy < PrevC || yy > PrevF))
						PutIfAir(SX, yy, T_FREEZE);
					if(Diff == 2 && (yy < c2 || yy > f2))
						PutIfAir(SX + ShaftW - 1, yy, T_FREEZE);
				}
				x = SX + ShaftW + 6;
				PrevC = c2;
				PrevF = f2;
				continue;
			}
		}

		// narrow tunnel that wanders up and down, with freeze on the floor (and the ceiling when brutal)
		if(Id == S_SQUEEZE)
		{
			const int Th = 5;
			if(PrevF - PrevC + 1 < Th)
				Id = S_OPEN;
			else
			{
				int ct = Rand(PrevC, PrevF - Th + 1);
				for(int xx = x; xx < End; xx++)
				{
					Fill(xx, ct, 1, Th, T_AIR);
					if(xx == x)
					{
						for(int yy = ct; yy < ct + Th; yy++)
							Put(xx, yy, T_UNFREEZE);
					}
					else if(Diff >= 1 && xx > x + 1 && (xx - x) % 7 != 0)
					{
						FreezeAir(xx, ct + Th - 1);
						if(Diff == 2)
							FreezeAir(xx, ct);
					}
					if(Rand(0, 99) < 22)
					{
						const int Next = std::clamp(ct + Rand(-1, 1), MinC, MaxF - Th + 1);
						// the columns have to touch, so the new rows are carved in the same column
						Fill(xx, std::min(ct, Next), 1, Th + std::abs(Next - ct), T_AIR);
						ct = Next;
					}
				}
				PrevC = ct;
				PrevF = ct + Th - 1;
				x = End;
				continue;
			}
		}

		// normal chamber
		int HMin = std::max(aHMin[Diff], aNeedHeight[Id]), HMax = std::max(aHMax[Diff], aNeedHeight[Id]);
		int c, f;
		ChooseRange(PrevC, PrevF, HMin, HMax, true, c, f);
		// the opening between the old and the new chamber
		Fill(x, std::min(PrevC, c), 1, std::max(PrevF, f) - std::min(PrevC, c) + 1, T_AIR);
		for(int xx = x + 1; xx < End; xx++)
			Fill(xx, c, 1, f - c + 1, T_AIR);
		if(MixThickness)
			B = Rand(0, 99) < 65 ? 3 : 1;
		Section(Id, x + 1, End, c, f);
		Decorate(Id, x + 1, End, c, f);
		B = BaseB;
		// unfreeze strip at the start of parts with freeze, so a freeze from before never carries over
		if(UsedFreeze && Diff >= 1)
			for(int yy = c; yy <= f; yy++)
				if(Inside(x + 1, yy) && At(x + 1, yy) == T_AIR)
					At(x + 1, yy) = T_UNFREEZE;
		PrevC = c;
		PrevF = f;
		x = End;
	}

	if(Part)
	{
		// ---- exit of the part: joins the rows where the neighbour on the right continues ----
		for(int xx = x; xx < W - 5; xx++)
			Fill(xx, PrevC, 1, PrevF - PrevC + 1, T_AIR);
		Fill(W - 6, std::min(PrevC, PartExitC), 1, std::max(PrevF, PartExitF) - std::min(PrevC, PartExitC) + 1, T_AIR);
		for(int xx = W - 5; xx < W; xx++)
			Fill(xx, PartExitC, 1, PartExitF - PartExitC + 1, T_AIR);
		for(int yy = 0; yy < H; yy++)
			for(int xx = 0; xx < W; xx++)
				if(yy == 0 || yy == H - 1 || ((xx == 0 || xx == W - 1) && At(xx, yy) != T_AIR))
					At(xx, yy) = (unsigned char)T_NOHOOK;
	}
	else
	{
		// ---- finish room ----
		if(PrevF - PrevC + 1 < 5)
			PrevF = std::min(MaxF, PrevC + 4);
		for(int xx = x; xx <= W - 3; xx++)
			Fill(xx, PrevC, 1, PrevF - PrevC + 1, T_AIR);
		for(int yy = PrevC; yy <= PrevF; yy++)
			Put(W - 7, yy, T_FINISH);

		// ---- unhookable outer frame, one more solid ring stays inside it ----
		for(int yy = 0; yy < H; yy++)
			for(int xx = 0; xx < W; xx++)
				if(xx == 0 || yy == 0 || xx == W - 1 || yy == H - 1)
					At(xx, yy) = (unsigned char)T_NOHOOK;
	}

	// ---- rate this candidate ----
	{
		const auto Passable = [&](int Index) {
			const unsigned char Tile = vBuf[Index];
			return Tile != T_SOLID && Tile != T_NOHOOK && Tile != T_DEATH && Tile != T_FREEZE && Tile != T_STICK && Tile != T_HOOKTHROUGH;
		};
		int SpawnIndex = -1;
		int FinishIndex = -1;
		int FreezeCount = 0;
		int AirCount = 0;
		for(int i = 0; i < W * H; i++)
		{
			if(vBuf[i] == T_SPAWN)
				SpawnIndex = i;
			else if(vBuf[i] == T_FINISH && FinishIndex < 0)
				FinishIndex = i;
			if(vBuf[i] == T_FREEZE)
				FreezeCount++;
			if(vBuf[i] != T_SOLID && vBuf[i] != T_NOHOOK && vBuf[i] != T_STICK)
				AirCount++;
		}
		if(Part)
		{
			SpawnIndex = ((PartEntryC + PartEntryF) / 2) * W;
			FinishIndex = ((PartExitC + PartExitF) / 2) * W + (W - 1);
		}
		float Score = 0.0f;
		if(SpawnIndex >= 0 && FinishIndex >= 0)
		{
			// The cheapest route for a tee from the spawn to the finish. Cells where the tee has nothing to stand on and
			// nothing hookable near it are expensive: a route that needs many of them cannot really be played.
			const auto Rock = [&](int Index) {
				const unsigned char Tile = vBuf[Index];
				return Tile == T_SOLID || Tile == T_NOHOOK || Tile == T_STICK || Tile == T_HOOKTHROUGH;
			};
			const auto Hookable = [&](int Index) {
				const unsigned char Tile = vBuf[Index];
				if(Tile == T_STICK)
					return true;
				if(Tile != T_SOLID)
					return false;
				const int xx = Index % W, yy = Index / W;
				return ((unsigned)(xx / 4) * 7919u + (unsigned)(yy / 4) * 104729u + (unsigned)((xx / 4) * (yy / 4)) * 31u) % 100u < (unsigned)HookPercent;
			};
			const int Stride = W + 1;
			std::vector<int> vIntegral((size_t)Stride * (H + 1), 0);
			for(int yy = 0; yy < H; yy++)
				for(int xx = 0; xx < W; xx++)
					vIntegral[(size_t)(yy + 1) * Stride + xx + 1] = vIntegral[(size_t)yy * Stride + xx + 1] + vIntegral[(size_t)(yy + 1) * Stride + xx] - vIntegral[(size_t)yy * Stride + xx] + (Hookable(yy * W + xx) ? 1 : 0);
			const auto HookNear = [&](int xx, int yy) {
				const int X0b = std::max(0, xx - 6), X1b = std::min(W, xx + 7), Y0b = std::max(0, yy - 6), Y1b = std::min(H, yy + 7);
				return vIntegral[(size_t)Y1b * Stride + X1b] - vIntegral[(size_t)Y0b * Stride + X1b] - vIntegral[(size_t)Y1b * Stride + X0b] + vIntegral[(size_t)Y0b * Stride + X0b] > 0;
			};
			const auto Supported = [&](int Index) {
				const int xx = Index % W, yy = Index / W;
				for(int Down = 1; Down <= 2; Down++)
					if(yy + Down < H && Rock(Index + Down * W))
						return true;
				return HookNear(xx, yy);
			};
			std::vector<int> vCost((size_t)W * H, 1 << 30);
			std::vector<int> vParent((size_t)W * H, -1);
			using SNode = std::pair<int, int>;
			std::priority_queue<SNode, std::vector<SNode>, std::greater<SNode>> Queue;
			vCost[SpawnIndex] = 0;
			Queue.push({0, SpawnIndex});
			int Reached = 0;
			while(!Queue.empty())
			{
				const SNode Top = Queue.top();
				Queue.pop();
				const int Cur = Top.second;
				if(Top.first > vCost[Cur])
					continue;
				Reached++;
				if(Cur == FinishIndex)
					break;
				const int cx = Cur % W, cy = Cur / W;
				const int aNext[4] = {cx > 0 ? Cur - 1 : -1, cx < W - 1 ? Cur + 1 : -1, cy > 0 ? Cur - W : -1, cy < H - 1 ? Cur + W : -1};
				for(const int Next : aNext)
				{
					if(Next < 0 || !Passable(Next))
						continue;
					const int NewCost = Top.first + (Supported(Next) ? 1 : 9);
					if(NewCost < vCost[Next])
					{
						vCost[Next] = NewCost;
						vParent[Next] = Cur;
						Queue.push({NewCost, Next});
					}
				}
			}
			if(vCost[FinishIndex] < (1 << 30))
			{
				int PathLength = 0, Unsupported = 0;
				for(int Cur = FinishIndex; Cur >= 0; Cur = vParent[Cur])
				{
					PathLength++;
					if(!Supported(Cur))
						Unsupported++;
				}
				const float Weight = (Fly || Duo) ? 0.4f : 4.0f;
				Score = 1000.0f - Weight * (float)Unsupported + 0.4f * (float)std::min(PathLength, W * 2);
				if(Unsupported > 12 && !Fly && !Duo)
					Score -= 400.0f;
			}
			else
				Score = 100.0f * (float)Reached / (float)std::max(1, AirCount);
		}
		const float AirFraction = (float)AirCount / (float)(W * H);
		const float FreezeFraction = (float)FreezeCount / (float)std::max(1, AirCount);
		Score += 100.0f - std::abs(AirFraction - 0.45f) * 200.0f;
		Score += 80.0f - std::abs(FreezeFraction - (Diff == 0 ? 0.2f : (Diff == 1 ? 0.15f : 0.11f))) * 300.0f;
		int Variety = 0;
		for(unsigned Mask = UsedMask; Mask; Mask >>= 1)
			Variety += Mask & 1u;
		Score += (float)Variety * 12.0f + (float)TeleUsed * 15.0f + (float)(Rng() % 1000) / 100.0f;
		if(Fly)
			Score += (float)std::min(DummyParts, 6) * 25.0f;
		if(Duo)
			Score += (float)std::min(DuoParts, 5) * 30.0f;
		// quality of the plan: no repetition, many different neighbours, a rising difficulty, the wanted share of fly and duo
		{
			const int N = (int)vPlan.size();
			if(N >= 3)
			{
				int aCount[NUM_SECTIONS] = {};
				std::vector<char> vBigram((size_t)NUM_SECTIONS * NUM_SECTIONS, 0);
				int SameAdj = 0, Bigrams = 0, FlyItems = 0, DuoItems = 0, MaxCount = 0;
				float Ramp = 0.0f;
				for(int i = 0; i < N; i++)
				{
					const int PlanId = std::clamp(vPlan[i].m_Id, 0, (int)NUM_SECTIONS - 1);
					MaxCount = std::max(MaxCount, ++aCount[PlanId]);
					FlyItems += IsFlyId(PlanId) ? 1 : 0;
					DuoItems += IsDuoId(PlanId) ? 1 : 0;
					Ramp += ((float)s_aHard[PlanId] - 3.0f) * ((float)i / (float)(N - 1) - 0.5f);
					if(i > 0)
					{
						const int Prev = std::clamp(vPlan[i - 1].m_Id, 0, (int)NUM_SECTIONS - 1);
						SameAdj += Prev == PlanId ? 1 : 0;
						char &Cell = vBigram[(size_t)Prev * NUM_SECTIONS + PlanId];
						if(!Cell)
						{
							Cell = 1;
							Bigrams++;
						}
					}
				}
				const bool SnakeStyle = Diff == 0;
				Score -= (SnakeStyle ? 6.0f : 35.0f) * (float)SameAdj;
				Score -= 220.0f * std::max(0.0f, (float)MaxCount / (float)N - (SnakeStyle ? 0.7f : 0.28f));
				Score += 5.0f * (float)Bigrams;
				Score += (Diff == 0 ? 40.0f : 90.0f) * Ramp / (float)N;
				const float FlyTarget = FlyLevel == 0 ? 0.08f : (FlyLevel == 1 ? 0.22f : 0.45f);
				const float DuoTarget = DuoLevel == 0 ? 0.0f : (DuoLevel == 1 ? 0.20f : 0.40f);
				Score -= 260.0f * std::abs((float)FlyItems / (float)N - FlyTarget);
				Score -= 260.0f * std::abs((float)DuoItems / (float)N - DuoTarget);
			}
		}
		if(Score > BestScore)
		{
			BestScore = Score;
			m_GeneratorSearch.m_vBestPlan = vPlan;
			m_GeneratorSearch.m_BestSeed = CurrentSeed;
			m_GeneratorSearch.m_Improvements++;
			vOutBuf = vBuf;
			vOutTeleType = vTeleType;
			vOutTeleNum = vTeleNum;
		}
	}
	}

	if(Stage != 2)
		return;

	// ---- hollow out: only a wall around the course is kept and the rest of the rock becomes empty ----
	// The walls are mostly unhookable with a few hookable patches, like in the maps that were studied.
	{
		// Novice with 1x1 blocks: the whole map is freeze (the sample of the map maker). The halls are lined with a wall of two
		// tiles (the sticks), all the rest of the rock behind them is freeze.
		const bool Sea = Diff == 0 && BaseB == 1 && !Part;
		if(Sea)
			HookPercent = 90;
		const int Wall = Sea ? 2 : BaseB;
		std::vector<unsigned char> vNew = vOutBuf;
		const auto IsRock = [&](int xx, int yy) {
			const unsigned char Tile = vOutBuf[(size_t)yy * W + xx];
			return Tile == TILE_SOLID || Tile == TILE_NOHOOK;
		};
		for(int yy = 0; yy < H; yy++)
		{
			for(int xx = 0; xx < W; xx++)
			{
				if(!IsRock(xx, yy))
					continue;
				if(xx < Wall || yy < Wall || xx >= W - Wall || yy >= H - Wall)
				{
					vNew[(size_t)yy * W + xx] = TILE_NOHOOK;
					continue;
				}
				bool Near = false;
				for(int dy = -Wall; dy <= Wall && !Near; dy++)
					for(int dx = -Wall; dx <= Wall && !Near; dx++)
					{
						const int nx = xx + dx, ny = yy + dy;
						if(nx >= 0 && ny >= 0 && nx < W && ny < H && !IsRock(nx, ny))
							Near = true;
					}
				if(!Near)
					vNew[(size_t)yy * W + xx] = Sea ? TILE_FREEZE : TILE_AIR;
				else if(vOutBuf[(size_t)yy * W + xx] == TILE_SOLID)
					vNew[(size_t)yy * W + xx] = (((unsigned)(xx / 4) * 7919u + (unsigned)(yy / 4) * 104729u + (unsigned)((xx / 4) * (yy / 4)) * 31u) % 100u < (unsigned)HookPercent) ? TILE_SOLID : TILE_NOHOOK;
			}
		}
		// freeze lines that hug the floors (and on brutal also the ceilings) of the halls in long runs,
		// only where the course really is and not in the empty rock that was hollowed out
		std::vector<unsigned char> vReach((size_t)W * H, 0);
		{
			std::vector<int> vStack;
			const int Seed = Part ? ((PartEntryC + PartEntryF) / 2) * W : [&]() {
				for(int i = 0; i < W * H; i++)
					if(vOutBuf[i] == (ENTITY_OFFSET + ENTITY_SPAWN))
						return i;
				return 0;
			}();
			vStack.push_back(Seed);
			vReach[Seed] = 1;
			while(!vStack.empty())
			{
				const int Cur = vStack.back();
				vStack.pop_back();
				const int cx = Cur % W, cy = Cur / W;
				const int aNext[4] = {cx > 0 ? Cur - 1 : -1, cx < W - 1 ? Cur + 1 : -1, cy > 0 ? Cur - W : -1, cy < H - 1 ? Cur + W : -1};
				for(const int Next : aNext)
				{
					const unsigned char Tile = Next >= 0 ? vOutBuf[Next] : (unsigned char)TILE_SOLID;
					if(Next >= 0 && !vReach[Next] && Tile != TILE_SOLID && Tile != TILE_NOHOOK && Tile != 250 && Tile != TILE_THROUGH_CUT)
					{
						vReach[Next] = 1;
						vStack.push_back(Next);
					}
				}
			}
		}
		if(Diff >= 1)
		{
			for(int Pass = 0; Pass < (Diff == 2 ? 2 : 1); Pass++)
			{
				const int Dy = Pass == 0 ? 1 : -1;
				int Run = 0;
				for(int yy = 3; yy < H - 3; yy++)
				{
					Run = 0;
					for(int xx = 14; xx < W - 14; xx++)
					{
						const bool Floor = vReach[(size_t)yy * W + xx] && vNew[(size_t)yy * W + xx] == TILE_AIR && vNew[(size_t)(yy + Dy) * W + xx] != TILE_AIR && vNew[(size_t)(yy + Dy) * W + xx] <= TILE_NOHOOK && vNew[(size_t)(yy + Dy) * W + xx] != 0;
						if(Run > 0 && Floor)
						{
							vNew[(size_t)yy * W + xx] = TILE_FREEZE;
							Run--;
						}
						else if(Run > 0)
							Run = 0;
						else if(Floor && Rand(0, 99) < (Diff == 2 ? 3 : 2))
							Run = Rand(8, 28);
					}
				}
			}
		}
		vOutBuf = vNew;
	}

	// ---- organic: small bumps on floors and ceilings so that the halls are not perfect boxes ----
	for(int Pass = 0; Pass < 2; Pass++)
	{
		for(int Dir = 0; Dir < 2; Dir++)
		{
			const int Dy = Dir == 0 ? 1 : -1; // where the rock is
			for(int yy = 4; yy < H - 4; yy++)
			{
				for(int xx = 4; xx < W - 8; xx++)
				{
					if(Rand(0, 99) >= 3)
						continue;
					const int Len = Rand(2, 5);
					bool Ok = true;
					for(int dx = 0; dx < Len && Ok; dx++)
					{
						const size_t Index = (size_t)yy * W + xx + dx;
						const unsigned char Below = vOutBuf[Index + (size_t)Dy * W];
						if(vOutBuf[Index] != TILE_AIR || vOutTeleType[Index] != 0 || (Below != TILE_SOLID && Below != TILE_NOHOOK))
							Ok = false;
						for(int Up = 1; Up <= 7 && Ok; Up++)
							if(yy - Dy * Up < 0 || yy - Dy * Up >= H || vOutBuf[(size_t)(yy - Dy * Up) * W + xx + dx] != TILE_AIR)
								Ok = false;
					}
					if(Ok)
						for(int dx = 0; dx < Len; dx++)
							vOutBuf[(size_t)yy * W + xx + dx] = vOutBuf[(size_t)(yy + Dy) * W + xx + dx];
				}
			}
		}
	}
	for(unsigned char &Tile : vOutBuf)
		if(Tile == 250)
			Tile = TILE_SOLID;

	// ---- hand the result to the job that builds it column by column ----
	SGeneratorJob &Job = m_GeneratorJob;
	Job = SGeneratorJob();
	Job.m_Running = true;
	Job.m_X0 = X0;
	Job.m_Y0 = Y0;
	Job.m_W = W;
	Job.m_H = H;
	Job.m_vTile = vOutBuf;
	Job.m_vTeleType = vOutTeleType;
	Job.m_vTeleNum = vOutTeleNum;
	Job.m_GameGroupIndex = std::find(Map()->m_vpGroups.begin(), Map()->m_vpGroups.end(), Map()->m_pGameGroup) - Map()->m_vpGroups.begin();
	Job.m_pTeleLayer = pTeleLayer;

	bool HasTele = false;
	for(const unsigned char Type : vOutTeleType)
		HasTele |= Type != 0;
	if(HasTele && !Job.m_pTeleLayer)
	{
		Job.m_pTeleLayer = std::make_shared<CLayerTele>(Map(), pGameLayer->m_Width, pGameLayer->m_Height);
		Map()->MakeTeleLayer(Job.m_pTeleLayer);
		Map()->m_pGameGroup->AddLayer(Job.m_pTeleLayer);
		Job.m_vpActions.push_back(std::make_shared<CEditorActionAddLayer>(Map(), Job.m_GameGroupIndex, (int)Map()->m_pGameGroup->m_vpLayers.size() - 1));
	}

	// the thinking itself already happened in the search, this is only the time the building is shown
	const float Area = (float)W * (float)H;
	Job.m_Duration = std::clamp(Area * 0.0015f, 2.0f, 8.0f);
}

// Applies the next columns of the running job to the layers. With Finish everything that is left is applied
// at once. When all columns are done the whole generation is recorded as one undo step.
void CEditor::StepGeneratorJob(bool Finish)
{
	SGeneratorJob &Job = m_GeneratorJob;
	if(!Job.m_Running)
		return;
	std::shared_ptr<CLayerTiles> pGameLayer = Map()->m_pGameLayer;
	if(!pGameLayer)
	{
		Job = SGeneratorJob();
		return;
	}

	const float Progress = Finish ? 1.0f : std::clamp(Job.m_Elapsed / Job.m_Duration, 0.0f, 1.0f);
	// ease in and out so that it looks like it first plans and then builds
	const float Eased = Progress * Progress * (3.0f - 2.0f * Progress);
	const int Target = Progress >= 1.0f ? Job.m_W : (int)(Eased * Job.m_W);
	for(int xx = Job.m_Revealed; xx < Target; xx++)
	{
		for(int y = 0; y < Job.m_H; y++)
		{
			const int LayerX = Job.m_X0 + xx, LayerY = Job.m_Y0 + y;
			const unsigned char NewTile = Job.m_vTile[(size_t)y * Job.m_W + xx];
			const CTile Old = pGameLayer->m_pTiles[(size_t)LayerY * pGameLayer->m_Width + LayerX];
			if(Job.m_pFrontLayer)
			{
				// written directly: the setters of the game and front layer change each other
				if(Old.m_Index != NewTile || Old.m_Flags != 0)
				{
					pGameLayer->CLayerTiles::SetTile(LayerX, LayerY, CTile{NewTile}); // NOLINT(bugprone-parent-virtual-call)
					Job.m_Changes++;
				}
				const unsigned char NewFront = Job.m_vFront[(size_t)y * Job.m_W + xx];
				const unsigned char NewFlags = Job.m_vFrontFlags[(size_t)y * Job.m_W + xx];
				const CTile OldFront = Job.m_pFrontLayer->m_pTiles[(size_t)LayerY * Job.m_pFrontLayer->m_Width + LayerX];
				if(OldFront.m_Index != NewFront || OldFront.m_Flags != NewFlags)
				{
					Job.m_pFrontLayer->CLayerTiles::SetTile(LayerX, LayerY, CTile{NewFront, NewFlags}); // NOLINT(bugprone-parent-virtual-call)
					Job.m_Changes++;
				}
			}
			else if(Old.m_Index != NewTile || Old.m_Flags != 0)
			{
				pGameLayer->SetTile(LayerX, LayerY, CTile{NewTile});
				Job.m_Changes++;
			}
			if(Job.m_pSwitchLayer)
			{
				const CSwitchTile New = Job.m_vSwitch[(size_t)y * Job.m_W + xx];
				const CSwitchTile OldSwitch = Job.m_pSwitchLayer->m_pSwitchTile[(size_t)LayerY * Job.m_pSwitchLayer->m_Width + LayerX];
				if(OldSwitch.m_Type != New.m_Type || (New.m_Type != 0 && (OldSwitch.m_Number != New.m_Number || OldSwitch.m_Flags != New.m_Flags || OldSwitch.m_Delay != New.m_Delay)))
				{
					Job.m_pSwitchLayer->SetSwitchTile(LayerX, LayerY, New);
					Job.m_Changes++;
				}
			}
			if(Job.m_pTeleLayer)
			{
				const int TeleIndex = LayerY * Job.m_pTeleLayer->m_Width + LayerX;
				const unsigned char NewType = Job.m_vTeleType[(size_t)y * Job.m_W + xx];
				const unsigned char NewNumber = Job.m_vTeleNum[(size_t)y * Job.m_W + xx];
				if(Job.m_pTeleLayer->m_pTeleTile[TeleIndex].m_Type != NewType || (NewType != 0 && Job.m_pTeleLayer->m_pTeleTile[TeleIndex].m_Number != NewNumber))
				{
					Job.m_pTeleLayer->SetTeleTile(LayerX, LayerY, NewType, NewNumber);
					Job.m_Changes++;
				}
			}
		}
	}
	Job.m_Revealed = Target;
	if(Job.m_Revealed < Job.m_W)
		return;

	if(Job.m_Changes > 0)
	{
		Job.m_vpActions.push_back(std::make_shared<CEditorBrushDrawAction>(Map(), Job.m_GameGroupIndex));
		char aDisplay[256];
		str_format(aDisplay, sizeof(aDisplay), "Generate DDRace gameplay (x%d)", Job.m_Changes);
		Map()->m_EditorHistory.RecordAction(std::make_shared<CEditorActionBulk>(Map(), Job.m_vpActions, aDisplay, true));
	}
	Job = SGeneratorJob();
}

void CEditor::AddQuadOrSound()
{
	std::shared_ptr<CLayer> pLayer = Map()->SelectedLayer(0);
	if(!pLayer)
		return;
	if(pLayer->m_Type != LAYERTYPE_QUADS && pLayer->m_Type != LAYERTYPE_SOUNDS)
		return;

	std::shared_ptr<CLayerGroup> pGroup = Map()->SelectedGroup();

	CScreenRect GroupRect = pGroup->Mapping();
	int x = GroupRect.m_TopLeft.x + GroupRect.Width() / 2;
	int y = GroupRect.m_TopLeft.y + GroupRect.Height() / 2;
	if(m_Dialog == DIALOG_NONE && CLineInput::GetActiveInput() == nullptr && Input()->KeyPress(KEY_Q) && Input()->ModifierIsPressed())
	{
		x += MapView()->MouseWorldPos().x - (MapView()->GetWorldOffset().x * pGroup->m_ParallaxX / 100) - pGroup->m_OffsetX;
		y += MapView()->MouseWorldPos().y - (MapView()->GetWorldOffset().y * pGroup->m_ParallaxY / 100) - pGroup->m_OffsetY;
	}

	if(pLayer->m_Type == LAYERTYPE_QUADS)
		Map()->m_EditorHistory.Execute(std::make_shared<CEditorActionNewEmptyQuad>(Map(), Map()->m_SelectedGroup, Map()->m_vSelectedLayers[0], x, y));
	else if(pLayer->m_Type == LAYERTYPE_SOUNDS)
		Map()->m_EditorHistory.Execute(std::make_shared<CEditorActionNewEmptySound>(Map(), Map()->m_SelectedGroup, Map()->m_vSelectedLayers[0], x, y));
}

void CEditor::AddGroup()
{
	Map()->NewGroup();
	Map()->m_SelectedGroup = Map()->m_vpGroups.size() - 1;
	Map()->m_EditorHistory.RecordAction(std::make_shared<CEditorActionGroup>(Map(), Map()->m_SelectedGroup, false));
}

void CEditor::AddSoundLayer()
{
	std::shared_ptr<CLayer> pSoundLayer = std::make_shared<CLayerSounds>(Map());
	Map()->m_vpGroups[Map()->m_SelectedGroup]->AddLayer(pSoundLayer);
	int LayerIndex = Map()->m_vpGroups[Map()->m_SelectedGroup]->m_vpLayers.size() - 1;
	Map()->SelectLayer(LayerIndex);
	Map()->m_vpGroups[Map()->m_SelectedGroup]->m_Collapse = false;
	Map()->m_EditorHistory.RecordAction(std::make_shared<CEditorActionAddLayer>(Map(), Map()->m_SelectedGroup, LayerIndex));
}

void CEditor::AddTileLayer()
{
	std::shared_ptr<CLayer> pTileLayer = std::make_shared<CLayerTiles>(Map(), Map()->m_pGameLayer->m_Width, Map()->m_pGameLayer->m_Height);
	Map()->m_vpGroups[Map()->m_SelectedGroup]->AddLayer(pTileLayer);
	int LayerIndex = Map()->m_vpGroups[Map()->m_SelectedGroup]->m_vpLayers.size() - 1;
	Map()->SelectLayer(LayerIndex);
	Map()->m_vpGroups[Map()->m_SelectedGroup]->m_Collapse = false;
	Map()->m_EditorHistory.RecordAction(std::make_shared<CEditorActionAddLayer>(Map(), Map()->m_SelectedGroup, LayerIndex));
}

void CEditor::AddQuadsLayer()
{
	std::shared_ptr<CLayer> pQuadLayer = std::make_shared<CLayerQuads>(Map());
	Map()->m_vpGroups[Map()->m_SelectedGroup]->AddLayer(pQuadLayer);
	int LayerIndex = Map()->m_vpGroups[Map()->m_SelectedGroup]->m_vpLayers.size() - 1;
	Map()->SelectLayer(LayerIndex);
	Map()->m_vpGroups[Map()->m_SelectedGroup]->m_Collapse = false;
	Map()->m_EditorHistory.RecordAction(std::make_shared<CEditorActionAddLayer>(Map(), Map()->m_SelectedGroup, LayerIndex));
}

void CEditor::AddSwitchLayer()
{
	std::shared_ptr<CLayer> pSwitchLayer = std::make_shared<CLayerSwitch>(Map(), Map()->m_pGameLayer->m_Width, Map()->m_pGameLayer->m_Height);
	Map()->MakeSwitchLayer(pSwitchLayer);
	Map()->m_vpGroups[Map()->m_SelectedGroup]->AddLayer(pSwitchLayer);
	int LayerIndex = Map()->m_vpGroups[Map()->m_SelectedGroup]->m_vpLayers.size() - 1;
	Map()->SelectLayer(LayerIndex);
	m_pBrush->Clear();
	Map()->m_EditorHistory.RecordAction(std::make_shared<CEditorActionAddLayer>(Map(), Map()->m_SelectedGroup, LayerIndex));
}

void CEditor::AddFrontLayer()
{
	std::shared_ptr<CLayer> pFrontLayer = std::make_shared<CLayerFront>(Map(), Map()->m_pGameLayer->m_Width, Map()->m_pGameLayer->m_Height);
	Map()->MakeFrontLayer(pFrontLayer);
	Map()->m_vpGroups[Map()->m_SelectedGroup]->AddLayer(pFrontLayer);
	int LayerIndex = Map()->m_vpGroups[Map()->m_SelectedGroup]->m_vpLayers.size() - 1;
	Map()->SelectLayer(LayerIndex);
	m_pBrush->Clear();
	Map()->m_EditorHistory.RecordAction(std::make_shared<CEditorActionAddLayer>(Map(), Map()->m_SelectedGroup, LayerIndex));
}

void CEditor::AddTuneLayer()
{
	std::shared_ptr<CLayer> pTuneLayer = std::make_shared<CLayerTune>(Map(), Map()->m_pGameLayer->m_Width, Map()->m_pGameLayer->m_Height);
	Map()->MakeTuneLayer(pTuneLayer);
	Map()->m_vpGroups[Map()->m_SelectedGroup]->AddLayer(pTuneLayer);
	int LayerIndex = Map()->m_vpGroups[Map()->m_SelectedGroup]->m_vpLayers.size() - 1;
	Map()->SelectLayer(LayerIndex);
	m_pBrush->Clear();
	Map()->m_EditorHistory.RecordAction(std::make_shared<CEditorActionAddLayer>(Map(), Map()->m_SelectedGroup, LayerIndex));
}

void CEditor::AddSpeedupLayer()
{
	std::shared_ptr<CLayer> pSpeedupLayer = std::make_shared<CLayerSpeedup>(Map(), Map()->m_pGameLayer->m_Width, Map()->m_pGameLayer->m_Height);
	Map()->MakeSpeedupLayer(pSpeedupLayer);
	Map()->m_vpGroups[Map()->m_SelectedGroup]->AddLayer(pSpeedupLayer);
	int LayerIndex = Map()->m_vpGroups[Map()->m_SelectedGroup]->m_vpLayers.size() - 1;
	Map()->SelectLayer(LayerIndex);
	m_pBrush->Clear();
	Map()->m_EditorHistory.RecordAction(std::make_shared<CEditorActionAddLayer>(Map(), Map()->m_SelectedGroup, LayerIndex));
}

void CEditor::AddTeleLayer()
{
	std::shared_ptr<CLayer> pTeleLayer = std::make_shared<CLayerTele>(Map(), Map()->m_pGameLayer->m_Width, Map()->m_pGameLayer->m_Height);
	Map()->MakeTeleLayer(pTeleLayer);
	Map()->m_vpGroups[Map()->m_SelectedGroup]->AddLayer(pTeleLayer);
	int LayerIndex = Map()->m_vpGroups[Map()->m_SelectedGroup]->m_vpLayers.size() - 1;
	Map()->SelectLayer(LayerIndex);
	m_pBrush->Clear();
	Map()->m_EditorHistory.RecordAction(std::make_shared<CEditorActionAddLayer>(Map(), Map()->m_SelectedGroup, LayerIndex));
}

bool CEditor::IsNonGameTileLayerSelected() const
{
	std::shared_ptr<CLayer> pLayer = Map()->SelectedLayer(0);
	if(!pLayer)
		return false;
	if(pLayer->m_Type != LAYERTYPE_TILES)
		return false;
	if(
		pLayer == Map()->m_pGameLayer ||
		pLayer == Map()->m_pFrontLayer ||
		pLayer == Map()->m_pSwitchLayer ||
		pLayer == Map()->m_pTeleLayer ||
		pLayer == Map()->m_pSpeedupLayer ||
		pLayer == Map()->m_pTuneLayer)
		return false;

	return true;
}

void CEditor::LayerSelectImage()
{
	if(!IsNonGameTileLayerSelected())
		return;

	std::shared_ptr<CLayer> pLayer = Map()->SelectedLayer(0);
	std::shared_ptr<CLayerTiles> pTiles = std::static_pointer_cast<CLayerTiles>(pLayer);

	static SLayerPopupContext s_LayerPopupContext = {};
	s_LayerPopupContext.m_pEditor = this;
	Ui()->DoPopupMenu(&s_LayerPopupContext, Ui()->MouseX(), Ui()->MouseY(), 150, 300, &s_LayerPopupContext, PopupLayer);
	PopupSelectImageInvoke(pTiles->m_Image, Ui()->MouseX(), Ui()->MouseY());
}

void CEditor::MapDetails()
{
	const CUIRect *pScreen = Ui()->Screen();
	Map()->m_MapInfoTmp.Copy(Map()->m_MapInfo);
	static SPopupMenuId s_PopupMapInfoId;
	constexpr float PopupWidth = 400.0f;
	constexpr float PopupHeight = 170.0f;
	Ui()->DoPopupMenu(
		&s_PopupMapInfoId,
		pScreen->w / 2.0f - PopupWidth / 2.0f,
		pScreen->h / 2.0f - PopupHeight / 2.0f,
		PopupWidth,
		PopupHeight,
		this,
		PopupMapInfo);
	Ui()->SetActiveItem(nullptr);
}

void CEditor::GotoPosition()
{
	static SPopupMenuId s_PopupGotoId;
	Ui()->DoPopupMenu(&s_PopupGotoId, Ui()->MouseX(), Ui()->MouseY(), 120.0f, 52.0f, this, PopupGoto);
	Ui()->SetActiveItem(nullptr);
}

void CEditor::DeleteSelectedLayer()
{
	std::shared_ptr<CLayer> pCurrentLayer = Map()->SelectedLayer(0);
	if(!pCurrentLayer)
		return;
	if(Map()->m_pGameLayer == pCurrentLayer)
		return;

	Map()->m_EditorHistory.RecordAction(std::make_shared<CEditorActionDeleteLayer>(Map(), Map()->m_SelectedGroup, Map()->m_vSelectedLayers[0]));

	if(pCurrentLayer == Map()->m_pFrontLayer)
		Map()->m_pFrontLayer = nullptr;
	if(pCurrentLayer == Map()->m_pTeleLayer)
		Map()->m_pTeleLayer = nullptr;
	if(pCurrentLayer == Map()->m_pSpeedupLayer)
		Map()->m_pSpeedupLayer = nullptr;
	if(pCurrentLayer == Map()->m_pSwitchLayer)
		Map()->m_pSwitchLayer = nullptr;
	if(pCurrentLayer == Map()->m_pTuneLayer)
		Map()->m_pTuneLayer = nullptr;
	Map()->m_vpGroups[Map()->m_SelectedGroup]->DeleteLayer(Map()->m_vSelectedLayers[0]);

	Map()->SelectPreviousLayer();
}

void CEditor::TestMapLocally()
{
	const char *pFilenameNoMaps = str_startswith(Map()->m_aFilename, "maps/");
	if(!pFilenameNoMaps)
	{
		ShowFileDialogError("The map isn't saved in the maps/ folder. It must be saved there to load on the server.");
		return;
	}

	char aFilenameNoExt[IO_MAX_PATH_LENGTH];
	fs_split_file_extension(pFilenameNoMaps, aFilenameNoExt, sizeof(aFilenameNoExt));

	if(Client()->RconAuthed())
	{
		if(net_addr_is_local(&Client()->ServerAddress()))
		{
			OnClose();
			g_Config.m_ClEditor = 0;
			char aMapChange[IO_MAX_PATH_LENGTH + 64];
			str_format(aMapChange, sizeof(aMapChange), "change_map %s", aFilenameNoExt);
			Client()->Rcon(aMapChange);
			return;
		}
	}

	CGameClient *pGameClient = (CGameClient *)Kernel()->RequestInterface<IGameClient>();
	if(pGameClient->m_LocalServer.IsServerRunning())
	{
		m_PopupEventType = CEditor::POPEVENT_RESTART_SERVER;
		m_PopupEventActivated = true;
	}
	else
	{
		char aMapChange[IO_MAX_PATH_LENGTH + 64];
		str_format(aMapChange, sizeof(aMapChange), "change_map %s", aFilenameNoExt);
		if(pGameClient->m_LocalServer.RunServer({"sv_register 0", aMapChange}))
		{
			OnClose();
			g_Config.m_ClEditor = 0;
			pGameClient->m_LocalServer.Connect();
		}
		else
		{
			ShowFileDialogError("Local server could not be started.");
		}
	}
}
