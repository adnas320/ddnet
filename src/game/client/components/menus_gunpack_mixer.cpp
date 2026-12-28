// Gunpack mixer: drag parts of the game image from a donor pack onto any part of a result image and save it as a new gunpack.
// A part dropped onto a different slot (gun onto grenade launcher etc.) is scaled into it, keeping its proportions.
#include "menus.h"

#include <base/color.h>
#include <base/io.h>
#include <base/mem.h>
#include <base/str.h>

#include <engine/client.h>
#include <engine/font_icons.h>
#include <engine/gfx/image_loader.h>
#include <engine/gfx/image_manipulation.h>
#include <engine/graphics.h>
#include <engine/shared/config.h>
#include <engine/storage.h>
#include <engine/textrender.h>

#include <generated/client_data.h>

#include <game/client/gameclient.h>
#include <game/client/ui.h>

#include <algorithm>
#include <string>
#include <vector>

namespace
{

	struct CMixPart
	{
		int m_X, m_Y, m_W, m_H; // in grid cells of the game image (32 x 16)
	};

	int MixerScan(const char *pName, int IsDir, int StorageType, void *pUser)
	{
		if(pName[0] == '.')
			return 0;
		std::vector<std::string> &vList = *(std::vector<std::string> *)pUser;
		if(IsDir)
			vList.emplace_back(pName);
		else if(str_endswith(pName, ".png"))
			vList.emplace_back(std::string(pName, str_length(pName) - 4));
		return 0;
	}

	struct CMixerState
	{
		std::vector<std::string> m_vPacks;
		std::vector<CMixPart> m_vParts;
		std::vector<char> m_vChanged;
		int m_Donor = 0;
		int m_Base = 0;
		CImageInfo m_DonorImage, m_ResultImage, m_BaseImage;
		IGraphics::CTextureHandle m_DonorTexture, m_ResultTexture;
		bool m_DonorDirty = true, m_ResultDirty = true, m_BaseDirty = true;
		int m_Drag = -1;
		char m_aStatus[IO_MAX_PATH_LENGTH + 64] = "";
		CLineInputBuffered<32> m_Name;
		bool m_Init = false;
		int m_Stretch = 0;
		// free mode: any cells of the grid can be taken and put anywhere
		int m_Free = 0;
		CMixPart m_Selection = {0, 0, 0, 0}; // in the donor, empty until something is selected
		int m_Selecting = 0; // 0 nothing, 1 in the donor, 2 in the result
		int m_AnchorX = 0, m_AnchorY = 0;
		std::vector<CMixPart> m_vFreeChanged;
	};

} // namespace

