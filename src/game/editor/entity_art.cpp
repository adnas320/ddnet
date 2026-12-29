// A picture out of blocks with a size chosen in tiles. Either out of design tiles, with a tileset of the
// picture's own colors which is made here and embedded into the map, or out of the blocks which the
// entities show (game, teleporter, switch and tune tiles).
#include "editor.h"

#include <base/str.h>

#include <engine/graphics.h>
#include <engine/storage.h>

#include <game/editor/mapitems/image.h>
#include <game/editor/mapitems/layer_game.h>
#include <game/editor/mapitems/layer_group.h>
#include <game/editor/mapitems/layer_switch.h>
#include <game/editor/mapitems/layer_tele.h>
#include <game/editor/mapitems/layer_tiles.h>
#include <game/editor/mapitems/layer_tune.h>
#include <game/mapitems.h>

#include <algorithm>
#include <array>
#include <cmath>

namespace
{
	enum
	{
		ART_LAYER_GAME = 0,
		ART_LAYER_TELE,
		ART_LAYER_SWITCH,
		ART_LAYER_TUNE,
		NUM_ART_LAYERS,
	};

	struct CArtTile
	{
		int m_Layer;
		unsigned char m_Index;
		unsigned char m_aColor[4]; // mean color of the tile in the entities textures
		const char *m_pName;
	};

	constexpr const char *ART_LAYERS[NUM_ART_LAYERS] = {"Game", "Теле", "Свитч", "Тюн"};

	constexpr CArtTile ART_TILES[] = {
		{ART_LAYER_GAME, TILE_SOLID, {137, 125, 95, 255}, "Хук"},
		{ART_LAYER_GAME, TILE_NOHOOK, {113, 114, 120, 255}, "Не хук"},
		{ART_LAYER_GAME, TILE_DEATH, {208, 57, 57, 160}, "Килл"},
		{ART_LAYER_GAME, TILE_FREEZE, {0, 0, 0, 122}, "Фриз"},
		{ART_LAYER_GAME, TILE_DFREEZE, {0, 0, 0, 191}, "Дип"},
		{ART_LAYER_GAME, TILE_UNFREEZE, {8, 8, 8, 63}, "Анфриз"},
		{ART_LAYER_GAME, TILE_JUMP, {189, 223, 237, 112}, "Прыжки"},
		{ART_LAYER_GAME, TILE_DUNFREEZE, {251, 116, 22, 55}, "Андип"},
		{ART_LAYER_GAME, TILE_EHOOK_ENABLE, {84, 188, 84, 148}, "Эндхук"},
		{ART_LAYER_GAME, TILE_REFILL_JUMPS, {193, 193, 193, 77}, "Рефилл"},
		{ART_LAYER_GAME, TILE_STOP, {183, 207, 192, 94}, "Стопер"},
		{ART_LAYER_GAME, TILE_NPC, {140, 32, 80, 173}, "Без колл."},
		{ART_LAYER_GAME, TILE_UNLIMITED_JUMPS_DISABLE, {196, 88, 93, 186}, "Беск. выкл"},
		{ART_LAYER_GAME, TILE_UNLIMITED_JUMPS_ENABLE, {99, 188, 122, 169}, "Беск. вкл"},
		{ART_LAYER_TELE, TILE_TELEINEVIL, {145, 31, 31, 144}, "Красный"},
		{ART_LAYER_TELE, TILE_TELEINWEAPON, {89, 145, 33, 145}, "Оружия"},
		{ART_LAYER_TELE, TILE_TELEINHOOK, {142, 87, 31, 145}, "Хука"},
		{ART_LAYER_TELE, TILE_TELEIN, {31, 31, 145, 144}, "Вход"},
		{ART_LAYER_TELE, TILE_TELEOUT, {167, 167, 15, 121}, "Выход"},
		{ART_LAYER_SWITCH, TILE_FREEZE, {131, 134, 160, 185}, "Фриз"},
		{ART_LAYER_SWITCH, TILE_DFREEZE, {161, 134, 161, 185}, "Дип"},
		{ART_LAYER_SWITCH, TILE_DUNFREEZE, {242, 143, 75, 160}, "Андип"},
		{ART_LAYER_SWITCH, TILE_HIT_ENABLE, {96, 159, 72, 169}, "Удар вкл"},
		{ART_LAYER_SWITCH, TILE_HIT_DISABLE, {192, 64, 53, 185}, "Удар выкл"},
		{ART_LAYER_SWITCH, TILE_ALLOW_TELE_GUN, {254, 217, 131, 122}, "Телеган"},
		{ART_LAYER_SWITCH, TILE_ALLOW_BLUE_TELE_GUN, {141, 183, 255, 122}, "Синий ган"},
		{ART_LAYER_SWITCH, TILE_LUNFREEZE, {75, 181, 165, 160}, "Лайв анфр."},
		{ART_LAYER_TUNE, TILE_TUNE, {113, 113, 226, 120}, "Тюн-зона"},
	};
	constexpr int NUM_ART_TILES = std::size(ART_TILES);
	static_assert(NUM_ART_TILES <= CEditor::MAX_ENTITY_ART_TILES);
	constexpr unsigned char ART_AIR = 255;

	// what the entity tiles lie on in the preview and in a new map
	constexpr float ART_BACK[3] = {70.0f, 80.0f, 100.0f};

	constexpr int ENTITY_ART_MAX = 10000;
	constexpr int64_t ENTITY_ART_MAX_CELLS = 36 * 1000 * 1000; // more would not fit into the memory
	constexpr int ENTITY_ART_BRUSH_MAX = 1000;
	constexpr int ENTITY_ART_ANALYSIS = 560;

	float Luma(const float *pColor)
	{
		return 0.299f * pColor[0] + 0.587f * pColor[1] + 0.114f * pColor[2];
	}

	// CIELAB, distances in it are close to what the eye sees
	std::array<float, 3> Lab(const float *pColor)
	{
		float aLinear[3];
		for(int i = 0; i < 3; i++)
		{
			const float C = std::clamp(pColor[i] / 255.0f, 0.0f, 1.0f);
			aLinear[i] = C <= 0.04045f ? C / 12.92f : std::pow((C + 0.055f) / 1.055f, 2.4f);
		}
		const auto F = [](float T) { return T > 0.008856f ? std::cbrt(T) : 7.787f * T + 16.0f / 116.0f; };
		const float X = F((0.4124f * aLinear[0] + 0.3576f * aLinear[1] + 0.1805f * aLinear[2]) / 0.95047f);
		const float Y = F(0.2126f * aLinear[0] + 0.7152f * aLinear[1] + 0.0722f * aLinear[2]);
		const float Z = F((0.0193f * aLinear[0] + 0.1192f * aLinear[1] + 0.9505f * aLinear[2]) / 1.08883f);
		return {116.0f * Y - 16.0f, 500.0f * (X - Y), 200.0f * (Y - Z)};
	}

	float Distance(const std::array<float, 3> &A, const std::array<float, 3> &B)
	{
		return std::sqrt((A[0] - B[0]) * (A[0] - B[0]) + (A[1] - B[1]) * (A[1] - B[1]) + (A[2] - B[2]) * (A[2] - B[2]));
	}

	void TileColor(const CArtTile &Tile, float *pOut)
	{
		const float A = Tile.m_aColor[3] / 255.0f;
		for(int i = 0; i < 3; i++)
			pOut[i] = Tile.m_aColor[i] * A + ART_BACK[i] * (1.0f - A);
	}

