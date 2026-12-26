#include "menus.h"
#include "fx_painter.h"
#include "fx_shapes.h"
#include "visuals.h"

#include <base/color.h>

#include <engine/graphics.h>
#include <engine/keys.h>
#include <engine/shared/config.h>
#include <engine/textrender.h>

#include <game/client/gameclient.h>
#include <game/client/ui.h>
#include <game/client/ui_scrollregion.h>
#include <generated/protocol.h>

// Все тексты на этой странице намеренно только на русском (без Localize).

namespace {

const float CARD_PADDING = 10.0f;
const float CARD_TITLE_HEIGHT = 30.0f;
const float ROW_HEIGHT = 20.0f;
const float ROW_SPACING = 5.0f;

} // namespace

void CMenus::RenderSettingsVisuals(CUIRect MainView)
{
	// вкладку можно листать колёсиком или ползунком справа
	static CScrollRegion s_Scroll;
	CScrollRegionParams ScrollParams;
	ScrollParams.m_ScrollbarThickness = 8.0f;
	ScrollParams.m_ScrollbarMargin = 2.0f;
	ScrollParams.m_ScrollUnit = 60.0f;
	s_Scroll.Begin(&MainView, &ScrollParams);

	// разделы в рамках друг под другом, в каждом три колонки карточек; самое полезное сверху
	constexpr int NUM_GROUPS = 5;
	// the height of a frame is only known after its cards, the one of the last frame is drawn
	static float s_aGroupHeight[NUM_GROUPS] = {};
	constexpr float GROUP_PADDING = 10.0f;
	constexpr float GROUP_TITLE_HEIGHT = 34.0f;
	CUIRect Page = MainView;
	CUIRect Left, Middle, Right;
	float GroupTop = 0.0f;
	const auto BeginGroup = [&](int Index, const char *pTitle) {
		GroupTop = Page.y;
		CUIRect Frame = Page;
		Frame.h = s_aGroupHeight[Index];
		Frame.Draw(ColorRGBA(1.0f, 1.0f, 1.0f, 0.16f), IGraphics::CORNER_ALL, 10.0f);
		CUIRect Label{Page.x + GROUP_PADDING, Page.y + 4.0f, Page.w - 2.0f * GROUP_PADDING, GROUP_TITLE_HEIGHT - 6.0f};
		Ui()->DoLabel(&Label, pTitle, 20.0f, TEXTALIGN_ML);

		CUIRect Content{Page.x + GROUP_PADDING, Page.y + GROUP_TITLE_HEIGHT, Page.w - 2.0f * GROUP_PADDING, Page.h};
		const float ColumnWidth = (Content.w - 2.0f * GROUP_PADDING) / 3.0f;
		CUIRect Rest;
		Content.VSplitLeft(ColumnWidth, &Left, &Rest);
		Rest.VSplitLeft(GROUP_PADDING, nullptr, &Rest);
		Rest.VSplitLeft(ColumnWidth, &Middle, &Right);
		Right.VSplitLeft(GROUP_PADDING, nullptr, &Right);
	};
	const auto EndGroup = [&](int Index) {
		const float Bottom = std::max(Left.y, std::max(Middle.y, Right.y));
		s_aGroupHeight[Index] = Bottom - GroupTop;
		Page.y = Bottom + 12.0f;
	};

	// Рисует карточку с заголовком и возвращает область для строк.
	const auto BeginCard = [&](CUIRect &Column, const char *pTitle, int NumRows) {
		CUIRect Card, Label;
		const float Height = 2.0f * CARD_PADDING + CARD_TITLE_HEIGHT + NumRows * ROW_HEIGHT + (NumRows - 1) * ROW_SPACING;
		Column.HSplitTop(Height, &Card, &Column);
		Column.HSplitTop(10.0f, nullptr, &Column);
		Card.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, 0.25f), IGraphics::CORNER_ALL, 10.0f);
		Card.Margin(CARD_PADDING, &Card);
		Card.HSplitTop(CARD_TITLE_HEIGHT, &Label, &Card);
		Ui()->DoLabel(&Label, pTitle, 18.0f, TEXTALIGN_ML);
		return Card;
	};

	const auto NextRow = [&](CUIRect &Card, bool Last) {
		CUIRect Row;
		Card.HSplitTop(ROW_HEIGHT, &Row, &Card);
		if(!Last)
			Card.HSplitTop(ROW_SPACING, nullptr, &Card);
		return Row;
	};

	// Строка-переключатель для настройки.
	const auto DoToggle = [&](CUIRect &Card, int &Value, const char *pText, bool Last = false) {
		CUIRect Button = NextRow(Card, Last);
		if(DoButton_CheckBox(&Value, pText, Value, &Button))
			Value ^= 1;
	};

	// Строка с названием, выбором цвета и кнопкой сброса.
	const auto DoColor = [&](CUIRect &Card, CButtonContainer &ResetButton, unsigned int &Value, unsigned int Default, const char *pText, bool Last = false) {
		CUIRect Row = NextRow(Card, Last);
		CUIRect Label, ColorButton, Reset;
		Row.VSplitRight(60.0f, &Row, &Reset);
		Row.VSplitRight(6.0f, &Row, nullptr);
		Row.VSplitRight(36.0f, &Label, &ColorButton);
		Ui()->DoLabel(&Label, pText, 13.0f, TEXTALIGN_ML);
		DoButton_ColorPicker(&ColorButton, &Value, false);
		Reset.HMargin(2.0f, &Reset);
		if(DoButton_Menu(&ResetButton, "Сброс", 0, &Reset))
			Value = Default;
	};

	CUIRect Card;

	// ---- Камера и подсказки на экране
	BeginGroup(0, "Камера и подсказки на экране");
	Card = BeginCard(Left, "Камера в игре", 11);
	DoToggle(Card, g_Config.m_ClSelfCam, "Включить камеру");
	{
		const auto DoSlider = [&](int &Value, const char *pText, int Min, int Max, const char *pSuffix) {
			CUIRect Row = NextRow(Card, false);
			Ui()->DoScrollbarOption(&Value, &Value, &Row, pText, Min, Max, &CUi::ms_LinearScrollbarScale, 0u, pSuffix);
		};
		DoSlider(g_Config.m_ClSelfCamLook, "Сдвиг по направлению движения", 0, 100, "%");
		DoSlider(g_Config.m_ClSelfCamSmooth, "Мягкость", 0, 100, "%");
		DoSlider(g_Config.m_ClSelfCamSpeedZoom, "Отдаление на скорости", 0, 60, "%");
		DoToggle(Card, g_Config.m_ClSelfCamZoom, "Отдалять (где зум разрешён)");
		DoToggle(Card, g_Config.m_ClSelfCamOthers, "Держать в кадре и других");
		DoSlider(g_Config.m_ClSelfCamDistance, "Других не дальше", 10, 80, " тайлов");
		DoSlider(g_Config.m_ClSelfCamSpeed, "Скорость к другим", 1, 20, "");
		CUIRect Row = NextRow(Card, false);
		Ui()->DoLabel(&Row, "В игре: правый Shift — выбрать игроков", 11.0f, TEXTALIGN_ML);
		Row = NextRow(Card, false);
		Ui()->DoLabel(&Row, "Клавиша вкл/выкл:", 11.0f, TEXTALIGN_ML);
		Row = NextRow(Card, true);
		Ui()->DoLabel(&Row, "bind <клавиша> \"toggle cl_self_cam 0 1\"", 11.0f, TEXTALIGN_ML);
	}

	Card = BeginCard(Middle, "Клавиатура и мышь на экране", 3);
	DoToggle(Card, g_Config.m_ClHudKeys, "Показывать нажатия");
	{
		static CButtonContainer s_KeysReset;
		DoColor(Card, s_KeysReset, g_Config.m_ClHudKeysColor, 11337603u, "Цвет нажатой", false);
		static CButtonContainer s_MouseButton;
		static const char *const s_apMice[3] = {"Обычная", "Закруглённая", "Квадратная"};
		char aText[64];
		str_format(aText, sizeof(aText), "Мышка: %s", s_apMice[std::clamp(g_Config.m_ClHudKeysMouse, 0, 2)]);
		CUIRect Row = NextRow(Card, true);
		if(DoButton_Menu(&s_MouseButton, aText, 0, &Row))
			g_Config.m_ClHudKeysMouse = (g_Config.m_ClHudKeysMouse + 1) % 3;
	}

	Card = BeginCard(Middle, "Кто во фризе (тии сверху)", 3);
	DoToggle(Card, g_Config.m_ClHudFrozen, "Показывать замороженных");
	DoToggle(Card, g_Config.m_ClHudFrozenTeam, "Только своя команда");
	DoToggle(Card, g_Config.m_ClHudFrozenSelf, "Показывать и себя", true);

	Card = BeginCard(Middle, "Стрелки на напарников", 2);
	DoToggle(Card, g_Config.m_ClHudArrows, "Показывать за краем экрана");
	DoToggle(Card, g_Config.m_ClHudArrowsTeam, "Только своя команда", true);

	Card = BeginCard(Right, "Радар для кога", 7);
	DoToggle(Card, g_Config.m_ClHudRadar, "Включить радар");
	DoToggle(Card, g_Config.m_ClHudRadarTeam, "Только своя команда");
	DoToggle(Card, g_Config.m_ClHudRadarMap, "Показывать карту вокруг");
	DoToggle(Card, g_Config.m_ClHudRadarTextures, "Блоки как в энтити");
	{
		CUIRect Row = NextRow(Card, false);
		Ui()->DoScrollbarOption(&g_Config.m_ClHudRadarRange, &g_Config.m_ClHudRadarRange, &Row, "Дальность", 15, 120, &CUi::ms_LinearScrollbarScale, 0u, " тайлов");
		Row = NextRow(Card, false);
		Ui()->DoScrollbarOption(&g_Config.m_ClHudRadarSize, &g_Config.m_ClHudRadarSize, &Row, "Размер", 60, 180, &CUi::ms_LinearScrollbarScale, 0u, "%");
		Row = NextRow(Card, true);
		Ui()->DoLabel(&Row, "Видны те, кого присылает сервер", 11.0f, TEXTALIGN_ML);
	}
	RenderVisualsFx(VISUALS_FX_HUD_EDITOR, Right);

	EndGroup(0);

	// ---- Оружие и снаряды
	BeginGroup(1, "Оружие и снаряды");
	Card = BeginCard(Left, "Свечение гранаты", 21);
	DoToggle(Card, g_Config.m_ClVisualsGrenadeGlow, "Свечение вместо дыма");
	{
		// the preview: a grenade which flies to and fro
		CUIRect Preview;
		Card.HSplitTop(4.0f * ROW_HEIGHT + 3.0f * ROW_SPACING, &Preview, &Card);
		Card.HSplitTop(ROW_SPACING, nullptr, &Card);
		Preview.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, 0.55f), IGraphics::CORNER_ALL, 8.0f);
		const float Time = (float)std::fmod(Client()->LocalTime(), 1000.0f);
		const auto PathAt = [&](float At) {
			const float Phase = At * 1.6f;
			return vec2(Preview.x + Preview.w / 2.0f + std::sin(Phase) * Preview.w * 0.36f, Preview.y + Preview.h / 2.0f + std::sin(Phase * 2.3f) * Preview.h * 0.22f);
		};
		vec2 aTail[CVisuals::MAX_GLOW_TAIL];
		const int NumTail = std::min(g_Config.m_ClVisualsGlowTail, (int)CVisuals::MAX_GLOW_TAIL);
		for(int i = 0; i < NumTail; i++)
			aTail[i] = PathAt(Time - (i + 1) * 0.035f);
		const vec2 Pos = PathAt(Time);
		Ui()->ClipEnable(&Preview);
		GameClient()->m_Visuals.RenderGrenadeGlow(Pos, aTail, NumTail, 1.0f, 3, 0.55f);
		Graphics()->TextureSet(GameClient()->m_GameSkin.m_aSpriteWeaponProjectiles[WEAPON_GRENADE]);
		Graphics()->QuadsBegin();
		if(g_Config.m_ClVisualsAfterimage)
		{
			for(int i = g_Config.m_ClVisualsAfterimageCount; i >= 1; i--)
			{
				const float Fade = 0.6f * (1.0f - (float)i / (g_Config.m_ClVisualsAfterimageCount + 1));
				const float Past = Time - i * g_Config.m_ClVisualsAfterimageGap * 0.02f;
				const vec2 CopyPos = PathAt(Past);
				Graphics()->SetColor(1.0f, 1.0f, 1.0f, Fade);
				Graphics()->QuadsSetRotation(Past * 4.0f * pi);
				IGraphics::CQuadItem Copy(CopyPos.x, CopyPos.y, 26.0f, 26.0f);
				Graphics()->QuadsDraw(&Copy, 1);
			}
			Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
		}
		Graphics()->QuadsSetRotation(Time * 4.0f * pi);
		IGraphics::CQuadItem Grenade(Pos.x, Pos.y, 26.0f, 26.0f);
		Graphics()->QuadsDraw(&Grenade, 1);
		Graphics()->QuadsEnd();
		Graphics()->QuadsSetRotation(0.0f);
		Ui()->ClipDisable();
	}
	{
		const auto DoCycle = [&](CButtonContainer &Button, int &Value, const char *const *apNames, int Num, const char *pPrefix) {
			char aText[96];
			str_format(aText, sizeof(aText), "%s: %s", pPrefix, apNames[std::clamp(Value, 0, Num - 1)]);
			CUIRect Row = NextRow(Card, false);
			if(DoButton_Menu(&Button, aText, 0, &Row))
				Value = (Value + 1) % Num;
		};
		const auto DoSlider = [&](int &Value, const char *pText, int Min, int Max, const char *pSuffix) {
			CUIRect Row = NextRow(Card, false);
			Ui()->DoScrollbarOption(&Value, &Value, &Row, pText, Min, Max, &CUi::ms_LinearScrollbarScale, 0u, pSuffix);
		};
		static CButtonContainer s_StyleButton, s_ModeButton, s_Reset1, s_Reset2, s_ResetAll;
		static const char *const s_apStyles[4] = {"Мягкий свет", "Звёзды", "Кольца", "Искры вокруг"};
		static const char *const s_apModes[3] = {"Один цвет", "Два цвета", "Радуга"};
		DoCycle(s_StyleButton, g_Config.m_ClVisualsGlowStyle, s_apStyles, 4, "Вид");
		DoCycle(s_ModeButton, g_Config.m_ClVisualsGlowColorMode, s_apModes, 3, "Окраска");
		DoColor(Card, s_Reset1, g_Config.m_ClVisualsGrenadeGlowColor, 1179519u, "Цвет");
		DoColor(Card, s_Reset2, g_Config.m_ClVisualsGlowColor2, 14942130u, "Второй цвет (хвост)");
		DoSlider(g_Config.m_ClVisualsGlowBrightness, "Яркость", 10, 100, "%");
		DoSlider(g_Config.m_ClVisualsGrenadeGlowSize, "Размер", 50, 300, "%");
		DoSlider(g_Config.m_ClVisualsGlowCore, "Яркая середина", 0, 250, "%");
		DoSlider(g_Config.m_ClVisualsGlowTail, "Длина хвоста", 0, 30, "");
		DoSlider(g_Config.m_ClVisualsGlowTailSize, "Ширина хвоста", 20, 250, "%");
		DoSlider(g_Config.m_ClVisualsGlowPulse, "Пульсация", 0, 100, "%");
		DoSlider(g_Config.m_ClVisualsGlowPulseSpeed, "Скорость пульсации", 1, 30, "");
		DoToggle(Card, g_Config.m_ClVisualsGlowSmoke, "Оставить и дым");
		DoToggle(Card, g_Config.m_ClVisualsAfterimage, "Копии летящих снарядов");
		DoSlider(g_Config.m_ClVisualsAfterimageCount, "Копий", 2, 16, "");
		DoSlider(g_Config.m_ClVisualsAfterimageGap, "Расстояние копий", 1, 10, "");
		CUIRect Row = NextRow(Card, true);
		if(DoButton_Menu(&s_ResetAll, "Сбросить настройки свечения", 0, &Row))
		{
			g_Config.m_ClVisualsGlowStyle = 0;
			g_Config.m_ClVisualsGlowColorMode = 0;
			g_Config.m_ClVisualsGrenadeGlowColor = 1179519u;
			g_Config.m_ClVisualsGlowColor2 = 14942130u;
			g_Config.m_ClVisualsGlowBrightness = 80;
			g_Config.m_ClVisualsGrenadeGlowSize = 100;
			g_Config.m_ClVisualsGlowCore = 100;
			g_Config.m_ClVisualsGlowTail = 6;
			g_Config.m_ClVisualsGlowTailSize = 100;
			g_Config.m_ClVisualsGlowPulse = 20;
			g_Config.m_ClVisualsGlowPulseSpeed = 14;
			g_Config.m_ClVisualsGlowSmoke = 0;
		}
	}

	RenderVisualsFx(VISUALS_FX_LASER, Middle);

	RenderVisualsFx(VISUALS_FX_HAMMER, Right);

	Card = BeginCard(Right, "Эффект убийства", 2);
	{
		static CButtonContainer s_KillButton;
		const char *apKills[3] = {"Выключен", "Распад скина", "Призрак"};
		char aText[64];
		str_format(aText, sizeof(aText), "Эффект: %s", apKills[std::clamp(g_Config.m_ClVisualsKillEffect, 0, 2)]);
		CUIRect Button = NextRow(Card, false);
		if(DoButton_Menu(&s_KillButton, aText, 0, &Button))
			g_Config.m_ClVisualsKillEffect = (g_Config.m_ClVisualsKillEffect + 1) % 3;
		DoToggle(Card, g_Config.m_ClVisualsKillOwnOnly, "Только мои убийства", true);
	}

	EndGroup(1);

	// ---- Ваш тии
	BeginGroup(2, "Ваш тии");
	RenderVisualsFx(VISUALS_FX_BACK, Left);

	RenderVisualsFx(VISUALS_FX_XMAS, Middle);

	Card = BeginCard(Right, "Эффекты тишки", 5);
	DoToggle(Card, g_Config.m_ClVisualsAura, "Аура цвета скина");
	DoToggle(Card, g_Config.m_ClVisualsTrail, "Радужный след");
	DoToggle(Card, g_Config.m_ClVisualsJumpRings, "Кольца при прыжке");
	DoToggle(Card, g_Config.m_ClVisualsEcho, "Шлейф из копий тии");
	DoToggle(Card, g_Config.m_ClVisualsDust, "Пыль при беге", true);

	Card = BeginCard(Right, "Шлейф тии: настройка", 3);
	{
		CUIRect Row = NextRow(Card, false);
		Ui()->DoScrollbarOption(&g_Config.m_ClVisualsEchoCount, &g_Config.m_ClVisualsEchoCount, &Row, "Копий", 3, 30, &CUi::ms_LinearScrollbarScale, 0u, "");
		Row = NextRow(Card, false);
		Ui()->DoScrollbarOption(&g_Config.m_ClVisualsEchoGap, &g_Config.m_ClVisualsEchoGap, &Row, "Расстояние", 4, 40, &CUi::ms_LinearScrollbarScale, 0u, "");
		Row = NextRow(Card, true);
		Ui()->DoScrollbarOption(&g_Config.m_ClVisualsEchoAlpha, &g_Config.m_ClVisualsEchoAlpha, &Row, "Видимость", 10, 100, &CUi::ms_LinearScrollbarScale, 0u, "%");
	}

	Card = BeginCard(Right, "Плащ", 6);
	{
		static CButtonContainer s_CapeButton;
		static const char *const s_apCapes[FxShapes::NUM_CAPES] = {"Выключен", "Королевский", "RGB", "Тёмный с маской", "Звёздная ночь", "Герой-комета", "Неоновый герой", "Пламя", "Ледяной", "Новогодний", "Мем: пицца", "Мем: 404", "Мем: туалетная бумага"};
		char aText[96];
		str_format(aText, sizeof(aText), "Плащ: %s", s_apCapes[std::clamp(g_Config.m_ClVisualsCape, 0, FxShapes::NUM_CAPES - 1)]);
		CUIRect Button = NextRow(Card, false);
		if(DoButton_Menu(&s_CapeButton, aText, 0, &Button))
			g_Config.m_ClVisualsCape = (g_Config.m_ClVisualsCape + 1) % FxShapes::NUM_CAPES;
		static CButtonContainer s_CapeBackButton;
		Button = NextRow(Card, false);
		if(DoButton_Menu(&s_CapeBackButton, "Предыдущий плащ", 0, &Button))
			g_Config.m_ClVisualsCape = (g_Config.m_ClVisualsCape + FxShapes::NUM_CAPES - 1) % FxShapes::NUM_CAPES;

		// the preview: the cape while running to the right, the tee is only a circle
		CUIRect Preview;
		Card.HSplitTop(4.0f * ROW_HEIGHT + 3.0f * ROW_SPACING, &Preview, &Card);
		Preview.Draw(ColorRGBA(0.5f, 0.65f, 0.85f, 0.55f), IGraphics::CORNER_ALL, 8.0f);
		if(g_Config.m_ClVisualsCape != FxShapes::CAPE_OFF)
		{
			const vec2 Body(Preview.x + Preview.w * 0.72f, Preview.y + Preview.h * 0.5f);
			const float Time = (float)std::fmod(Client()->LocalTime(), 10000.0);
			Ui()->ClipEnable(&Preview);
			CFxPainter Painter(Graphics(), GameClient()->m_Visuals.GlowTexture(), GameClient()->m_Visuals.StarTexture());
			FxShapes::Cape(Painter, FxShapes::SCape{g_Config.m_ClVisualsCape, Body, Body.y + 18.0f, 64.0f, 1.0f, -0.85f, 0.0f, Time, 1.0f});
			Painter.Disc(Body, 25.0f, ColorRGBA(0.05f, 0.05f, 0.05f, 1.0f));
			Painter.Disc(Body, 22.0f, ColorRGBA(0.95f, 0.72f, 0.35f, 1.0f));
			Painter.Finish();
			Ui()->ClipDisable();
		}
	}

	RenderVisualsFx(VISUALS_FX_OWN_ALPHA, Right);

	EndGroup(2);

	// ---- Ник, скин и наряд
	BeginGroup(3, "Ник, скин и наряд");
	Card = BeginCard(Left, "Переливающийся ник (везде)", 7);
	DoToggle(Card, g_Config.m_ClVisualsNameShimmer, "Переливающийся ник");
	{
		static CButtonContainer s_NameModeButton;
		const char *apModes[3] = {"У всех игроков", "Только у меня", "У меня и у ников из списка"};
		char aText[96];
		str_format(aText, sizeof(aText), "Кому: %s", apModes[std::clamp(g_Config.m_ClVisualsNameMode, 0, 2)]);
		CUIRect Button = NextRow(Card, false);
		if(DoButton_Menu(&s_NameModeButton, aText, 0, &Button))
			g_Config.m_ClVisualsNameMode = (g_Config.m_ClVisualsNameMode + 1) % 3;
		static CLineInput s_NameListInput(g_Config.m_ClVisualsNameList, sizeof(g_Config.m_ClVisualsNameList));
		s_NameListInput.SetEmptyText("Ники через запятую (режим «список»)");
		CUIRect Row = NextRow(Card, false);
		Ui()->DoEditBox(&s_NameListInput, &Row, 12.0f);
	}
	static CButtonContainer s_Color1Reset, s_Color2Reset, s_Color3Reset;
	DoColor(Card, s_Color1Reset, g_Config.m_ClVisualsNameColor1, 14942130u, "Цвет 1");
	DoColor(Card, s_Color2Reset, g_Config.m_ClVisualsNameColor2, 8847270u, "Цвет 2");
	DoColor(Card, s_Color3Reset, g_Config.m_ClVisualsNameColor3, 2228134u, "Цвет 3");
	{
		CUIRect Row = NextRow(Card, true);
		Ui()->DoScrollbarOption(&g_Config.m_ClVisualsNameSpeed, &g_Config.m_ClVisualsNameSpeed, &Row, "Скорость", 1, 10, &CUi::ms_LinearScrollbarScale, 0u, "");
	}

	Card = BeginCard(Middle, "Автосмена скина", 2);
	{
		static CButtonContainer s_AutoSkinButton;
		const char *apModes[3] = {"Выключена", "Меняет цвета скина", "Меняет весь скин"};
		char aText[64];
		str_format(aText, sizeof(aText), "Режим: %s", apModes[std::clamp(g_Config.m_ClVisualsAutoSkin, 0, 2)]);
		CUIRect Button = NextRow(Card, false);
		if(DoButton_Menu(&s_AutoSkinButton, aText, 0, &Button))
			g_Config.m_ClVisualsAutoSkin = (g_Config.m_ClVisualsAutoSkin + 1) % 3;
		CUIRect Row = NextRow(Card, true);
		Ui()->DoScrollbarOption(&g_Config.m_ClVisualsAutoSkinInterval, &g_Config.m_ClVisualsAutoSkinInterval, &Row, "Каждые", 5, 120, &CUi::ms_LinearScrollbarScale, 0u, " сек");
	}

	Card = BeginCard(Right, "Новогодняя шапка", 2);
	DoToggle(Card, g_Config.m_ClVisualsWinterHat, "Шапка на вашей тишке");
	{
		CUIRect Row = NextRow(Card, true);
		Ui()->DoScrollbarOption(&g_Config.m_ClVisualsWinterHatScale, &g_Config.m_ClVisualsWinterHatScale, &Row, "Размер шапки (большие тии — больше)", 50, 300, &CUi::ms_LinearScrollbarScale, 0u, "%");
	}

	EndGroup(3);

	// ---- Мир и экран
	BeginGroup(4, "Мир и экран");
	Card = BeginCard(Left, "Мир", 5);
	DoToggle(Card, g_Config.m_ClVisualsFireflies, "Светлячки");
	DoToggle(Card, g_Config.m_ClVisualsPetals, "Лепестки сакуры");
	DoToggle(Card, g_Config.m_ClVisualsBubbles, "Мыльные пузыри");
	DoToggle(Card, g_Config.m_ClVisualsSnow, "Падающий снег");
	DoToggle(Card, g_Config.m_ClVisualsSnowLanding, "Снег при приземлении", true);

	Card = BeginCard(Left, "Атмосфера", 3);
	DoToggle(Card, g_Config.m_ClFxEmbers, "Угольки снизу");
	DoToggle(Card, g_Config.m_ClFxHearts, "Сердечки");
	DoToggle(Card, g_Config.m_ClFxLightning, "Гроза со вспышками", true);

	Card = BeginCard(Middle, "Скорость", 3);
	DoToggle(Card, g_Config.m_ClVisualsSpeedLines, "Линии скорости");
	DoToggle(Card, g_Config.m_ClVisualsSpeedVignette, "Свечение по краям экрана");
	DoToggle(Card, g_Config.m_ClVisualsSpeedMeter, "Шкала скорости внизу", true);

	Card = BeginCard(Right, "Линейка", 4);
	DoToggle(Card, g_Config.m_ClVisualsRuler, "Линейка блоков");
	{
		char aKey[64] = "";
		GameClient()->m_Binds.GetKey("ruler", aKey, sizeof(aKey));
		CUIRect Row = NextRow(Card, false);
		static CButtonContainer s_RulerBind;
		if(aKey[0])
		{
			char aLabel[128];
			str_format(aLabel, sizeof(aLabel), "Клавиша линейки: %s", aKey);
			Ui()->DoLabel(&Row, aLabel, 13.0f, TEXTALIGN_ML);
		}
		else if(DoButton_Menu(&s_RulerBind, "Назначить клавишу R", 0, &Row))
			GameClient()->m_Binds.Bind(KEY_R, "ruler", true);
	}
	{
		CUIRect Row = NextRow(Card, false);
		Ui()->DoLabel(&Row, "1-е нажатие: начало, 2-е: конец, 3-е: сброс", 11.0f, TEXTALIGN_ML);
		Row = NextRow(Card, true);
		Ui()->DoLabel(&Row, "Своя клавиша: bind <клавиша> ruler", 11.0f, TEXTALIGN_ML);
	}

	EndGroup(4);

	s_Scroll.AddRect(CUIRect{MainView.x, MainView.y, MainView.w, Page.y - MainView.y});
	s_Scroll.End();
}
