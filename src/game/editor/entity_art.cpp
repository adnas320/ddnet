// Picture out of entities: an image becomes a brush of game layer tiles (hookable, unhookable, kill, freeze...)
// with a size chosen in tiles. The brush is put into the map like any other one, so undo works as usual.
#include "editor.h"

#include <base/str.h>

#include <engine/graphics.h>
#include <engine/storage.h>

#include <game/editor/mapitems/layer_game.h>
#include <game/mapitems.h>

#include <algorithm>
#include <cmath>

namespace
{
	struct CEntityColor
	{
		const char *m_pName;
		unsigned char m_Index;
		float m_R, m_G, m_B; // how the tile looks on the map, used to match the picture
	};

	constexpr CEntityColor ENTITY_COLORS[CEditor::NUM_ENTITY_ART_TILES] = {
		{"Хук (блок)", TILE_SOLID, 160.0f, 135.0f, 95.0f},
		{"Не хукается", TILE_NOHOOK, 165.0f, 170.0f, 180.0f},
		{"Килл", TILE_DEATH, 220.0f, 40.0f, 40.0f},
		{"Фриз", TILE_FREEZE, 62.0f, 66.0f, 82.0f},
		{"Дип фриз", TILE_DFREEZE, 16.0f, 16.0f, 20.0f},
		{"Анфриз", TILE_UNFREEZE, 110.0f, 120.0f, 140.0f},
	};

	constexpr int ENTITY_ART_MAX = 500;
}

void CEditor::EntityArtConvert()
{
	m_EntityArtDirty = false;
	const CImageInfo &Image = m_EntityArtImage;
	m_vEntityArtTiles.clear();
	if(Image.m_pData == nullptr || Image.m_Width == 0 || Image.m_Height == 0)
		return;

	const int W = std::clamp(m_EntityArtWidth, 1, ENTITY_ART_MAX);
	// height 0 keeps the proportions of the picture
	const int H = m_EntityArtHeight > 0 ? std::min(m_EntityArtHeight, ENTITY_ART_MAX) : std::clamp((int)std::round((float)W * Image.m_Height / Image.m_Width), 1, ENTITY_ART_MAX);
	m_EntityArtOutW = W;
	m_EntityArtOutH = H;
	m_vEntityArtTiles.assign((size_t)W * H, TILE_AIR);

	// the mean color of the part of the picture which one tile covers
	std::vector<float> vColors((size_t)W * H * 4, 0.0f);
	for(int y = 0; y < H; y++)
	{
		const size_t Y0 = (size_t)y * Image.m_Height / H;
		const size_t Y1 = std::max(Y0 + 1, (size_t)(y + 1) * Image.m_Height / H);
		for(int x = 0; x < W; x++)
		{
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
			float *pCell = &vColors[((size_t)y * W + x) * 4];
			if(Alpha > 0.0)
			{
				for(int c = 0; c < 3; c++)
					pCell[c] = (float)(aSum[c] / Alpha * 255.0);
			}
			pCell[3] = (float)(Alpha / (double)((X1 - X0) * (Y1 - Y0)));
		}
	}

	for(int y = 0; y < H; y++)
	{
		for(int x = 0; x < W; x++)
		{
			const float *pCell = &vColors[((size_t)y * W + x) * 4];
			if(pCell[3] < 0.5f)
				continue;
			if(m_EntityArtWhiteAir && pCell[0] > 232.0f && pCell[1] > 232.0f && pCell[2] > 232.0f)
				continue;
			int Best = -1;
			float BestDist = 0.0f;
			for(int i = 0; i < NUM_ENTITY_ART_TILES; i++)
			{
				if(!m_aEntityArtUse[i])
					continue;
				const float R = pCell[0] - ENTITY_COLORS[i].m_R;
				const float G = pCell[1] - ENTITY_COLORS[i].m_G;
				const float B = pCell[2] - ENTITY_COLORS[i].m_B;
				// the eye is more sensitive to green
				const float Dist = 3.0f * R * R + 4.0f * G * G + 2.0f * B * B;
				if(Best < 0 || Dist < BestDist)
				{
					Best = i;
					BestDist = Dist;
				}
			}
			if(Best < 0)
				continue;
			m_vEntityArtTiles[(size_t)y * W + x] = ENTITY_COLORS[Best].m_Index;
			if(!m_EntityArtDither)
				continue;
			// spread the error to the neighbors, so gradients stay visible with few tiles
			const float aError[3] = {
				std::clamp(pCell[0] - ENTITY_COLORS[Best].m_R, -96.0f, 96.0f),
				std::clamp(pCell[1] - ENTITY_COLORS[Best].m_G, -96.0f, 96.0f),
				std::clamp(pCell[2] - ENTITY_COLORS[Best].m_B, -96.0f, 96.0f)};
			const auto Spread = [&](int DX, int DY, float Part) {
				const int NX = x + DX, NY = y + DY;
				if(NX < 0 || NX >= W || NY >= H)
					return;
				float *pNext = &vColors[((size_t)NY * W + NX) * 4];
				for(int c = 0; c < 3; c++)
					pNext[c] += aError[c] * Part;
			};
			Spread(1, 0, 7.0f / 16.0f);
			Spread(-1, 1, 3.0f / 16.0f);
			Spread(0, 1, 5.0f / 16.0f);
			Spread(1, 1, 1.0f / 16.0f);
		}
	}
}