	// mean color and opacity of the part of the picture which one cell of a W x H grid covers
	void CellColor(const CImageInfo &Image, int x, int y, int W, int H, float *pOut)
	{
		const size_t Y0 = (size_t)y * Image.m_Height / H;
		const size_t Y1 = std::max(Y0 + 1, (size_t)(y + 1) * Image.m_Height / H);
		const size_t X0 = (size_t)x * Image.m_Width / W;
		const size_t X1 = std::max(X0 + 1, (size_t)(x + 1) * Image.m_Width / W);
		double aSum[3] = {0.0, 0.0, 0.0};
		double Alpha = 0.0;
		for(size_t SY = Y0; SY < Y1; SY++)
		{
			for(size_t SX = X0; SX < X1; SX++)
			{
				const ColorRGBA Color = Image.PixelColor(SX, SY);
				aSum[0] += Color.r * Color.a;
				aSum[1] += Color.g * Color.a;
				aSum[2] += Color.b * Color.a;
				Alpha += Color.a;
			}
		}
		for(int c = 0; c < 3; c++)
			pOut[c] = Alpha > 0.0 ? (float)(aSum[c] / Alpha * 255.0) : 0.0f;
		pOut[3] = (float)(Alpha / (double)((X1 - X0) * (Y1 - Y0)));
	}
}

int CEditor::EntityArtWidth() const
{
	return std::clamp(m_EntityArtWidth, 1, ENTITY_ART_MAX);
}

int CEditor::EntityArtHeight() const
{
	// height 0 keeps the proportions of the picture
	int Height = m_EntityArtHeight;
	if(Height <= 0)
		Height = m_EntityArtImage.m_Width == 0 ? 1 : (int)std::round((float)EntityArtWidth() * m_EntityArtImage.m_Height / m_EntityArtImage.m_Width);
	return std::clamp(Height, 1, (int)std::min<int64_t>(ENTITY_ART_MAX, ENTITY_ART_MAX_CELLS / EntityArtWidth()));
}

// Finds what of the picture is left out: the background and the areas which were clicked away.
void CEditor::EntityArtAnalyze()
{
	const CImageInfo &Image = m_EntityArtImage;
	const int Width = EntityArtWidth();
	const int Height = EntityArtHeight();
	const float Fit = std::min(1.0f, (float)ENTITY_ART_ANALYSIS / std::max(Width, Height));
	const int W = std::max(1, (int)(Width * Fit)), H = std::max(1, (int)(Height * Fit));
	m_EntityArtMaskW = W;
	m_EntityArtMaskH = H;
	m_vEntityArtMask.assign((size_t)W * H, 0);

	std::vector<std::array<float, 3>> vLab((size_t)W * H);
	std::vector<float> vLuma((size_t)W * H);
	for(int y = 0; y < H; y++)
	{
		for(int x = 0; x < W; x++)
		{
			float aCell[4];
			CellColor(Image, x, y, W, H, aCell);
			vLab[(size_t)y * W + x] = Lab(aCell);
			vLuma[(size_t)y * W + x] = Luma(aCell);
			if(aCell[3] < 0.5f)
				m_vEntityArtMask[(size_t)y * W + x] = 1;
		}
	}

	const float Tolerance = 3.0f + m_EntityArtTolerance * 0.3f;
	std::vector<int> vStack;
	const auto Flood = [&](const auto &&Accept) {
		while(!vStack.empty())
		{
			const int Cell = vStack.back();
			vStack.pop_back();
			const int x = Cell % W, y = Cell / W;
			const int aaNext[4][2] = {{x + 1, y}, {x - 1, y}, {x, y + 1}, {x, y - 1}};
			for(const auto &aNext : aaNext)
			{
				if(aNext[0] < 0 || aNext[0] >= W || aNext[1] < 0 || aNext[1] >= H)
					continue;
				const int Next = aNext[1] * W + aNext[0];
				if(m_vEntityArtMask[Next] || !Accept(Cell, Next))
					continue;
				m_vEntityArtMask[Next] = 1;
				vStack.push_back(Next);
			}
		}
	};

	if(m_EntityArtRemoveBack)
	{
		// the colors which cover much of the frame of the picture are taken as background
		std::vector<int> vFrame;
		for(int x = 0; x < W; x++)
		{
			vFrame.push_back(x);
			vFrame.push_back((H - 1) * W + x);
		}
		for(int y = 1; y < H - 1; y++)
		{
			vFrame.push_back(y * W);
			vFrame.push_back(y * W + W - 1);
		}
		std::vector<std::pair<int, int>> vClusters; // first cell and how many frame cells look like it
		for(const int Cell : vFrame)
		{
			auto It = std::find_if(vClusters.begin(), vClusters.end(), [&](const std::pair<int, int> &Cluster) { return Distance(vLab[Cluster.first], vLab[Cell]) < Tolerance; });
			if(It != vClusters.end())
				It->second++;
			else if(vClusters.size() < 64)
				vClusters.emplace_back(Cell, 1);
		}
		std::vector<std::array<float, 3>> vBack;
		for(const auto &[Cell, Count] : vClusters)
		{
			if(Count * 100 >= (int)vFrame.size() * 14)
				vBack.push_back(vLab[Cell]);
		}
		const auto NearBack = [&](int Cell) {
			float Best = 1000.0f;
			for(const auto &Color : vBack)
				Best = std::min(Best, Distance(Color, vLab[Cell]));
			return Best;
		};
		for(const int Cell : vFrame)
		{
			if(NearBack(Cell) < Tolerance)
			{
				m_vEntityArtMask[Cell] = 1;
				vStack.push_back(Cell);
			}
		}
		// small steps are followed further, so a gradient behind the subject is removed as well
		Flood([&](int From, int To) {
			const float Back = NearBack(To);
			return Back < Tolerance || (Back < Tolerance * 2.2f && Distance(vLab[From], vLab[To]) < Tolerance * 0.35f);
		});

		// The light seam which the old background leaves around the subject: cells at the border which
		// look much more like the background than what lies further in. The texture itself stays.
		const unsigned char Seam = m_EntityArtSoftEdge && m_EntityArtDesign ? 2 : 1;
		for(int Pass = 0; Pass < 2; Pass++)
		{
			std::vector<int> vSeam;
			for(int y = 0; y < H; y++)
			{
				for(int x = 0; x < W; x++)
				{
					const int Cell = y * W + x;
					if(m_vEntityArtMask[Cell])
						continue;
					bool Border = false;
					float Inner = 0.0f;
					for(int ny = std::max(0, y - 3); ny <= std::min(H - 1, y + 3); ny++)
					{
						for(int nx = std::max(0, x - 3); nx <= std::min(W - 1, x + 3); nx++)
						{
							if(m_vEntityArtMask[ny * W + nx])
								Border |= std::abs(nx - x) <= 1 && std::abs(ny - y) <= 1;
							else
								Inner = std::max(Inner, NearBack(ny * W + nx));
						}
					}
					const float Own = NearBack(Cell);
					if(Border && Own < 45.0f && Own < Inner * 0.6f)
						vSeam.push_back(Cell);
				}
			}
			for(const int Cell : vSeam)
				m_vEntityArtMask[Cell] = Seam;
		}
	}

	// what was clicked away or filled in the preview, in the order of the clicks
	m_vEntityArtOverlay.assign(m_vEntityArtMask.size(), -1);
	std::vector<unsigned char> vDone;
	for(const CEntityArtOp &Op : m_vEntityArtOps)
	{
		if(Op.m_Type == ENTITY_ART_FILL_EMPTY)
		{
			for(size_t i = 0; i < m_vEntityArtMask.size(); i++)
			{
				if(m_vEntityArtMask[i])
				{
					m_vEntityArtMask[i] = 0;
					m_vEntityArtOverlay[i] = Op.m_Value;
				}
			}
			continue;
		}
		if(Op.m_Type == ENTITY_ART_ERASE_ALIKE)
		{
			const int Cell = std::clamp((int)(Op.m_Pos.y * H), 0, H - 1) * W + std::clamp((int)(Op.m_Pos.x * W), 0, W - 1);
			if(m_vEntityArtMask[Cell])
				continue;
			const int Overlay = m_vEntityArtOverlay[Cell];
			for(size_t i = 0; i < m_vEntityArtMask.size(); i++)
			{
				if(!m_vEntityArtMask[i] && m_vEntityArtOverlay[i] == Overlay && (Overlay >= 0 || Distance(vLab[Cell], vLab[i]) < Tolerance))
				{
					m_vEntityArtMask[i] = 1;
					m_vEntityArtOverlay[i] = -1;
				}
			}
			continue;
		}
		const int x = std::clamp((int)(Op.m_Pos.x * W), 0, W - 1), y = std::clamp((int)(Op.m_Pos.y * H), 0, H - 1);
		const int Seed = y * W + x;
		const unsigned char SeedMask = m_vEntityArtMask[Seed];
		const int SeedOverlay = m_vEntityArtOverlay[Seed];
		if(Op.m_Type == ENTITY_ART_ERASE && SeedMask)
			continue;
		// an area is what is connected and looks alike, empty places too
		vDone.assign(m_vEntityArtMask.size(), 0);
		vStack.assign(1, Seed);
		vDone[Seed] = 1;
		while(!vStack.empty())
		{
			const int Cell = vStack.back();
			vStack.pop_back();
			if(Op.m_Type == ENTITY_ART_ERASE)
			{
				m_vEntityArtMask[Cell] = 1;
				m_vEntityArtOverlay[Cell] = -1;
			}
			else
			{
				m_vEntityArtMask[Cell] = 0;
				m_vEntityArtOverlay[Cell] = Op.m_Value;
			}
			const int cx = Cell % W, cy = Cell / W;
			const int aaNext[4][2] = {{cx + 1, cy}, {cx - 1, cy}, {cx, cy + 1}, {cx, cy - 1}};
			for(const auto &aNext : aaNext)
			{
				if(aNext[0] < 0 || aNext[0] >= W || aNext[1] < 0 || aNext[1] >= H)
					continue;
				const int Next = aNext[1] * W + aNext[0];
				if(vDone[Next] || m_vEntityArtMask[Next] != SeedMask)
					continue;
				if(!SeedMask && (m_vEntityArtOverlay[Next] != SeedOverlay || (SeedOverlay < 0 && Distance(vLab[Seed], vLab[Next]) >= Tolerance)))
					continue;
				vDone[Next] = 1;
				vStack.push_back(Next);
			}
		}
	}

	// the range of brightness of what is left, to stretch it over the range of the blocks
	std::vector<float> vKept;
	for(size_t i = 0; i < m_vEntityArtMask.size(); i++)
		if(!m_vEntityArtMask[i])
			vKept.push_back(vLuma[i]);
	std::sort(vKept.begin(), vKept.end());
	m_EntityArtLumaMin = vKept.empty() ? 0.0f : vKept[vKept.size() * 2 / 100];
	m_EntityArtLumaMax = vKept.empty() ? 255.0f : vKept[(vKept.size() - 1) * 98 / 100];
}