void CMenus::RenderGunpackMixer(CUIRect MainView)
{
	static CMixerState s_S;
	CMixerState &S = s_S;

	const auto LoadPack = [&](const std::string &Name, CImageInfo &Image) -> bool {
		Image.Free();
		bool Loaded;
		char aPath[IO_MAX_PATH_LENGTH];
		if(Name == "default")
			Loaded = Graphics()->LoadPng(Image, "game.png", IStorage::TYPE_ALL);
		else
		{
			str_format(aPath, sizeof(aPath), "assets/game/%s.png", Name.c_str());
			Loaded = Graphics()->LoadPng(Image, aPath, IStorage::TYPE_ALL);
			if(!Loaded)
			{
				str_format(aPath, sizeof(aPath), "assets/game/%s/game.png", Name.c_str());
				Loaded = Graphics()->LoadPng(Image, aPath, IStorage::TYPE_ALL);
			}
		}
		if(Loaded && Image.m_Format != CImageInfo::FORMAT_RGBA)
			Loaded = ConvertToRgba(Image);
		return Loaded && Image.m_Width >= 32 && Image.m_Height >= 16;
	};

	if(!S.m_Init)
	{
		S.m_Init = true;
		const std::string Donor = S.m_vPacks.empty() ? "default" : S.m_vPacks[S.m_Donor];
		const std::string Base = S.m_vPacks.empty() ? g_Config.m_ClAssetGame : S.m_vPacks[S.m_Base];
		if(S.m_vPacks.empty())
			S.m_Name.Set("my_asset");
		S.m_vPacks.clear();
		S.m_vParts.clear();
		S.m_DonorDirty = S.m_BaseDirty = true;
		S.m_vPacks.emplace_back("default");
		std::vector<std::string> vFound;
		Storage()->ListDirectory(IStorage::TYPE_ALL, "assets/game", MixerScan, &vFound);
		std::sort(vFound.begin(), vFound.end());
		vFound.erase(std::unique(vFound.begin(), vFound.end()), vFound.end());
		for(const std::string &Name : vFound)
			if(Name != "default")
				S.m_vPacks.push_back(Name);
		const auto IndexOf = [&](const std::string &Name) {
			const auto It = std::find(S.m_vPacks.begin(), S.m_vPacks.end(), Name);
			return It == S.m_vPacks.end() ? 0 : (int)(It - S.m_vPacks.begin());
		};
		S.m_Donor = IndexOf(Donor);
		S.m_Base = IndexOf(Base);
		// all sprites of the game image can be moved on their own
		const CDataSpriteset *pGameSet = g_pData->m_aSprites[SPRITE_PICKUP_HEALTH].m_pSet;
		for(int i = 0; i < NUM_SPRITES; i++)
		{
			const CDataSprite &Sprite = g_pData->m_aSprites[i];
			if(Sprite.m_pSet == pGameSet && Sprite.m_W > 0 && Sprite.m_H > 0)
				S.m_vParts.push_back({Sprite.m_X, Sprite.m_Y, Sprite.m_W, Sprite.m_H});
		}
		S.m_vChanged.assign(S.m_vParts.size(), 0);
	}

	// the donor and the base of the result are loaded on demand
	if(S.m_DonorDirty)
	{
		S.m_DonorDirty = false;
		Graphics()->UnloadTexture(&S.m_DonorTexture);
		if(LoadPack(S.m_vPacks[S.m_Donor], S.m_DonorImage))
			S.m_DonorTexture = Graphics()->LoadTextureRaw(S.m_DonorImage, 0, "mixer donor");
		else
			str_copy(S.m_aStatus, "Не удалось открыть ганпак-донор.");
	}
	if(S.m_BaseDirty)
	{
		S.m_BaseDirty = false;
		if(LoadPack(S.m_vPacks[S.m_Base], S.m_BaseImage))
		{
			S.m_ResultImage.Free();
			S.m_ResultImage = S.m_BaseImage.DeepCopy();
			std::fill(S.m_vChanged.begin(), S.m_vChanged.end(), 0);
			S.m_vFreeChanged.clear();
			S.m_ResultDirty = true;
		}
		else
			str_copy(S.m_aStatus, "Не удалось открыть основу результата.");
	}
	if(S.m_ResultDirty && S.m_ResultImage.m_pData != nullptr)
	{
		S.m_ResultDirty = false;
		Graphics()->UnloadTexture(&S.m_ResultTexture);
		S.m_ResultTexture = Graphics()->LoadTextureRaw(S.m_ResultImage, 0, "mixer result");
	}

	// copies the area of one part from one image to another, the images may have different sizes
	const auto CopyPart = [&](const CImageInfo &From, CImageInfo &To, const CMixPart &Part) {
		if(From.m_pData == nullptr || To.m_pData == nullptr)
			return;
		const size_t DX0 = Part.m_X * To.m_Width / 32, DX1 = (Part.m_X + Part.m_W) * To.m_Width / 32;
		const size_t DY0 = Part.m_Y * To.m_Height / 16, DY1 = (Part.m_Y + Part.m_H) * To.m_Height / 16;
		for(size_t y = DY0; y < DY1 && y < To.m_Height; y++)
			for(size_t x = DX0; x < DX1 && x < To.m_Width; x++)
			{
				const size_t SX = std::min(From.m_Width - 1, (x - DX0) * (Part.m_W * From.m_Width / 32) / std::max<size_t>(1, DX1 - DX0) + Part.m_X * From.m_Width / 32);
				const size_t SY = std::min(From.m_Height - 1, (y - DY0) * (Part.m_H * From.m_Height / 16) / std::max<size_t>(1, DY1 - DY0) + Part.m_Y * From.m_Height / 16);
				for(int c = 0; c < 4; c++)
					To.m_pData[(y * To.m_Width + x) * 4 + c] = From.m_pData[(SY * From.m_Width + SX) * 4 + c];
			}
	};

	// puts a donor part into any slot of the result, scaled to fit and centered
	const auto MapPart = [&](const CMixPart &Source, const CMixPart &Target) {
		const CImageInfo &From = S.m_DonorImage;
		CImageInfo &To = S.m_ResultImage;
		if(From.m_pData == nullptr || To.m_pData == nullptr)
			return;
		const int FromW = (int)From.m_Width, FromH = (int)From.m_Height;
		const int ToW = (int)To.m_Width, ToH = (int)To.m_Height;
		const int SrcX = Source.m_X * FromW / 32, SrcY = Source.m_Y * FromH / 16;
		const int SrcW = (Source.m_X + Source.m_W) * FromW / 32 - SrcX, SrcH = (Source.m_Y + Source.m_H) * FromH / 16 - SrcY;
		const int DstX = Target.m_X * ToW / 32, DstY = Target.m_Y * ToH / 16;
		const int DstW = (Target.m_X + Target.m_W) * ToW / 32 - DstX, DstH = (Target.m_Y + Target.m_H) * ToH / 16 - DstY;
		if(SrcW <= 0 || SrcH <= 0 || DstW <= 0 || DstH <= 0)
			return;
		const float Scale = std::min((float)DstW / SrcW, (float)DstH / SrcH);
		const int W = S.m_Stretch ? DstW : std::clamp((int)(SrcW * Scale + 0.5f), 1, DstW);
		const int H = S.m_Stretch ? DstH : std::clamp((int)(SrcH * Scale + 0.5f), 1, DstH);

		std::vector<uint8_t> vSource((size_t)SrcW * SrcH * 4);
		for(int y = 0; y < SrcH; y++)
			mem_copy(&vSource[(size_t)y * SrcW * 4], &From.m_pData[((SrcY + y) * From.m_Width + SrcX) * 4], (size_t)SrcW * 4);
		uint8_t *pScaled = ResizeImage(vSource.data(), SrcW, SrcH, W, H, 4);

		for(int y = 0; y < DstH; y++)
			mem_zero(&To.m_pData[((DstY + y) * To.m_Width + DstX) * 4], (size_t)DstW * 4);
		const int OffX = DstX + (DstW - W) / 2, OffY = DstY + (DstH - H) / 2;
		for(int y = 0; y < H; y++)
			mem_copy(&To.m_pData[((OffY + y) * To.m_Width + OffX) * 4], &pScaled[(size_t)y * W * 4], (size_t)W * 4);
		free(pScaled);
	};

	// ---- top row: close, name, export, reset ----
	CUIRect Top, Button;
	MainView.HSplitTop(30.0f, &Top, &MainView);
	static CButtonContainer s_Export, s_Reset, s_Folder, s_Reload;
	Top.VSplitRight(30.0f, &Top, &Button);
	Top.VSplitRight(6.0f, &Top, nullptr);
	TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
	// new gunpacks in the folder are picked up without restarting the game
	if(DoButton_Menu(&s_Reload, FontIcon::ARROW_ROTATE_RIGHT, 0, &Button))
		S.m_Init = false;
	TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
	CUIRect NameRect, ExportRect, ResetRect, FolderRect;
	Top.VSplitRight(110.0f, &Top, &FolderRect);
	Top.VSplitRight(6.0f, &Top, nullptr);
	Top.VSplitRight(90.0f, &Top, &ResetRect);
	Top.VSplitRight(6.0f, &Top, nullptr);
	Top.VSplitRight(130.0f, &NameRect, &ExportRect);
	Ui()->DoEditBox(&S.m_Name, &NameRect, 13.0f);
	if(DoButton_Menu(&s_Export, "Скачать ганпак", 0, &ExportRect) && S.m_ResultImage.m_pData != nullptr)
	{
		char aName[64];
		str_copy(aName, S.m_Name.GetString(), sizeof(aName));
		for(char *p = aName; *p; p++)
			if(!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || *p == '_' || *p == '-'))
				*p = '_';
		if(aName[0] == '\0' || str_comp(aName, "default") == 0)
			str_copy(aName, "my_asset");
		Storage()->CreateFolder("assets", IStorage::TYPE_SAVE);
		Storage()->CreateFolder("assets/game", IStorage::TYPE_SAVE);
		char aPath[IO_MAX_PATH_LENGTH];
		str_format(aPath, sizeof(aPath), "assets/game/%s.png", aName);
		IOHANDLE File = Storage()->OpenFile(aPath, IOFLAG_WRITE, IStorage::TYPE_SAVE);
		if(CImageLoader::SavePng(File, aPath, S.m_ResultImage))
		{
			str_copy(g_Config.m_ClAssetGame, aName, sizeof(g_Config.m_ClAssetGame));
			GameClient()->LoadGameSkin(g_Config.m_ClAssetGame);
			if(std::find(S.m_vPacks.begin(), S.m_vPacks.end(), aName) == S.m_vPacks.end())
				S.m_vPacks.emplace_back(aName);
			char aFull[IO_MAX_PATH_LENGTH];
			Storage()->GetCompletePath(IStorage::TYPE_SAVE, aPath, aFull, sizeof(aFull));
			str_format(S.m_aStatus, sizeof(S.m_aStatus), "Сохранено и включено: %s", aFull);
		}
		else
			str_copy(S.m_aStatus, "Не удалось сохранить файл.");
	}
	if(DoButton_Menu(&s_Reset, "Сбросить", 0, &ResetRect))
		S.m_BaseDirty = true;
	if(DoButton_Menu(&s_Folder, "Папка ганпаков", 0, &FolderRect))
	{
		char aFull[IO_MAX_PATH_LENGTH];
		Storage()->CreateFolder("assets", IStorage::TYPE_SAVE);
		Storage()->CreateFolder("assets/game", IStorage::TYPE_SAVE);
		Storage()->GetCompletePath(IStorage::TYPE_SAVE, "assets/game", aFull, sizeof(aFull));
		Client()->ViewFile(aFull);
	}
	MainView.HSplitTop(4.0f, nullptr, &MainView);
	{
		CUIRect Row;
		MainView.HSplitTop(20.0f, &Row, &MainView);
		CUIRect Left, Right;
		Row.VSplitMid(&Left, &Right, 10.0f);
		if(DoButton_CheckBox(&S.m_Free, "Свободно: брать и ставить любые клетки", S.m_Free, &Left))
		{
			S.m_Free ^= 1;
			S.m_Drag = -1;
			S.m_Selecting = 0;
			S.m_aStatus[0] = '\0';
		}
		if(DoButton_CheckBox(&S.m_Stretch, "Растягивать на всё место", S.m_Stretch, &Right))
			S.m_Stretch ^= 1;
	}
	MainView.HSplitTop(4.0f, nullptr, &MainView);

	// ---- two panels ----
	CUIRect Bottom;
	MainView.HSplitBottom(22.0f, &MainView, &Bottom);
	CUIRect PanelLeft, PanelRight;
	MainView.VSplitMid(&PanelLeft, &PanelRight, 26.0f);
	const char *pHelp = S.m_Free ? "Выдели мышкой область слева, потом кликни справа (или растяни там рамку). Правая кнопка возвращает." : "Перетащи часть слева направо. Правая кнопка возвращает.";
	Ui()->DoLabel(&Bottom, S.m_aStatus[0] != '\0' ? S.m_aStatus : pHelp, 11.0f, TEXTALIGN_MC);

	static CButtonContainer s_aPrev[2], s_aNext[2];
	CUIRect aImageRect[2];
	for(int Side = 0; Side < 2; Side++)
	{
		CUIRect Panel = Side == 0 ? PanelLeft : PanelRight;
		Panel.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, 0.3f), IGraphics::CORNER_ALL, 10.0f);
		Panel.Margin(8.0f, &Panel);
		CUIRect Header, Prev, Next;
		Panel.HSplitTop(24.0f, &Header, &Panel);
		Header.VSplitLeft(26.0f, &Prev, &Header);
		Header.VSplitRight(26.0f, &Header, &Next);
		int &Index = Side == 0 ? S.m_Donor : S.m_Base;
		int Step = 0;
		if(DoButton_Menu(&s_aPrev[Side], "<", 0, &Prev))
			Step = -1;
		if(DoButton_Menu(&s_aNext[Side], ">", 0, &Next))
			Step = 1;
		if(Step != 0)
		{
			Index = (Index + Step + (int)S.m_vPacks.size()) % (int)S.m_vPacks.size();
			(Side == 0 ? S.m_DonorDirty : S.m_BaseDirty) = true;
		}
		char aTitle[96];
		str_format(aTitle, sizeof(aTitle), "%s: %s", Side == 0 ? "Донор" : "Результат (основа)", S.m_vPacks[Index].c_str());
		Ui()->DoLabel(&Header, aTitle, 14.0f, TEXTALIGN_MC);
		Panel.HSplitTop(6.0f, nullptr, &Panel);
		// the image keeps the 2:1 proportion
		float W = Panel.w, H = W / 2.0f;
		if(H > Panel.h)
		{
			H = Panel.h;
			W = H * 2.0f;
		}
		aImageRect[Side] = {Panel.x + (Panel.w - W) / 2.0f, Panel.y, W, H};
	}

	// which part is under the mouse
	const vec2 Mouse = Ui()->MousePos();
	const auto PartAt = [&](const CUIRect &Rect) -> int {
		if(!Ui()->MouseInside(&Rect))
			return -1;
		const float CX = (Mouse.x - Rect.x) / Rect.w * 32.0f, CY = (Mouse.y - Rect.y) / Rect.h * 16.0f;
		int Best = -1;
		int BestArea = 1 << 30;
		for(size_t i = 0; i < S.m_vParts.size(); i++)
		{
			const CMixPart &P = S.m_vParts[i];
			if(CX >= P.m_X && CX < P.m_X + P.m_W && CY >= P.m_Y && CY < P.m_Y + P.m_H && P.m_W * P.m_H < BestArea)
			{
				Best = (int)i;
				BestArea = P.m_W * P.m_H;
			}
		}
		return Best;
	};
	const int HoverDonor = S.m_Free ? -1 : PartAt(aImageRect[0]);
	const int HoverResult = S.m_Free ? -1 : PartAt(aImageRect[1]);

	// the cell of the grid under the mouse, also outside of the picture while a frame is being pulled
	const auto CellAt = [&](const CUIRect &Rect, int &X, int &Y) {
		X = std::clamp((int)((Mouse.x - Rect.x) / Rect.w * 32.0f), 0, 31);
		Y = std::clamp((int)((Mouse.y - Rect.y) / Rect.h * 16.0f), 0, 15);
	};
	const auto FrameTo = [&](const CUIRect &Rect) -> CMixPart {
		int X, Y;
		CellAt(Rect, X, Y);
		return {std::min(X, S.m_AnchorX), std::min(Y, S.m_AnchorY), std::abs(X - S.m_AnchorX) + 1, std::abs(Y - S.m_AnchorY) + 1};
	};
	// where the selection lands when the result is only clicked: same size, kept inside of the picture
	const auto PasteRect = [&](int X, int Y) -> CMixPart {
		return {std::min(X, 32 - S.m_Selection.m_W), std::min(Y, 16 - S.m_Selection.m_H), S.m_Selection.m_W, S.m_Selection.m_H};
	};

	if(S.m_Free)
	{
		if(S.m_Selecting == 0 && Ui()->MouseButtonClicked(0))
		{
			for(int Side = 0; Side < 2; Side++)
			{
				if(Ui()->MouseInside(&aImageRect[Side]))
				{
					S.m_Selecting = Side + 1;
					CellAt(aImageRect[Side], S.m_AnchorX, S.m_AnchorY);
				}
			}
		}
		if(S.m_Selecting == 1)
		{
			S.m_Selection = FrameTo(aImageRect[0]);
			if(!Ui()->MouseButton(0))
			{
				S.m_Selecting = 0;
				str_format(S.m_aStatus, sizeof(S.m_aStatus), "Выделено %dx%d, теперь кликни справа.", S.m_Selection.m_W, S.m_Selection.m_H);
			}
		}
		else if(S.m_Selecting == 2 && !Ui()->MouseButton(0))
		{
			S.m_Selecting = 0;
			if(S.m_Selection.m_W <= 0)
				str_copy(S.m_aStatus, "Сначала выдели область слева.");
			else if(Ui()->MouseInside(&aImageRect[1]))
			{
				CMixPart Target = FrameTo(aImageRect[1]);
				if(Target.m_W == 1 && Target.m_H == 1)
					Target = PasteRect(Target.m_X, Target.m_Y);
				MapPart(S.m_Selection, Target);
				S.m_vFreeChanged.push_back(Target);
				S.m_ResultDirty = true;
				str_copy(S.m_aStatus, "Область перенесена в результат.");
			}
		}
		if(Ui()->MouseButtonClicked(1) && Ui()->MouseInside(&aImageRect[1]))
		{
			int X, Y;
			CellAt(aImageRect[1], X, Y);
			// restore the last thing that was put here, or one cell
			CMixPart Area = {X, Y, 1, 1};
			for(size_t i = S.m_vFreeChanged.size(); i-- > 0;)
			{
				const CMixPart &P = S.m_vFreeChanged[i];
				if(X >= P.m_X && X < P.m_X + P.m_W && Y >= P.m_Y && Y < P.m_Y + P.m_H)
				{
					Area = P;
					S.m_vFreeChanged.erase(S.m_vFreeChanged.begin() + i);
					break;
				}
			}
			CopyPart(S.m_BaseImage, S.m_ResultImage, Area);
			S.m_ResultDirty = true;
			str_copy(S.m_aStatus, "Область возвращена.");
		}
	}

	if(Ui()->MouseButtonClicked(0) && HoverDonor >= 0)
		S.m_Drag = HoverDonor;
	if(Ui()->MouseButtonClicked(1) && HoverResult >= 0)
	{
		CopyPart(S.m_BaseImage, S.m_ResultImage, S.m_vParts[HoverResult]);
		S.m_vChanged[HoverResult] = 0;
		S.m_ResultDirty = true;
		str_copy(S.m_aStatus, "Часть возвращена.");
	}
	const bool Released = S.m_Drag >= 0 && !Ui()->MouseButton(0);
	if(Released)
	{
		if(Ui()->MouseInside(&aImageRect[1]))
		{
			// dropped on a slot: map into it, dropped next to the slots: into the same slot
			const int Target = HoverResult >= 0 ? HoverResult : S.m_Drag;
			if(Target == S.m_Drag)
				CopyPart(S.m_DonorImage, S.m_ResultImage, S.m_vParts[Target]);
			else
				MapPart(S.m_vParts[S.m_Drag], S.m_vParts[Target]);
			S.m_vChanged[Target] = 1;
			S.m_ResultDirty = true;
			str_copy(S.m_aStatus, "Часть перенесена в результат.");
		}
		S.m_Drag = -1;
	}

	// draw the images and the outlines
	const IGraphics::CTextureHandle aTextures[2] = {S.m_DonorTexture, S.m_ResultTexture};
	for(int Side = 0; Side < 2; Side++)
	{
		const CUIRect &R = aImageRect[Side];
		R.Draw(ColorRGBA(0.12f, 0.12f, 0.15f, 0.9f), IGraphics::CORNER_ALL, 4.0f);
		if(aTextures[Side].IsValid())
		{
			Graphics()->TextureSet(aTextures[Side]);
			Graphics()->QuadsBegin();
			Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
			const IGraphics::CQuadItem Item(R.x, R.y, R.w, R.h);
			Graphics()->QuadsDrawTL(&Item, 1);
			Graphics()->QuadsEnd();
		}
	}
	const auto OutlineArea = [&](const CUIRect &R, const CMixPart &P, ColorRGBA Col) {
		const float X = R.x + P.m_X / 32.0f * R.w, Y = R.y + P.m_Y / 16.0f * R.h, W = P.m_W / 32.0f * R.w, H = P.m_H / 16.0f * R.h;
		const float T = 1.5f;
		CUIRect{X, Y, W, T}.Draw(Col, IGraphics::CORNER_NONE, 0.0f);
		CUIRect{X, Y + H - T, W, T}.Draw(Col, IGraphics::CORNER_NONE, 0.0f);
		CUIRect{X, Y, T, H}.Draw(Col, IGraphics::CORNER_NONE, 0.0f);
		CUIRect{X + W - T, Y, T, H}.Draw(Col, IGraphics::CORNER_NONE, 0.0f);
	};
	const auto Outline = [&](const CUIRect &R, int Part, ColorRGBA Col) {
		OutlineArea(R, S.m_vParts[Part], Col);
	};
	for(const CMixPart &Area : S.m_vFreeChanged)
		OutlineArea(aImageRect[1], Area, ColorRGBA(0.3f, 1.0f, 0.5f, 0.8f));
	if(S.m_Free)
	{
		if(S.m_Selection.m_W > 0)
			OutlineArea(aImageRect[0], S.m_Selection, ColorRGBA(1.0f, 0.85f, 0.3f, 1.0f));
		int X, Y;
		if(S.m_Selecting == 2)
		{
			const CMixPart Frame = FrameTo(aImageRect[1]);
			OutlineArea(aImageRect[1], Frame.m_W == 1 && Frame.m_H == 1 && S.m_Selection.m_W > 0 ? PasteRect(Frame.m_X, Frame.m_Y) : Frame, ColorRGBA(1.0f, 0.85f, 0.3f, 0.8f));
		}
		else if(S.m_Selecting == 0 && Ui()->MouseInside(&aImageRect[1]))
		{
			CellAt(aImageRect[1], X, Y);
			OutlineArea(aImageRect[1], S.m_Selection.m_W > 0 ? PasteRect(X, Y) : CMixPart{X, Y, 1, 1}, ColorRGBA(1.0f, 1.0f, 1.0f, 0.6f));
		}
		else if(S.m_Selecting == 0 && Ui()->MouseInside(&aImageRect[0]))
		{
			CellAt(aImageRect[0], X, Y);
			OutlineArea(aImageRect[0], {X, Y, 1, 1}, ColorRGBA(1.0f, 1.0f, 1.0f, 0.6f));
		}
	}
	for(size_t i = 0; i < S.m_vParts.size(); i++)
		if(S.m_vChanged[i])
			Outline(aImageRect[1], (int)i, ColorRGBA(0.3f, 1.0f, 0.5f, 0.8f));
	if(S.m_Drag >= 0)
	{
		Outline(aImageRect[0], S.m_Drag, ColorRGBA(1.0f, 0.85f, 0.3f, 1.0f));
		if(Ui()->MouseInside(&aImageRect[1]))
			Outline(aImageRect[1], HoverResult >= 0 ? HoverResult : S.m_Drag, ColorRGBA(1.0f, 0.85f, 0.3f, 0.7f));
		// the dragged part follows the mouse
		if(S.m_DonorTexture.IsValid())
		{
			const CMixPart &P = S.m_vParts[S.m_Drag];
			const float W = P.m_W / 32.0f * aImageRect[0].w, H = P.m_H / 16.0f * aImageRect[0].h;
			Graphics()->TextureSet(S.m_DonorTexture);
			Graphics()->QuadsBegin();
			Graphics()->SetColor(1.0f, 1.0f, 1.0f, 0.8f);
			Graphics()->QuadsSetSubset(P.m_X / 32.0f, P.m_Y / 16.0f, (P.m_X + P.m_W) / 32.0f, (P.m_Y + P.m_H) / 16.0f);
			const IGraphics::CQuadItem Item(Mouse.x - W / 2.0f, Mouse.y - H / 2.0f, W, H);
			Graphics()->QuadsDrawTL(&Item, 1);
			Graphics()->QuadsEnd();
		}
	}
	else
	{
		if(HoverDonor >= 0)
			Outline(aImageRect[0], HoverDonor, ColorRGBA(1.0f, 1.0f, 1.0f, 0.6f));
		if(HoverResult >= 0)
			Outline(aImageRect[1], HoverResult, ColorRGBA(1.0f, 1.0f, 1.0f, 0.6f));
	}

	// arrows between the images
	CUIRect Arrow = {PanelLeft.x + PanelLeft.w, PanelLeft.y, 26.0f, PanelLeft.h};
	Ui()->DoLabel(&Arrow, ">", 26.0f, TEXTALIGN_MC);
}