void CEditor::EntityArtToBrush()
{
	if(m_vEntityArtTiles.empty() || !Map()->m_pGameLayer)
		return;
	m_pBrush = std::make_shared<CLayerGroup>(m_pToolsMap.get());
	std::shared_ptr<CLayerGame> pLayer = std::make_shared<CLayerGame>(m_pBrush->Map(), m_EntityArtOutW, m_EntityArtOutH);
	pLayer->m_Image = Map()->m_pGameLayer->m_Image;
	for(int y = 0; y < m_EntityArtOutH; y++)
		for(int x = 0; x < m_EntityArtOutW; x++)
			pLayer->m_pTiles[y * pLayer->m_Width + x] = CTile{m_vEntityArtTiles[(size_t)y * m_EntityArtOutW + x]};
	m_pBrush->AddLayer(pLayer);
	Map()->SelectGameLayer();
}

bool CEditor::OpenEntityArt(const char *pFilename, int StorageType)
{
	m_EntityArtImage.Free();
	if(!Graphics()->LoadPng(m_EntityArtImage, pFilename, StorageType))
	{
		ShowFileDialogError("Не удалось открыть картинку '%s'. Нужен файл PNG.", pFilename);
		return false;
	}
	m_EntityArtDirty = true;

	const CUIRect Screen = *Ui()->Screen();
	static SPopupMenuId s_PopupEntityArtId;
	constexpr float PopupWidth = 440.0f;
	constexpr float PopupHeight = 420.0f;
	Ui()->DoPopupMenu(&s_PopupEntityArtId, Screen.w / 2.0f - PopupWidth / 2.0f, Screen.h / 2.0f - PopupHeight / 2.0f, PopupWidth, PopupHeight, this, PopupEntityArt);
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
	CUIRect Label, Row, Left, Right;

	View.HSplitTop(18.0f, &Label, &View);
	pEditor->Ui()->DoLabel(&Label, "Картинка в энтити", 16.0f, TEXTALIGN_MC);
	View.HSplitTop(4.0f, nullptr, &View);

	enum
	{
		PROP_WIDTH = 0,
		PROP_HEIGHT,
		PROP_DITHER,
		PROP_WHITE_AIR,
		NUM_PROPS,
	};
	CProperty aProps[] = {
		{"Ширина в блоках", pEditor->m_EntityArtWidth, PROPTYPE_INT, 1, ENTITY_ART_MAX},
		{"Высота (0 = авто)", pEditor->m_EntityArtHeight, PROPTYPE_INT, 0, ENTITY_ART_MAX},
		{"Сглаживание точками", pEditor->m_EntityArtDither, PROPTYPE_BOOL, 0, 1},
		{"Белое = пусто", pEditor->m_EntityArtWhiteAir, PROPTYPE_BOOL, 0, 1},
		{nullptr},
	};
	static int s_aIds[NUM_PROPS] = {0};
	int NewVal = 0;
	const int Prop = pEditor->DoProperties(&View, aProps, s_aIds, &NewVal);
	if(Prop == PROP_WIDTH)
		pEditor->m_EntityArtWidth = NewVal;
	else if(Prop == PROP_HEIGHT)
		pEditor->m_EntityArtHeight = NewVal;
	else if(Prop == PROP_DITHER)
		pEditor->m_EntityArtDither = NewVal != 0;
	else if(Prop == PROP_WHITE_AIR)
		pEditor->m_EntityArtWhiteAir = NewVal != 0;
	if(Prop >= 0)
		pEditor->m_EntityArtDirty = true;

	// which blocks may be used
	View.HSplitTop(6.0f, nullptr, &View);
	static int s_aUseButtons[NUM_ENTITY_ART_TILES] = {0};
	for(int i = 0; i < NUM_ENTITY_ART_TILES; i++)
	{
		if(i % 3 == 0)
		{
			View.HSplitTop(14.0f, &Row, &View);
			View.HSplitTop(2.0f, nullptr, &View);
		}
		CUIRect Button;
		Row.VSplitLeft((430.0f - (i % 3) * 143.0f) / (3 - i % 3), &Button, &Row);
		Button.VMargin(2.0f, &Button);
		if(pEditor->DoButton_Editor(&s_aUseButtons[i], ENTITY_COLORS[i].m_pName, pEditor->m_aEntityArtUse[i] ? 1 : 0, &Button, BUTTONFLAG_LEFT, "Использовать этот блок в картинке."))
		{
			pEditor->m_aEntityArtUse[i] = !pEditor->m_aEntityArtUse[i];
			pEditor->m_EntityArtDirty = true;
		}
	}

	if(pEditor->m_EntityArtDirty)
		pEditor->EntityArtConvert();

	View.HSplitBottom(18.0f, &View, &Row);
	View.HSplitBottom(16.0f, &View, &Label);
	char aInfo[128];
	str_format(aInfo, sizeof(aInfo), "Картинка %dx%d пикселей, получится %dx%d блоков", (int)pEditor->m_EntityArtImage.m_Width, (int)pEditor->m_EntityArtImage.m_Height, pEditor->m_EntityArtOutW, pEditor->m_EntityArtOutH);
	pEditor->Ui()->DoLabel(&Label, aInfo, 10.0f, TEXTALIGN_MC);

	// preview, large pictures are shown with every second or third tile
	View.Margin(6.0f, &View);
	const int W = pEditor->m_EntityArtOutW, H = pEditor->m_EntityArtOutH;
	if(!pEditor->m_vEntityArtTiles.empty())
	{
		const float Cell = std::min(View.w / W, View.h / H);
		const float X0 = View.x + (View.w - Cell * W) / 2.0f;
		const float Y0 = View.y + (View.h - Cell * H) / 2.0f;
		const int Step = std::max(1, std::max(W, H) / 160);
		pEditor->Graphics()->TextureClear();
		pEditor->Graphics()->QuadsBegin();
		pEditor->Graphics()->SetColor(0.27f, 0.31f, 0.39f, 1.0f);
		const IGraphics::CQuadItem Back(X0, Y0, Cell * W, Cell * H);
		pEditor->Graphics()->QuadsDrawTL(&Back, 1);
		for(int y = 0; y < H; y += Step)
		{
			for(int x = 0; x < W; x += Step)
			{
				const unsigned char Index = pEditor->m_vEntityArtTiles[(size_t)y * W + x];
				if(Index == TILE_AIR)
					continue;
				for(const CEntityColor &Color : ENTITY_COLORS)
				{
					if(Color.m_Index != Index)
						continue;
					pEditor->Graphics()->SetColor(Color.m_R / 255.0f, Color.m_G / 255.0f, Color.m_B / 255.0f, 1.0f);
					const IGraphics::CQuadItem Item(X0 + x * Cell, Y0 + y * Cell, Cell * std::min(Step, W - x), Cell * std::min(Step, H - y));
					pEditor->Graphics()->QuadsDrawTL(&Item, 1);
					break;
				}
			}
		}
		pEditor->Graphics()->QuadsEnd();
		pEditor->Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
	}

	Row.VSplitLeft(110.0f, &Left, &Row);
	Row.VSplitRight(160.0f, &Row, &Right);
	static int s_Cancel = 0;
	if(pEditor->DoButton_Editor(&s_Cancel, "Отмена", 0, &Left, BUTTONFLAG_LEFT, nullptr))
	{
		pEditor->m_EntityArtImage.Free();
		pEditor->m_vEntityArtTiles.clear();
		return CUi::POPUP_CLOSE_CURRENT;
	}
	static int s_Confirm = 0;
	if(pEditor->DoButton_Editor(&s_Confirm, "Взять в кисть", 0, &Right, BUTTONFLAG_LEFT, "Взять картинку в кисть игрового слоя и поставить кликом по карте."))
	{
		pEditor->EntityArtToBrush();
		pEditor->m_EntityArtImage.Free();
		pEditor->m_vEntityArtTiles.clear();
		return CUi::POPUP_CLOSE_CURRENT;
	}

	return CUi::POPUP_KEEP_OPEN;
}