// The colors of the design tileset: the ones of the picture, split into boxes and then refined.
void CEditor::EntityArtPalette()
{
	const int W = m_EntityArtMaskW, H = m_EntityArtMaskH;
	std::vector<std::array<float, 3>> vSamples;
	const int Step = std::max(1, W * H / 40000);
	for(int i = 0; i < W * H; i += Step)
	{
		if(m_vEntityArtMask[i] || m_vEntityArtOverlay[i] >= 0)
			continue;
		float aCell[4];
		CellColor(m_EntityArtImage, i % W, i / W, W, H, aCell);
		if(aCell[3] >= 0.5f)
			vSamples.push_back({aCell[0], aCell[1], aCell[2]});
	}

	// the colors of the fills are taken as they are
	std::vector<std::array<float, 3>> vPalette;
	for(const CEntityArtOp &Op : m_vEntityArtOps)
	{
		if((Op.m_Type != ENTITY_ART_FILL && Op.m_Type != ENTITY_ART_FILL_EMPTY) || vPalette.size() >= 32)
			continue;
		const std::array<float, 3> Color = {(float)((Op.m_Value >> 16) & 255), (float)((Op.m_Value >> 8) & 255), (float)(Op.m_Value & 255)};
		if(std::find(vPalette.begin(), vPalette.end(), Color) == vPalette.end())
			vPalette.push_back(Color);
	}
	const size_t NumFixed = vPalette.size();
	const size_t Wanted = std::clamp(m_EntityArtColors, 2, 255 - (int)NumFixed);

	struct CBox
	{
		size_t m_Begin;
		size_t m_End;
		int m_Axis;
		float m_Score;
	};
	const auto MakeBox = [&](size_t Begin, size_t End) {
		float aMin[3] = {255.0f, 255.0f, 255.0f}, aMax[3] = {0.0f, 0.0f, 0.0f};
		for(size_t i = Begin; i < End; i++)
			for(int c = 0; c < 3; c++)
			{
				aMin[c] = std::min(aMin[c], vSamples[i][c]);
				aMax[c] = std::max(aMax[c], vSamples[i][c]);
			}
		CBox Box{Begin, End, 0, 0.0f};
		for(int c = 1; c < 3; c++)
			if(aMax[c] - aMin[c] > aMax[Box.m_Axis] - aMin[Box.m_Axis])
				Box.m_Axis = c;
		Box.m_Score = End - Begin < 2 ? 0.0f : (aMax[Box.m_Axis] - aMin[Box.m_Axis]) * std::sqrt((float)(End - Begin));
		return Box;
	};
	std::vector<CBox> vBoxes;
	if(!vSamples.empty())
		vBoxes.push_back(MakeBox(0, vSamples.size()));
	while(!vBoxes.empty() && vBoxes.size() < Wanted)
	{
		const auto It = std::max_element(vBoxes.begin(), vBoxes.end(), [](const CBox &A, const CBox &B) { return A.m_Score < B.m_Score; });
		if(It->m_Score <= 0.0f)
			break;
		const CBox Box = *It;
		const size_t Middle = (Box.m_Begin + Box.m_End) / 2;
		std::nth_element(vSamples.begin() + Box.m_Begin, vSamples.begin() + Middle, vSamples.begin() + Box.m_End, [&](const std::array<float, 3> &A, const std::array<float, 3> &B) { return A[Box.m_Axis] < B[Box.m_Axis]; });
		*It = MakeBox(Box.m_Begin, Middle);
		vBoxes.push_back(MakeBox(Middle, Box.m_End));
	}
	for(const CBox &Box : vBoxes)
	{
		std::array<float, 3> Sum = {0.0f, 0.0f, 0.0f};
		for(size_t i = Box.m_Begin; i < Box.m_End; i++)
			for(int c = 0; c < 3; c++)
				Sum[c] += vSamples[i][c];
		for(float &Value : Sum)
			Value /= (float)(Box.m_End - Box.m_Begin);
		vPalette.push_back(Sum);
	}

	// every color moves into the middle of the samples which are nearest to it
	for(int Round = 0; Round < 4 && vPalette.size() > NumFixed; Round++)
	{
		std::vector<std::array<float, 4>> vSum(vPalette.size(), {0.0f, 0.0f, 0.0f, 0.0f});
		for(const auto &Sample : vSamples)
		{
			size_t Best = 0;
			float BestDistance = 1e9f;
			for(size_t i = 0; i < vPalette.size(); i++)
			{
				const float R = Sample[0] - vPalette[i][0], G = Sample[1] - vPalette[i][1], B = Sample[2] - vPalette[i][2];
				const float Dist = 2.0f * R * R + 4.0f * G * G + 3.0f * B * B;
				if(Dist < BestDistance)
				{
					BestDistance = Dist;
					Best = i;
				}
			}
			for(int c = 0; c < 3; c++)
				vSum[Best][c] += Sample[c];
			vSum[Best][3] += 1.0f;
		}
		for(size_t i = NumFixed; i < vPalette.size(); i++)
			if(vSum[i][3] > 0.0f)
				for(int c = 0; c < 3; c++)
					vPalette[i][c] = vSum[i][c] / vSum[i][3];
	}

	// in order: the grays from dark to light, then one hue after the other, each from dark to light
	const auto Order = [](const std::array<float, 3> &Color) {
		const std::array<float, 3> Value = Lab(Color.data());
		const float Chroma = std::sqrt(Value[1] * Value[1] + Value[2] * Value[2]);
		int Hue = 0;
		if(Chroma >= 9.0f)
		{
			// red comes first, then orange, yellow, green, blue and violet
			const float Turn = std::atan2(Value[2], Value[1]) / (2.0f * pi);
			Hue = 1 + (int)((Turn + 1.04f) * 12.0f) % 12;
		}
		return std::make_pair(Hue, Value[0]);
	};
	std::sort(vPalette.begin(), vPalette.end(), [&](const std::array<float, 3> &A, const std::array<float, 3> &B) { return Order(A) < Order(B); });

	m_vEntityArtPalette.clear();
	for(const auto &Color : vPalette)
		m_vEntityArtPalette.emplace_back(std::round(Color[0]) / 255.0f, std::round(Color[1]) / 255.0f, std::round(Color[2]) / 255.0f, 1.0f);
}

// Chooses a block for every cell of a W x H picture, ART_AIR where nothing is set. The values are
// colors of the palette in the design mode and entries of ART_TILES otherwise.
void CEditor::EntityArtConvert(int W, int H, std::vector<unsigned char> &vOut) const
{
	vOut.assign((size_t)W * H, ART_AIR);
	if(m_vEntityArtMask.empty())
		return;

	const bool Design = m_EntityArtDesign;
	std::vector<std::array<float, 3>> vColors;
	std::vector<bool> vUse;
	if(Design)
	{
		for(const ColorRGBA &Color : m_vEntityArtPalette)
		{
			vColors.push_back({Color.r * 255.0f, Color.g * 255.0f, Color.b * 255.0f});
			vUse.push_back(true);
		}
	}
	else
	{
		for(int i = 0; i < NUM_ART_TILES; i++)
		{
			std::array<float, 3> Color;
			TileColor(ART_TILES[i], Color.data());
			vColors.push_back(Color);
			vUse.push_back(!m_aEntityArtOff[i]);
		}
	}
	float BlockMin = 255.0f, BlockMax = 0.0f;
	bool Any = false;
	std::vector<std::array<float, 3>> vColorLab;
	for(size_t i = 0; i < vColors.size(); i++)
	{
		vColorLab.push_back(Lab(vColors[i].data()));
		if(!vUse[i])
			continue;
		Any = true;
		BlockMin = std::min(BlockMin, Luma(vColors[i].data()));
		BlockMax = std::max(BlockMax, Luma(vColors[i].data()));
	}
	if(!Any)
		return;

	// the nearest block of every color of a coarse cube, filled when it is first needed
	std::vector<int16_t> vNearest(32 * 32 * 32, -1);
	const auto Nearest = [&](const float *pColor) {
		int aIndex[3];
		for(int c = 0; c < 3; c++)
			aIndex[c] = std::clamp((int)pColor[c], 0, 255) / 8;
		int16_t &Entry = vNearest[(aIndex[0] << 10) | (aIndex[1] << 5) | aIndex[2]];
		if(Entry < 0)
		{
			const float aCenter[3] = {aIndex[0] * 8.0f + 4.0f, aIndex[1] * 8.0f + 4.0f, aIndex[2] * 8.0f + 4.0f};
			const std::array<float, 3> Center = Lab(aCenter);
			float Best = 1e9f;
			for(size_t i = 0; i < vColorLab.size(); i++)
			{
				const float Dist = Distance(Center, vColorLab[i]);
				if(vUse[i] && Dist < Best)
				{
					Best = Dist;
					Entry = (int16_t)i;
				}
			}
		}
		return (int)Entry;
	};
	// the block of a fill
	const auto Fill = [&](int Value) {
		if(!Design)
			return Value;
		const float aColor[3] = {(float)((Value >> 16) & 255), (float)((Value >> 8) & 255), (float)(Value & 255)};
		return Nearest(aColor);
	};

	const float Range = std::max(1.0f, m_EntityArtLumaMax - m_EntityArtLumaMin);
	// the error which is spread to the neighbors, only the current and the next row are kept
	std::vector<float> vRow((size_t)(W + 2) * 3, 0.0f), vNext((size_t)(W + 2) * 3, 0.0f);
	for(int y = 0; y < H; y++)
	{
		std::swap(vRow, vNext);
		std::fill(vNext.begin(), vNext.end(), 0.0f);
		const int MaskY = (int)((int64_t)y * m_EntityArtMaskH / H);
		for(int x = 0; x < W; x++)
		{
			const int MaskX = (int)((int64_t)x * m_EntityArtMaskW / W);
			const size_t Mask = (size_t)MaskY * m_EntityArtMaskW + MaskX;
			// 2 is the see-through edge, which only the decor mode knows
			if(m_vEntityArtMask[Mask] == 1 || (m_vEntityArtMask[Mask] == 2 && !Design))
				continue;
			if(m_vEntityArtOverlay[Mask] >= 0)
			{
				const int Block = Fill(m_vEntityArtOverlay[Mask]);
				if(Block >= 0)
					vOut[(size_t)y * W + x] = Block;
				continue;
			}
			float aCell[4];
			CellColor(m_EntityArtImage, x, y, W, H, aCell);
			if(aCell[3] < 0.5f)
				continue;
			// the few colors of the entities need the whole range of brightness
			if(!Design && m_EntityArtContrast)
			{
				const float Old = Luma(aCell);
				const float New = BlockMin + std::clamp((Old - m_EntityArtLumaMin) / Range, 0.0f, 1.0f) * (BlockMax - BlockMin);
				// half of the way, the colors keep their character
				for(int c = 0; c < 3; c++)
					aCell[c] += (New - Old) * 0.6f;
			}
			if(m_EntityArtDither)
				for(int c = 0; c < 3; c++)
					aCell[c] += vRow[(size_t)(x + 1) * 3 + c];
			const int Best = Nearest(aCell);
			vOut[(size_t)y * W + x] = Best;
			if(!m_EntityArtDither)
				continue;
			for(int c = 0; c < 3; c++)
			{
				const float Error = std::clamp(aCell[c] - vColors[Best][c], -64.0f, 64.0f) * 0.85f;
				vRow[(size_t)(x + 2) * 3 + c] += Error * 7.0f / 16.0f;
				vNext[(size_t)x * 3 + c] += Error * 3.0f / 16.0f;
				vNext[(size_t)(x + 1) * 3 + c] += Error * 5.0f / 16.0f;
				vNext[(size_t)(x + 2) * 3 + c] += Error * 1.0f / 16.0f;
			}
		}
	}
}

void CEditor::EntityArtUpdate()
{
	EntityArtAnalyze();
	if(m_EntityArtDesign)
		EntityArtPalette();
	std::vector<unsigned char> vBlocks;
	const int W = m_EntityArtMaskW, H = m_EntityArtMaskH;
	EntityArtConvert(W, H, vBlocks);

	// the preview is a small picture of its own, empty places are a checkerboard
	CImageInfo Image;
	Image.m_Width = W;
	Image.m_Height = H;
	Image.m_Format = CImageInfo::FORMAT_RGBA;
	Image.Allocate();
	for(int y = 0; y < H; y++)
	{
		for(int x = 0; x < W; x++)
		{
			const unsigned char Block = vBlocks[(size_t)y * W + x];
			ColorRGBA Color;
			if(Block == ART_AIR)
			{
				const float Gray = ((x / 8 + y / 8) & 1) ? 0.24f : 0.30f;
				Color = ColorRGBA(Gray, Gray, Gray, 1.0f);
			}
			else if(m_EntityArtDesign)
			{
				Color = m_vEntityArtPalette[Block];
				if(m_vEntityArtMask[(size_t)y * W + x] == 2)
				{
					const float Gray = ((x / 8 + y / 8) & 1) ? 0.24f : 0.30f;
					Color = ColorRGBA((Color.r + Gray) / 2.0f, (Color.g + Gray) / 2.0f, (Color.b + Gray) / 2.0f, 1.0f);
				}
			}
			else
			{
				float aColor[3];
				TileColor(ART_TILES[Block], aColor);
				Color = ColorRGBA(aColor[0] / 255.0f, aColor[1] / 255.0f, aColor[2] / 255.0f, 1.0f);
			}
			Image.SetPixelColor(x, y, Color);
		}
	}
	Graphics()->UnloadTexture(&m_EntityArtPreviewTexture);
	m_EntityArtPreviewTexture = Graphics()->LoadTextureRawMove(Image, 0, "entity art preview");
}

// The tileset with the colors of the picture: tile 0 is empty, tile 1 is the first color.
int CEditor::EntityArtAddImage()
{
	char aName[32];
	for(int Number = 1;; Number++)
	{
		str_format(aName, sizeof(aName), "galaxy_art_%d", Number);
		if(std::none_of(Map()->m_vpImages.begin(), Map()->m_vpImages.end(), [&](const std::shared_ptr<CEditorImage> &pImage) { return str_comp(pImage->m_aName, aName) == 0; }))
			break;
	}

	constexpr int TILE = 32;
	CImageInfo Image;
	Image.m_Width = TILE * 16;
	Image.m_Height = TILE * 16;
	Image.m_Format = CImageInfo::FORMAT_RGBA;
	Image.AllocateFillZero();
	for(size_t i = 0; i < m_vEntityArtPalette.size() && i < 255; i++)
	{
		const size_t X = (i + 1) % 16 * TILE, Y = (i + 1) / 16 * TILE;
		for(size_t y = 0; y < TILE; y++)
			for(size_t x = 0; x < TILE; x++)
				Image.SetPixelColor(X + x, Y + y, m_vEntityArtPalette[i]);
	}

	std::shared_ptr<CEditorImage> pImage = std::make_shared<CEditorImage>(Map());
	*pImage = std::move(Image);
	pImage->m_Texture = Graphics()->LoadTextureRaw(*pImage, Graphics()->TextureLoadFlags(), aName);
	str_copy(pImage->m_aName, aName);
	Map()->m_vpImages.push_back(pImage);
	Map()->SortImages();
	for(size_t i = 0; i < Map()->m_vpImages.size(); i++)
		if(Map()->m_vpImages[i] == pImage)
			return (int)i;
	return -1;
}

// A design layer behind the players, at the top left corner of the map. Nothing else is changed.
bool CEditor::EntityArtAddDesignLayer(int W, int H)
{
	if(!Map()->m_pGameGroup || Map()->m_vpImages.size() >= MAX_MAPIMAGES)
		return false;
	std::vector<unsigned char> vBlocks;
	EntityArtConvert(W, H, vBlocks);
	const int Image = EntityArtAddImage();
	if(Image < 0)
		return false;
	std::shared_ptr<CLayerTiles> pLayer = std::make_shared<CLayerTiles>(Map(), std::max(W, 2), std::max(H, 2));
	str_copy(pLayer->m_aName, "Арт");
	pLayer->m_Image = Image;
	std::shared_ptr<CLayerTiles> pEdge;
	for(int y = 0; y < H; y++)
	{
		const size_t MaskRow = (size_t)((int64_t)y * m_EntityArtMaskH / H) * m_EntityArtMaskW;
		for(int x = 0; x < W; x++)
		{
			const unsigned char Block = vBlocks[(size_t)y * W + x];
			if(Block == ART_AIR)
				continue;
			CLayerTiles *pTarget = pLayer.get();
			if(m_vEntityArtMask[MaskRow + (int64_t)x * m_EntityArtMaskW / W] == 2)
			{
				if(!pEdge)
				{
					pEdge = std::make_shared<CLayerTiles>(Map(), pLayer->m_Width, pLayer->m_Height);
					str_copy(pEdge->m_aName, "Арт край");
					pEdge->m_Image = Image;
					pEdge->m_Color.a = 120;
				}
				pTarget = pEdge.get();
			}
			pTarget->m_pTiles[(size_t)y * pLayer->m_Width + x] = CTile{(unsigned char)(Block + 1)};
		}
	}
	// the undo steps remember layers by their position, which changes now
	Map()->m_EditorHistory.Clear();
	// before the game layer, so tees are drawn in front of it
	Map()->m_pGameGroup->m_vpLayers.insert(Map()->m_pGameGroup->m_vpLayers.begin(), pLayer);
	if(pEdge)
		Map()->m_pGameGroup->m_vpLayers.insert(Map()->m_pGameGroup->m_vpLayers.begin(), pEdge);
	Map()->OnModify();
	Map()->SelectGameLayer();
	return true;
}

void CEditor::EntityArtToBrush()
{
	const int W = std::min(EntityArtWidth(), ENTITY_ART_BRUSH_MAX), H = std::min(EntityArtHeight(), ENTITY_ART_BRUSH_MAX);
	if(!Map()->m_pGameLayer)
		return;
	std::vector<unsigned char> vTiles;
	EntityArtConvert(W, H, vTiles);
	m_pBrush = std::make_shared<CLayerGroup>(m_pToolsMap.get());
	std::shared_ptr<CLayerGame> pLayer = std::make_shared<CLayerGame>(m_pBrush->Map(), W, H);
	pLayer->m_Image = Map()->m_pGameLayer->m_Image;
	for(size_t i = 0; i < vTiles.size(); i++)
	{
		// the brush only holds the game layer, other tiles are left out
		if(vTiles[i] != ART_AIR && ART_TILES[vTiles[i]].m_Layer == ART_LAYER_GAME)
			pLayer->m_pTiles[i] = CTile{ART_TILES[vTiles[i]].m_Index};
	}
	m_pBrush->AddLayer(pLayer);
	Map()->SelectGameLayer();
}

// The picture as a map of its own, so nothing of an open map is overwritten.
void CEditor::EntityArtToNewMap()
{
	const int W = EntityArtWidth(), H = EntityArtHeight();
	const int MapW = std::max(W, 50), MapH = std::max(H, 50);
	AddDefaultMap();
	if(m_EntityArtDesign)
	{
		Map()->m_pGameLayer->Resize(MapW, MapH);
		EntityArtAddDesignLayer(W, H);
		return;
	}

	std::vector<unsigned char> vTiles;
	EntityArtConvert(W, H, vTiles);
	Map()->m_pGameLayer->Resize(MapW, MapH);
	std::shared_ptr<CLayerTele> pTele;
	std::shared_ptr<CLayerSwitch> pSwitch;
	std::shared_ptr<CLayerTune> pTune;
	for(int y = 0; y < H; y++)
	{
		for(int x = 0; x < W; x++)
		{
			const unsigned char Tile = vTiles[(size_t)y * W + x];
			if(Tile == ART_AIR)
				continue;
			const CArtTile &Art = ART_TILES[Tile];
			const size_t Index = (size_t)y * MapW + x;
			if(Art.m_Layer == ART_LAYER_GAME)
				Map()->m_pGameLayer->m_pTiles[Index] = CTile{Art.m_Index};
			else if(Art.m_Layer == ART_LAYER_TELE)
			{
				if(!pTele)
				{
					pTele = std::make_shared<CLayerTele>(Map(), MapW, MapH);
					Map()->MakeTeleLayer(pTele);
					Map()->m_pGameGroup->AddLayer(pTele);
				}
				// every kind has a number of its own which has no counterpart, so nothing teleports
				pTele->m_pTiles[Index] = CTile{Art.m_Index};
				pTele->m_pTeleTile[Index].m_Type = Art.m_Index;
				pTele->m_pTeleTile[Index].m_Number = 200 + Art.m_Index;
			}
			else if(Art.m_Layer == ART_LAYER_SWITCH)
			{
				if(!pSwitch)
				{
					pSwitch = std::make_shared<CLayerSwitch>(Map(), MapW, MapH);
					Map()->MakeSwitchLayer(pSwitch);
					Map()->m_pGameGroup->AddLayer(pSwitch);
				}
				pSwitch->m_pTiles[Index] = CTile{Art.m_Index};
				pSwitch->m_pSwitchTile[Index].m_Type = Art.m_Index;
				pSwitch->m_pSwitchTile[Index].m_Number = 255;
			}
			else
			{
				if(!pTune)
				{
					pTune = std::make_shared<CLayerTune>(Map(), MapW, MapH);
					Map()->MakeTuneLayer(pTune);
					Map()->m_pGameGroup->AddLayer(pTune);
				}
				// a zone which the map does not tune
				pTune->m_pTiles[Index] = CTile{Art.m_Index};
				pTune->m_pTuneTile[Index].m_Type = Art.m_Index;
				pTune->m_pTuneTile[Index].m_Number = 255;
			}
		}
	}
	Map()->OnModify();
	Map()->SelectGameLayer();
}

void CEditor::EntityArtClose()
{
	m_EntityArtImage.Free();
	m_vEntityArtMask.clear();
	m_vEntityArtOverlay.clear();
	m_vEntityArtPalette.clear();
	m_vEntityArtOps.clear();
	Graphics()->UnloadTexture(&m_EntityArtPreviewTexture);
}

bool CEditor::OpenEntityArt(const char *pFilename, int StorageType)
{
	EntityArtClose();
	if(!Graphics()->LoadPng(m_EntityArtImage, pFilename, StorageType))
	{
		ShowFileDialogError("Не удалось открыть картинку '%s'. Нужен файл PNG.", pFilename);
		return false;
	}
	m_EntityArtDirty = true;
	// unfreeze is nearly invisible, so it starts switched off
	static bool s_First = true;
	if(s_First)
	{
		for(int i = 0; i < NUM_ART_TILES; i++)
			if(ART_TILES[i].m_Layer == ART_LAYER_GAME && ART_TILES[i].m_Index == TILE_UNFREEZE)
				m_aEntityArtOff[i] = true;
		s_First = false;
	}

	const CUIRect Screen = *Ui()->Screen();
	static SPopupMenuId s_PopupEntityArtId;
	constexpr float PopupWidth = 640.0f;
	constexpr float PopupHeight = 580.0f;
	Ui()->DoPopupMenu(&s_PopupEntityArtId, Screen.w / 2.0f - PopupWidth / 2.0f, std::max(0.0f, Screen.h / 2.0f - PopupHeight / 2.0f), PopupWidth, PopupHeight, this, PopupEntityArt);
	return true;
}

bool CEditor::CallbackAddEntityArt(const char *pFilepath, int StorageType, void *pUser)
{
	CEditor *pEditor = static_cast<CEditor *>(pUser);
	if(pEditor->OpenEntityArt(pFilepath, StorageType))
		pEditor->OnDialogClose();
	return false;
}

bool CEditor::HandleImageDrop(const char *pFilename)
{
	OnDialogClose();
	return OpenEntityArt(pFilename, IStorage::TYPE_ALL_OR_ABSOLUTE);
}

CUi::EPopupMenuFunctionResult CEditor::PopupEntityArt(void *pContext, CUIRect View, bool Active)
{
	CEditor *pEditor = static_cast<CEditor *>(pContext);
	CUIRect Label, Row, Button, Left, Right;

	View.HSplitTop(16.0f, &Label, &View);
	pEditor->Ui()->DoLabel(&Label, "Картинка в блоки", 14.0f, TEXTALIGN_MC);
	View.HSplitTop(4.0f, nullptr, &View);

	// out of what the picture is made
	View.HSplitTop(16.0f, &Row, &View);
	Row.VSplitMid(&Left, &Right, 4.0f);
	static int s_DesignButton = 0, s_EntitiesButton = 0;
	if(pEditor->DoButton_Editor(&s_DesignButton, "Декор: цветные блоки, точные цвета", pEditor->m_EntityArtDesign, &Left, BUTTONFLAG_LEFT, "Дизайн-слой из цветных блоков цвета картинки. Геймплей не меняется."))
	{
		if(!pEditor->m_EntityArtDesign)
			pEditor->m_vEntityArtOps.clear();
		pEditor->m_EntityArtDesign = true;
		pEditor->m_EntityArtDirty = true;
	}
	if(pEditor->DoButton_Editor(&s_EntitiesButton, "Энтити: game, теле, свитч, тюн", !pEditor->m_EntityArtDesign, &Right, BUTTONFLAG_LEFT, "Картинка из игровых блоков."))
	{
		if(pEditor->m_EntityArtDesign)
			pEditor->m_vEntityArtOps.clear();
		pEditor->m_EntityArtDesign = false;
		pEditor->m_EntityArtDirty = true;
	}
	View.HSplitTop(4.0f, nullptr, &View);

	enum
	{
		PROP_WIDTH = 0,
		PROP_HEIGHT,
		PROP_REMOVE_BACK,
		PROP_TOLERANCE,

		PROP_DITHER,
		PROP_MODE, // colors in the design mode, contrast otherwise
		PROP_FILL_COLOR,
		PROP_SOFT_EDGE,
		NUM_PROPS,
	};
	CProperty aProps[] = {
		{"Ширина в блоках", pEditor->m_EntityArtWidth, PROPTYPE_INT, 1, ENTITY_ART_MAX},
		{"Высота (0 = авто)", pEditor->m_EntityArtHeight, PROPTYPE_INT, 0, ENTITY_ART_MAX},
		{"Убрать задний фон", pEditor->m_EntityArtRemoveBack, PROPTYPE_BOOL, 0, 1},
		{"Сила удаления фона", pEditor->m_EntityArtTolerance, PROPTYPE_INT, 0, 100},
		{"Сглаживание точками", pEditor->m_EntityArtDither, PROPTYPE_BOOL, 0, 1},
		pEditor->m_EntityArtDesign ? CProperty{"Сколько цветов", pEditor->m_EntityArtColors, PROPTYPE_INT, 2, 255} : CProperty{"Усилить контраст", pEditor->m_EntityArtContrast, PROPTYPE_BOOL, 0, 1},
		// the decor mode has two more, a missing name ends the list
		{pEditor->m_EntityArtDesign ? "Цвет заливки" : nullptr, pEditor->m_EntityArtFillColor, PROPTYPE_COLOR, 0, 0},
		{"Мягкий край слоем", pEditor->m_EntityArtSoftEdge, PROPTYPE_BOOL, 0, 1},
		{nullptr},
	};
	static int s_aIds[NUM_PROPS] = {0};
	int NewVal = 0;
	const int Prop = pEditor->DoProperties(&View, aProps, s_aIds, &NewVal);
	if(Prop == PROP_WIDTH)
		pEditor->m_EntityArtWidth = NewVal;
	else if(Prop == PROP_HEIGHT)
		pEditor->m_EntityArtHeight = NewVal;
	else if(Prop == PROP_REMOVE_BACK)
		pEditor->m_EntityArtRemoveBack = NewVal != 0;
	else if(Prop == PROP_TOLERANCE)
		pEditor->m_EntityArtTolerance = NewVal;
	else if(Prop == PROP_DITHER)
		pEditor->m_EntityArtDither = NewVal != 0;
	else if(Prop == PROP_MODE && pEditor->m_EntityArtDesign)
		pEditor->m_EntityArtColors = NewVal;
	else if(Prop == PROP_MODE)
		pEditor->m_EntityArtContrast = NewVal != 0;
	else if(Prop == PROP_SOFT_EDGE)
		pEditor->m_EntityArtSoftEdge = NewVal != 0;
	else if(Prop == PROP_FILL_COLOR)
		pEditor->m_EntityArtFillColor = NewVal;
	if(Prop >= 0 && Prop != PROP_FILL_COLOR)
		pEditor->m_EntityArtDirty = true;

	// which blocks may be used and which one fills
	if(!pEditor->m_EntityArtDesign)
	{
		View.HSplitTop(3.0f, nullptr, &View);
		View.HSplitTop(11.0f, &Label, &View);
		pEditor->Ui()->DoLabel(&Label, "Левый клик: запретить или разрешить блок. Правый клик: заливать им. Слева: весь слой.", 9.0f, TEXTALIGN_ML);
		constexpr int COLUMNS = 7;
		static int s_aTileButtons[NUM_ART_TILES] = {0};
		static int s_aLayerButtons[NUM_ART_LAYERS] = {0};
		for(int Layer = 0; Layer < NUM_ART_LAYERS; Layer++)
		{
			int Column = 0;
			bool AllOff = true;
			for(int i = 0; i < NUM_ART_TILES; i++)
				if(ART_TILES[i].m_Layer == Layer && !pEditor->m_aEntityArtOff[i])
					AllOff = false;
			View.HSplitTop(13.0f, &Row, &View);
			View.HSplitTop(1.0f, nullptr, &View);
			Row.VSplitLeft(64.0f, &Button, &Row);
			char aName[64];
			str_format(aName, sizeof(aName), "%s%s", AllOff ? "нет " : "", ART_LAYERS[Layer]);
			if(pEditor->DoButton_Editor(&s_aLayerButtons[Layer], aName, AllOff ? 0 : 1, &Button, BUTTONFLAG_LEFT, "Запретить или разрешить весь слой."))
			{
				for(int i = 0; i < NUM_ART_TILES; i++)
					if(ART_TILES[i].m_Layer == Layer)
						pEditor->m_aEntityArtOff[i] = !AllOff;
				pEditor->m_EntityArtDirty = true;
			}
			const float CellWidth = Row.w / COLUMNS;
			for(int i = 0; i < NUM_ART_TILES; i++)
			{
				if(ART_TILES[i].m_Layer != Layer)
					continue;
				if(Column == COLUMNS)
				{
					View.HSplitTop(13.0f, &Row, &View);
					View.HSplitTop(1.0f, nullptr, &View);
					Row.VSplitLeft(64.0f, nullptr, &Row);
					Column = 0;
				}
				Row.VSplitLeft(CellWidth, &Button, &Row);
				Column++;
				Button.VMargin(1.0f, &Button);
				CUIRect Swatch;
				Button.VSplitLeft(11.0f, &Swatch, &Button);
				float aColor[3];
				TileColor(ART_TILES[i], aColor);
				Swatch.Margin(1.0f, &Swatch);
				Swatch.Draw(ColorRGBA(aColor[0] / 255.0f, aColor[1] / 255.0f, aColor[2] / 255.0f, 1.0f), IGraphics::CORNER_NONE, 0.0f);
				str_format(aName, sizeof(aName), "%s%s", pEditor->m_EntityArtFillTile == i ? "> " : "", ART_TILES[i].m_pName);
				const int Click = pEditor->DoButton_Editor(&s_aTileButtons[i], aName, pEditor->m_aEntityArtOff[i] ? 0 : 1, &Button, BUTTONFLAG_LEFT | BUTTONFLAG_RIGHT, "Левый клик: запретить или разрешить. Правый: заливать этим блоком.");
				if(Click == 1)
				{
					pEditor->m_aEntityArtOff[i] = !pEditor->m_aEntityArtOff[i];
					pEditor->m_EntityArtDirty = true;
				}
				else if(Click == 2)
					pEditor->m_EntityArtFillTile = i;
			}
		}
	}

	// what a click into the preview does
	View.HSplitTop(3.0f, nullptr, &View);
	View.HSplitTop(14.0f, &Row, &View);
	const float Fourth = Row.w / 5.0f;
	static int s_EraseButton = 0, s_AlikeButton = 0, s_FillButton = 0, s_FillEmptyButton = 0, s_UndoButton = 0;
	Row.VSplitLeft(Fourth, &Button, &Row);
	Button.VMargin(1.0f, &Button);
	if(pEditor->DoButton_Editor(&s_EraseButton, "Клик: пустым", !pEditor->m_EntityArtFill && !pEditor->m_EntityArtEraseAlike, &Button, BUTTONFLAG_LEFT, "Клик по превью заливает область пустым блоком."))
	{
		pEditor->m_EntityArtFill = false;
		pEditor->m_EntityArtEraseAlike = false;
	}
	Row.VSplitLeft(Fourth, &Button, &Row);
	Button.VMargin(1.0f, &Button);
	if(pEditor->DoButton_Editor(&s_AlikeButton, "Пустым весь цвет", !pEditor->m_EntityArtFill && pEditor->m_EntityArtEraseAlike, &Button, BUTTONFLAG_LEFT, "Клик по превью делает пустыми все места этого цвета."))
	{
		pEditor->m_EntityArtFill = false;
		pEditor->m_EntityArtEraseAlike = true;
	}
	Row.VSplitLeft(Fourth, &Button, &Row);
	Button.VMargin(1.0f, &Button);
	if(pEditor->DoButton_Editor(&s_FillButton, "Клик: залить", pEditor->m_EntityArtFill, &Button, BUTTONFLAG_LEFT, "Клик по превью заливает область, пустую тоже."))
		pEditor->m_EntityArtFill = true;
	const int FillValue = pEditor->m_EntityArtDesign ? (int)((unsigned)pEditor->m_EntityArtFillColor >> 8) : pEditor->m_EntityArtFillTile;
	Row.VSplitLeft(Fourth, &Button, &Row);
	Button.VMargin(1.0f, &Button);
	if(pEditor->DoButton_Editor(&s_FillEmptyButton, "Залить всю пустоту", 0, &Button, BUTTONFLAG_LEFT, "Всё пустое место заливается выбранным цветом или блоком."))
	{
		pEditor->m_vEntityArtOps.push_back({vec2(0.0f, 0.0f), ENTITY_ART_FILL_EMPTY, FillValue});
		pEditor->m_EntityArtDirty = true;
	}
	Button = Row;
	Button.VMargin(1.0f, &Button);
	if(pEditor->DoButton_Editor(&s_UndoButton, "Отменить клик", pEditor->m_vEntityArtOps.empty() ? -1 : 0, &Button, BUTTONFLAG_LEFT, "Отменить последнее убирание или заливку.") && !pEditor->m_vEntityArtOps.empty())
	{
		pEditor->m_vEntityArtOps.pop_back();
		pEditor->m_EntityArtDirty = true;
	}

	if(pEditor->m_EntityArtDirty)
	{
		pEditor->m_EntityArtDirty = false;
		pEditor->EntityArtUpdate();
	}

	View.HSplitBottom(18.0f, &View, &Row);
	View.HSplitBottom(14.0f, &View, &Label);
	const int OutW = pEditor->EntityArtWidth(), OutH = pEditor->EntityArtHeight();
	char aInfo[192];
	str_format(aInfo, sizeof(aInfo), "Картинка %dx%d пикселей, получится %dx%d блоков%s", (int)pEditor->m_EntityArtImage.m_Width, (int)pEditor->m_EntityArtImage.m_Height, OutW, OutH,
		(int64_t)OutW * OutH >= 4 * 1000 * 1000 ? ". Очень большая: создаётся долго и ест много памяти." : "");
	pEditor->Ui()->DoLabel(&Label, aInfo, 9.0f, TEXTALIGN_MC);

	View.Margin(3.0f, &View);
	const int W = pEditor->m_EntityArtMaskW, H = pEditor->m_EntityArtMaskH;
	if(pEditor->m_EntityArtPreviewTexture.IsValid() && W > 0 && H > 0)
	{
		const float Cell = std::min(View.w / W, View.h / H);
		const CUIRect Picture{View.x + (View.w - Cell * W) / 2.0f, View.y + (View.h - Cell * H) / 2.0f, Cell * W, Cell * H};
		pEditor->Graphics()->WrapClamp();
		pEditor->Graphics()->TextureSet(pEditor->m_EntityArtPreviewTexture);
		pEditor->Graphics()->QuadsBegin();
		pEditor->Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
		const IGraphics::CQuadItem Item(Picture.x, Picture.y, Picture.w, Picture.h);
		pEditor->Graphics()->QuadsDrawTL(&Item, 1);
		pEditor->Graphics()->QuadsEnd();
		pEditor->Graphics()->WrapNormal();

		static int s_Picture = 0;
		if(pEditor->Ui()->DoButtonLogic(&s_Picture, 0, &Picture, BUTTONFLAG_LEFT) == 1)
		{
			const vec2 Mouse = pEditor->Ui()->MousePos();
			const vec2 Pos((Mouse.x - Picture.x) / Picture.w, (Mouse.y - Picture.y) / Picture.h);
			pEditor->m_vEntityArtOps.push_back({Pos, pEditor->m_EntityArtFill ? ENTITY_ART_FILL : pEditor->m_EntityArtEraseAlike ? ENTITY_ART_ERASE_ALIKE :
																	       ENTITY_ART_ERASE,
				FillValue});
			pEditor->m_EntityArtDirty = true;
		}
	}

	Row.VSplitLeft(90.0f, &Left, &Row);
	static int s_Cancel = 0;
	if(pEditor->DoButton_Editor(&s_Cancel, "Отмена", 0, &Left, BUTTONFLAG_LEFT, nullptr))
	{
		pEditor->EntityArtClose();
		return CUi::POPUP_CLOSE_CURRENT;
	}
	Row.VSplitRight(170.0f, &Row, &Right);
	Row.VSplitRight(6.0f, &Row, nullptr);
	Row.VSplitRight(190.0f, &Row, &Button);
	static int s_Second = 0;
	if(pEditor->m_EntityArtDesign)
	{
		if(pEditor->DoButton_Editor(&s_Second, "Слоем в эту карту", 0, &Button, BUTTONFLAG_LEFT, "Добавить арт новым дизайн-слоем в открытую карту, в левый верхний угол."))
		{
			pEditor->EntityArtAddDesignLayer(OutW, OutH);
			pEditor->EntityArtClose();
			return CUi::POPUP_CLOSE_CURRENT;
		}
	}
	else if(OutW <= ENTITY_ART_BRUSH_MAX && OutH <= ENTITY_ART_BRUSH_MAX &&
		pEditor->DoButton_Editor(&s_Second, "В кисть (только game)", 0, &Button, BUTTONFLAG_LEFT, "Взять картинку в кисть игрового слоя и поставить кликом по своей карте."))
	{
		pEditor->EntityArtToBrush();
		pEditor->EntityArtClose();
		return CUi::POPUP_CLOSE_CURRENT;
	}
	static int s_NewMap = 0;
	if(pEditor->DoButton_Editor(&s_NewMap, "Создать картой", 1, &Right, BUTTONFLAG_LEFT, "Открыть картинку новой картой нужного размера."))
	{
		pEditor->EntityArtToNewMap();
		pEditor->EntityArtClose();
		return CUi::POPUP_CLOSE_CURRENT;
	}

	return CUi::POPUP_KEEP_OPEN;
}
