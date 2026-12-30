#include "menus.h"
#include <game/client/lineinput.h>
#include <string>
#include <vector>
#include "fx_painter.h"
#include "fx_shapes.h"
#include "holiday_shapes.h"
#include "visuals.h"
#include "winter_scene.h"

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
	constexpr int NUM_GROUPS = 7;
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

	// ---- KoG
	BeginGroup(6, "KoG (видишь только ты)");
	Card = BeginCard(Left, "Края фриза", 4);
	DoToggle(Card, g_Config.m_ClKogEdges, "Светящиеся края фриза и смерти");
	{
		static CButtonContainer s_EdgesColor;
		DoColor(Card, s_EdgesColor, g_Config.m_ClKogEdgesColor, 12648320, "Цвет фриза");
		CUIRect Row = NextRow(Card, false);
		Ui()->DoScrollbarOption(&g_Config.m_ClKogEdgesWidth, &g_Config.m_ClKogEdgesWidth, &Row, "Толщина", 50, 200, &CUi::ms_LinearScrollbarScale, 0, "%");
		Row = NextRow(Card, true);
		Ui()->DoLabel(&Row, "Видно, где кончается безопасное место", 11.0f, TEXTALIGN_ML);
	}

	Card = BeginCard(Middle, "Хук и фризы", 3);
	DoToggle(Card, g_Config.m_ClKogReach, "Круг дальности хука");
	{
		CUIRect Row = NextRow(Card, false);
		Ui()->DoLabel(&Row, "Зелёное кольцо: тиммейт достаётся хуком", 11.0f, TEXTALIGN_ML);
	}
	DoToggle(Card, g_Config.m_ClKogMarks, "Крестики там, где ты фризился", true);

	Card = BeginCard(Right, "Статистика попытки", 4);
	DoToggle(Card, g_Config.m_ClKogStats, "Панель: время, фризы, рекорд");
	{
		CUIRect Row = NextRow(Card, false);
		Ui()->DoScrollbarOption(&g_Config.m_ClKogStatsY, &g_Config.m_ClKogStatsY, &Row, "Высота на экране", 0, 85, &CUi::ms_LinearScrollbarScale, 0, "%");
		Row = NextRow(Card, false);
		static CButtonContainer s_ResetKog;
		if(DoButton_Menu(&s_ResetKog, "Начать заново", 0, &Row))
			GameClient()->m_Kog.ResetAttempt();
		Row = NextRow(Card, true);
		Ui()->DoLabel(&Row, "Сбрасывает счётчики и крестики", 11.0f, TEXTALIGN_ML);
	}
	EndGroup(6);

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

	Card = BeginCard(Middle, "Последний не во фризе", 4);
	DoToggle(Card, g_Config.m_ClHudLastAlive, "Писать сверху по центру");
	{
		static CLineInput s_LastInput(g_Config.m_ClHudLastAliveText, sizeof(g_Config.m_ClHudLastAliveText));
		s_LastInput.SetEmptyText("Ваш текст");
		CUIRect Row = NextRow(Card, false);
		Ui()->DoEditBox(&s_LastInput, &Row, 12.0f);
		static CButtonContainer s_LastReset;
		DoColor(Card, s_LastReset, g_Config.m_ClHudLastAliveColor, 11337603u, "Цвет текста");
		Row = NextRow(Card, true);
		Ui()->DoScrollbarOption(&g_Config.m_ClHudLastAliveSize, &g_Config.m_ClHudLastAliveSize, &Row, "Размер", 50, 250, &CUi::ms_LinearScrollbarScale, 0u, "%");
	}

	Card = BeginCard(Middle, "Стрелки на напарников", 2);
	DoToggle(Card, g_Config.m_ClHudArrows, "Показывать за краем экрана");
	DoToggle(Card, g_Config.m_ClHudArrowsTeam, "Только своя команда", true);

	Card = BeginCard(Right, "Радар для кога", 12);
	DoToggle(Card, g_Config.m_ClHudRadar, "Включить радар");
	DoToggle(Card, g_Config.m_ClHudRadarTeam, "Только своя команда");
	DoToggle(Card, g_Config.m_ClHudRadarMap, "Показывать карту вокруг");
	DoToggle(Card, g_Config.m_ClHudRadarTextures, "Блоки как в энтити");
	DoToggle(Card, g_Config.m_ClHudRadarItems, "Оружие, сердца и щиты");
	DoToggle(Card, g_Config.m_ClHudRadarNames, "Ники на радаре");
	{
		static CButtonContainer s_RadarTees;
		CUIRect Row = NextRow(Card, false);
		if(DoButton_Menu(&s_RadarTees, g_Config.m_ClHudRadarTees ? "Игроки: точки" : "Игроки: тишки", 0, &Row))
			g_Config.m_ClHudRadarTees ^= 1;
		Row = NextRow(Card, false);
		Ui()->DoScrollbarOption(&g_Config.m_ClHudRadarTeeSize, &g_Config.m_ClHudRadarTeeSize, &Row, "Размер игроков", 60, 200, &CUi::ms_LinearScrollbarScale, 0u, "%");
		Row = NextRow(Card, false);
		Ui()->DoScrollbarOption(&g_Config.m_ClHudRadarBack, &g_Config.m_ClHudRadarBack, &Row, "Тёмный фон", 0, 100, &CUi::ms_LinearScrollbarScale, 0u, "%");
	}
	{
		CUIRect Row = NextRow(Card, false);
		Ui()->DoScrollbarOption(&g_Config.m_ClHudRadarRange, &g_Config.m_ClHudRadarRange, &Row, "Дальность", 15, 120, &CUi::ms_LinearScrollbarScale, 0u, " тайлов");
		Row = NextRow(Card, false);
		Ui()->DoScrollbarOption(&g_Config.m_ClHudRadarSize, &g_Config.m_ClHudRadarSize, &Row, "Размер", 60, 180, &CUi::ms_LinearScrollbarScale, 0u, "%");
		Row = NextRow(Card, true);
		Ui()->DoLabel(&Row, "Только где сервер разрешает зум", 11.0f, TEXTALIGN_ML);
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

	Card = BeginCard(Right, "Эффект хука", 9);
	DoToggle(Card, g_Config.m_ClFxHook, "Узор на вашем хуке");
	{
		static const char *const s_apStyles[FxShapes::NUM_LASER_STYLES] = {"Свечение", "Искры", "Спираль", "Молния", "Снег"};
		static CButtonContainer s_StyleButton, s_ModeButton, s_ColorReset;
		char aText[64];
		str_format(aText, sizeof(aText), "Узор: %s", s_apStyles[std::clamp(g_Config.m_ClFxHookStyle, 0, FxShapes::NUM_LASER_STYLES - 1)]);
		CUIRect Row = NextRow(Card, false);
		if(DoButton_Menu(&s_StyleButton, aText, 0, &Row))
			g_Config.m_ClFxHookStyle = (g_Config.m_ClFxHookStyle + 1) % FxShapes::NUM_LASER_STYLES;
		Row = NextRow(Card, false);
		if(DoButton_Menu(&s_ModeButton, g_Config.m_ClFxHookColorMode ? "Цвет: радуга" : "Цвет: свой", 0, &Row))
			g_Config.m_ClFxHookColorMode ^= 1;
		DoColor(Card, s_ColorReset, g_Config.m_ClFxHookColor, 9240486u, "Свой цвет");
		Row = NextRow(Card, false);
		Ui()->DoScrollbarOption(&g_Config.m_ClFxHookPower, &g_Config.m_ClFxHookPower, &Row, "Мощность узора", 30, 200, &CUi::ms_LinearScrollbarScale, 0u, "%");

		CUIRect Preview;
		Card.HSplitTop(4.0f * ROW_HEIGHT + 3.0f * ROW_SPACING, &Preview, &Card);
		Preview.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, 0.55f), IGraphics::CORNER_ALL, 8.0f);
		const float Time = (float)std::fmod(Client()->LocalTime(), 10000.0);
		const vec2 From(Preview.x + 18.0f, Preview.y + Preview.h * 0.7f), To(Preview.x + Preview.w - 18.0f, Preview.y + Preview.h * 0.3f);
		Ui()->ClipEnable(&Preview);
		const CFx::SShot Settings{true, g_Config.m_ClFxHookStyle, g_Config.m_ClFxHookPower, g_Config.m_ClFxHookColorMode == 0 ? 1 : 2, g_Config.m_ClFxHookColor};
		ColorRGBA Outer(1.0f, 1.0f, 1.0f, 1.0f), Inner = Outer;
		CFx::ShotColors(Settings, Time, Outer, Inner);
		GameClient()->m_Fx.DrawLaserFx(From, To, 1.0f, Time, Settings.m_Style, Settings.m_Power / 100.0f * 0.7f, Outer, Inner, 11);
		Ui()->ClipDisable();
	}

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

	Card = BeginCard(Right, "Эффекты тишки", 4);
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

	{
		static const char *const s_apCapes[FxShapes::NUM_CAPES] = {"Без плаща", "Королевский", "RGB", "Тёмный", "Ночь", "Комета", "Неон", "Пламя", "Ледяной", "Новогодний", "Пицца", "404", "Бумага", "Паутина", "Силач"};
		static bool s_CapeOpen = false;
		static CButtonContainer s_CapeButton;
		static CButtonContainer s_aCapeTiles[FxShapes::NUM_CAPES];
		constexpr int TILE_COLUMNS = 3;
		constexpr int TILE_ROWS = (FxShapes::NUM_CAPES + TILE_COLUMNS - 1) / TILE_COLUMNS;
		constexpr float TILE_HEIGHT = 62.0f;
		// the grid takes as much height as this many rows of the card
		const int GridRows = (int)std::ceil((TILE_ROWS * TILE_HEIGHT + ROW_SPACING) / (ROW_HEIGHT + ROW_SPACING));
		Card = BeginCard(Right, "Плащ", s_CapeOpen ? 2 + GridRows : 7);
		const float Time = (float)std::fmod(Client()->LocalTime(), 10000.0);
		// the cape of a tee which runs to the right, the tee is only a black circle
		const auto DrawCape = [&](const CUIRect &Area, int Type, float TeeSize) {
			const vec2 Body(Area.x + Area.w * 0.68f, Area.y + Area.h * 0.45f);
			Ui()->ClipEnable(&Area);
			CFxPainter Painter(Graphics(), GameClient()->m_Visuals.GlowTexture(), GameClient()->m_Visuals.StarTexture());
			FxShapes::Cape(Painter, FxShapes::SCape{Type, Body, Body.y + TeeSize * 0.34f, TeeSize, 1.0f, -0.85f, 0.0f, Time, 1.0f, Time * 4.0f});
			Painter.Disc(Body, TeeSize * 0.4f, ColorRGBA(0.02f, 0.02f, 0.02f, 1.0f));
			Painter.Finish();
			Ui()->ClipDisable();
		};

		const int Current = std::clamp(g_Config.m_ClVisualsCape, 0, FxShapes::NUM_CAPES - 1);
		char aText[96];
		str_format(aText, sizeof(aText), s_CapeOpen ? "Закрыть список" : "Выбрать плащ: %s", s_apCapes[Current]);
		CUIRect Button = NextRow(Card, false);
		if(DoButton_Menu(&s_CapeButton, aText, s_CapeOpen, &Button))
			s_CapeOpen = !s_CapeOpen;
		DoToggle(Card, g_Config.m_ClVisualsMask, "Маска (своя под каждый плащ)");

		if(s_CapeOpen)
		{
			const float TileWidth = Card.w / TILE_COLUMNS;
			for(int i = 0; i < FxShapes::NUM_CAPES; i++)
			{
				const CUIRect Tile{Card.x + (i % TILE_COLUMNS) * TileWidth + 2.0f, Card.y + (i / TILE_COLUMNS) * TILE_HEIGHT + 2.0f, TileWidth - 4.0f, TILE_HEIGHT - 4.0f};
				const bool Hot = Ui()->MouseInside(&Tile);
				Tile.Draw(i == Current ? ColorRGBA(0.55f, 0.35f, 0.85f, 0.75f) : ColorRGBA(0.5f, 0.65f, 0.85f, Hot ? 0.6f : 0.3f), IGraphics::CORNER_ALL, 6.0f);
				if(Ui()->DoButtonLogic(&s_aCapeTiles[i], 0, &Tile, BUTTONFLAG_LEFT))
				{
					g_Config.m_ClVisualsCape = i;
					s_CapeOpen = false;
				}
				CUIRect Picture = Tile, Name;
				Picture.HSplitBottom(12.0f, &Picture, &Name);
				if(i != FxShapes::CAPE_OFF)
					DrawCape(Picture, i, 30.0f);
				Ui()->DoLabel(&Name, s_apCapes[i], 9.0f, TEXTALIGN_MC);
			}
		}
		else
		{
			CUIRect Preview;
			Card.HSplitTop(5.0f * ROW_HEIGHT + 4.0f * ROW_SPACING, &Preview, &Card);
			Preview.Draw(ColorRGBA(0.5f, 0.65f, 0.85f, 0.55f), IGraphics::CORNER_ALL, 8.0f);
			if(Current != FxShapes::CAPE_OFF)
				DrawCape(Preview, Current, 64.0f);
			if(g_Config.m_ClVisualsMask)
			{
				Ui()->ClipEnable(&Preview);
				CFxPainter Painter(Graphics(), GameClient()->m_Visuals.GlowTexture(), GameClient()->m_Visuals.StarTexture());
				const vec2 Body(Preview.x + Preview.w * 0.68f, Preview.y + Preview.h * 0.45f);
				if(Current == FxShapes::CAPE_OFF)
					Painter.Disc(Body, 64.0f * 0.4f, ColorRGBA(0.02f, 0.02f, 0.02f, 1.0f));
				// the mask looks at the cursor, like in the game
				const vec2 ToMouse = Ui()->MousePos() - Body;
				const vec2 Look = length(ToMouse) > 1.0f ? normalize(ToMouse) : vec2(1.0f, 0.0f);
				FxShapes::Mask(Painter, g_Config.m_ClVisualsCape, Body, 64.0f, Look, Time, 1.0f);
				Painter.Finish();
				Ui()->ClipDisable();
			}
		}
	}

	RenderVisualsFx(VISUALS_FX_OWN_ALPHA, Right);

	EndGroup(2);

	// ---- Ник, скин и наряд
	BeginGroup(3, "Ник и скин");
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

	Card = BeginCard(Middle, "Переливание тишки (видите вы)", 3);
	DoToggle(Card, g_Config.m_ClRainbowTee, "Тишка переливается");
	{
		static CButtonContainer s_RainbowStyle;
		static const char *const s_apStyles[3] = {"Радуга", "Свои цвета плавно", "Свои цвета резко"};
		CUIRect Row = NextRow(Card, false);
		if(DoButton_Menu(&s_RainbowStyle, s_apStyles[std::clamp(g_Config.m_ClRainbowStyle, 0, 2)], 0, &Row))
			g_Config.m_ClRainbowStyle = (g_Config.m_ClRainbowStyle + 1) % 3;
		Row = NextRow(Card, true);
		Ui()->DoScrollbarOption(&g_Config.m_ClRainbowSpeed, &g_Config.m_ClRainbowSpeed, &Row, "Скорость", 1, 10, &CUi::ms_LinearScrollbarScale, 0u, "");
	}

	Card = BeginCard(Middle, "Смена скинов (видят все)", 9);
	{
		// the change is on while the skins or the colors on the server are changed
		bool Skins = g_Config.m_ClVisualsAutoSkin && g_Config.m_ClVisualsAutoSkinList;
		int Colors = g_Config.m_ClVisualsAutoSkin ? g_Config.m_ClVisualsAutoSkinColors : 0;
		bool Changed = false;
		static int s_SkinsId;
		CUIRect Row = NextRow(Card, false);
		if(DoButton_CheckBox(&s_SkinsId, "Менять скины по списку", Skins, &Row))
		{
			Skins = !Skins;
			Changed = true;
		}
		static CButtonContainer s_ColorsButton;
		static const char *const s_apColors[3] = {"Цвета на сервере не менять", "Цвета на сервере: радуга", "Цвета на сервере: случайные"};
		Row = NextRow(Card, false);
		if(DoButton_Menu(&s_ColorsButton, s_apColors[std::clamp(Colors, 0, 2)], 0, &Row))
		{
			Colors = (Colors + 1) % 3;
			Changed = true;
		}
		if(Changed)
		{
			g_Config.m_ClVisualsAutoSkinList = Skins;
			g_Config.m_ClVisualsAutoSkinColors = Colors;
			g_Config.m_ClVisualsAutoSkin = Skins || Colors != 0;
		}
		Row = NextRow(Card, false);
		Ui()->DoScrollbarOption(&g_Config.m_ClVisualsAutoSkinInterval, &g_Config.m_ClVisualsAutoSkinInterval, &Row, "Каждые", 6, 120, &CUi::ms_LinearScrollbarScale, 0u, " сек");

		static CLineInput s_aInputs[5] = {
			CLineInput(g_Config.m_ClVisualsAutoSkin1, sizeof(g_Config.m_ClVisualsAutoSkin1)),
			CLineInput(g_Config.m_ClVisualsAutoSkin2, sizeof(g_Config.m_ClVisualsAutoSkin2)),
			CLineInput(g_Config.m_ClVisualsAutoSkin3, sizeof(g_Config.m_ClVisualsAutoSkin3)),
			CLineInput(g_Config.m_ClVisualsAutoSkin4, sizeof(g_Config.m_ClVisualsAutoSkin4)),
			CLineInput(g_Config.m_ClVisualsAutoSkin5, sizeof(g_Config.m_ClVisualsAutoSkin5))};
		static CButtonContainer s_aCurrentButtons[5];
		for(int i = 0; i < 5; i++)
		{
			CUIRect Line = NextRow(Card, false), Edit, Current;
			Line.VSplitRight(80.0f, &Edit, &Current);
			Edit.VSplitRight(4.0f, &Edit, nullptr);
			s_aInputs[i].SetEmptyText("Имя скина");
			Ui()->DoEditBox(&s_aInputs[i], &Edit, 12.0f);
			if(DoButton_Menu(&s_aCurrentButtons[i], "Мой скин", 0, &Current))
				s_aInputs[i].Set(g_Config.m_ClPlayerSkin);
		}
		Row = NextRow(Card, true);
		Ui()->DoLabel(&Row, "Сервер принимает смену не чаще раза в 5 сек", 10.0f, TEXTALIGN_ML);
	}

	EndGroup(3);

	// ---- Новый год
	BeginGroup(4, "Новый год");
	Card = BeginCard(Left, "Новогодний наряд", 10);
	DoToggle(Card, g_Config.m_ClVisualsWinterHat, "Шапка на вашей тишке");
	{
		static const char *const s_apHats[WinterScene::NUM_HATS] = {"Санта", "Колпак эльфа", "Оленьи рога", "Шапка с помпоном", "Наушники"};
		static CButtonContainer s_HatButton, s_ScarfReset;
		char aText[64];
		str_format(aText, sizeof(aText), "Шапка: %s", s_apHats[std::clamp(g_Config.m_ClVisualsHatType, 0, (int)WinterScene::NUM_HATS - 1)]);
		CUIRect Row = NextRow(Card, false);
		if(DoButton_Menu(&s_HatButton, aText, 0, &Row))
			g_Config.m_ClVisualsHatType = (g_Config.m_ClVisualsHatType + 1) % WinterScene::NUM_HATS;
		Row = NextRow(Card, false);
		Ui()->DoScrollbarOption(&g_Config.m_ClVisualsWinterHatScale, &g_Config.m_ClVisualsWinterHatScale, &Row, "Размер шапки", 50, 300, &CUi::ms_LinearScrollbarScale, 0u, "%");
		DoToggle(Card, g_Config.m_ClVisualsScarf, "Шарф");
		DoColor(Card, s_ScarfReset, g_Config.m_ClVisualsScarfColor, 65461u, "Цвет шарфа");

		CUIRect Preview;
		Card.HSplitTop(5.0f * ROW_HEIGHT + 4.0f * ROW_SPACING, &Preview, &Card);
		Preview.Draw(ColorRGBA(0.5f, 0.65f, 0.85f, 0.55f), IGraphics::CORNER_ALL, 8.0f);
		const float Time = (float)std::fmod(Client()->LocalTime(), 10000.0);
		const vec2 Body(Preview.x + Preview.w / 2.0f, Preview.y + Preview.h * 0.58f);
		Ui()->ClipEnable(&Preview);
		CFxPainter Painter(Graphics(), GameClient()->m_Visuals.GlowTexture(), GameClient()->m_Visuals.StarTexture());
		Painter.Disc(Body, 26.0f, ColorRGBA(0.02f, 0.02f, 0.02f, 1.0f));
		if(g_Config.m_ClVisualsScarf)
			WinterScene::Scarf(Painter, Body, 64.0f, 0.3f, Time, color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClVisualsScarfColor)), 1.0f);
		if(g_Config.m_ClVisualsWinterHat && g_Config.m_ClVisualsHatType != WinterScene::HAT_SANTA)
			WinterScene::Hat(Painter, g_Config.m_ClVisualsHatType, Body, 64.0f, 1.0f, 0.0f, Time, 1.0f);
		Painter.Finish();
		if(g_Config.m_ClVisualsWinterHat && g_Config.m_ClVisualsHatType == WinterScene::HAT_SANTA)
		{
			Graphics()->TextureClear();
			Ui()->DoLabel(&Preview, "Шапка Санты видна в игре", 10.0f, TEXTALIGN_BC);
		}
		Ui()->ClipDisable();
	}

	RenderVisualsFx(VISUALS_FX_XMAS, Left);

	Card = BeginCard(Middle, "Снег", 7);
	DoToggle(Card, g_Config.m_ClVisualsSnow, "Падающий снег");
	DoToggle(Card, g_Config.m_ClVisualsSnowLanding, "Снег при приземлении");
	{
		const auto DoSlider = [&](int &Value, const char *pText, int Min, int Max, bool Last = false) {
			CUIRect Row = NextRow(Card, Last);
			Ui()->DoScrollbarOption(&Value, &Value, &Row, pText, Min, Max, &CUi::ms_LinearScrollbarScale, 0u, "%");
		};
		DoSlider(g_Config.m_ClSnowAmount, "Количество", 30, 200);
		DoSlider(g_Config.m_ClSnowSize, "Размер", 50, 200);
		DoSlider(g_Config.m_ClSnowSpeed, "Скорость", 30, 250);
		DoSlider(g_Config.m_ClSnowWind, "Ветер", -300, 300);
		DoSlider(g_Config.m_ClSnowFrost, "Иней по краям", 0, 100, true);
	}

	Card = BeginCard(Middle, "Ёлки и декор на карте", 10);
	DoToggle(Card, g_Config.m_ClDecor, "Расставлять на полу карты");
	{
		static const char *const s_apNames[HolidayShapes::NUM_DECOR] = {"Ёлки", "Снеговики", "Подарки", "Колобок", "Хук", "Котики", "Собачки", "Какашки", "Туалеты", "Грибы"};
		static int s_aIds[HolidayShapes::NUM_DECOR];
		for(int Line = 0; Line < HolidayShapes::NUM_DECOR / 2; Line++)
		{
			CUIRect Row = NextRow(Card, false), A, B;
			Row.VSplitMid(&A, &B, 4.0f);
			for(int k = 0; k < 2; k++)
			{
				const int i = Line * 2 + k;
				const bool On = (g_Config.m_ClDecorMask >> i) & 1;
				if(DoButton_CheckBox(&s_aIds[i], s_apNames[i], On, k == 0 ? &A : &B))
					g_Config.m_ClDecorMask ^= 1 << i;
			}
		}
	}
	DoToggle(Card, g_Config.m_ClDecorGifts, "Подарки под ёлкой");
	DoToggle(Card, g_Config.m_ClDecorSnow, "Сугроб под предметом");
	{
		CUIRect Row = NextRow(Card, false);
		Ui()->DoScrollbarOption(&g_Config.m_ClDecorGap, &g_Config.m_ClDecorGap, &Row, "Расстояние", 8, 60, &CUi::ms_LinearScrollbarScale, 0u, " тайлов");
		Row = NextRow(Card, true);
		Ui()->DoLabel(&Row, "Только на ровном полу 3 тайла без помех", 11.0f, TEXTALIGN_ML);
	}

	Card = BeginCard(Right, "Питомец", 8);
	{
		static const char *const s_apPets[HolidayShapes::NUM_PETS] = {"Нет", "Олень", "Дед Мороз", "Кошка", "Собачка", "Пингвин"};
		static CButtonContainer s_PetButton;
		const int Pet = std::clamp(g_Config.m_ClPet, 0, (int)HolidayShapes::NUM_PETS - 1);
		char aText[64];
		str_format(aText, sizeof(aText), "Питомец: %s", s_apPets[Pet]);
		CUIRect Row = NextRow(Card, false);
		if(DoButton_Menu(&s_PetButton, aText, 0, &Row))
			g_Config.m_ClPet = (Pet + 1) % HolidayShapes::NUM_PETS;
		Row = NextRow(Card, false);
		Ui()->DoScrollbarOption(&g_Config.m_ClPetSize, &g_Config.m_ClPetSize, &Row, "Размер", 60, 160, &CUi::ms_LinearScrollbarScale, 0u, "%");
		CUIRect Preview;
		Card.HSplitTop(6.0f * ROW_HEIGHT + 5.0f * ROW_SPACING, &Preview, &Card);
		Preview.Draw(ColorRGBA(0.5f, 0.65f, 0.85f, 0.55f), IGraphics::CORNER_ALL, 8.0f);
		if(Pet != HolidayShapes::PET_OFF)
		{
			const float Time = (float)std::fmod(Client()->LocalTime(), 10000.0);
			Ui()->ClipEnable(&Preview);
			CFxPainter Painter(Graphics(), GameClient()->m_Visuals.GlowTexture(), GameClient()->m_Visuals.StarTexture());
			HolidayShapes::Pet(Painter, Pet, vec2(Preview.x + Preview.w / 2.0f, Preview.y + Preview.h - 14.0f), 1.5f * g_Config.m_ClPetSize / 100.0f, 1.0f, Time, Time * 6.0f);
			Painter.Finish();
			Ui()->ClipDisable();
		}
	}

	EndGroup(4);

	// ---- Мир и экран
	BeginGroup(5, "Мир и экран");
	Card = BeginCard(Left, "Мир", 3);
	DoToggle(Card, g_Config.m_ClVisualsFireflies, "Светлячки");
	DoToggle(Card, g_Config.m_ClVisualsPetals, "Лепестки сакуры");
	DoToggle(Card, g_Config.m_ClVisualsBubbles, "Мыльные пузыри", true);

	Card = BeginCard(Left, "Атмосфера", 3);
	DoToggle(Card, g_Config.m_ClFxEmbers, "Угольки снизу");
	DoToggle(Card, g_Config.m_ClFxHearts, "Сердечки");
	DoToggle(Card, g_Config.m_ClFxLightning, "Гроза со вспышками", true);

	Card = BeginCard(Middle, "Скорость", 3);
	DoToggle(Card, g_Config.m_ClVisualsSpeedLines, "Линии скорости");
	DoToggle(Card, g_Config.m_ClVisualsSpeedVignette, "Свечение по краям экрана");
	DoToggle(Card, g_Config.m_ClVisualsSpeedMeter, "Шкала скорости внизу", true);

	{
		const auto DoCycle = [&](CButtonContainer &Button, int &Value, const char *const *apNames, int Num, const char *pPrefix) {
			char aText[96];
			str_format(aText, sizeof(aText), "%s: %s", pPrefix, apNames[std::clamp(Value, 0, Num - 1)]);
			CUIRect Row = NextRow(Card, false);
			if(DoButton_Menu(&Button, aText, 0, &Row))
				Value = (Value + 1) % Num;
		};
		const auto DoSlider = [&](int &Value, const char *pText, int Min, int Max) {
			CUIRect Row = NextRow(Card, false);
			Ui()->DoScrollbarOption(&Value, &Value, &Row, pText, Min, Max, &CUi::ms_LinearScrollbarScale, 0u, "%");
		};

		Card = BeginCard(Middle, "Прыжки", 5);
		DoToggle(Card, g_Config.m_ClFxJumps, "Сколько прыжков осталось");
		static CButtonContainer s_JumpStyle, s_JumpPlace, s_JumpReset;
		static const char *const s_apJumpStyles[4] = {"Точки", "Ромбы", "Чёрточки", "Звёзды"};
		static const char *const s_apPlaces[3] = {"Под тии", "Над тии", "Сбоку"};
		DoCycle(s_JumpStyle, g_Config.m_ClFxJumpsStyle, s_apJumpStyles, 4, "Вид");
		DoCycle(s_JumpPlace, g_Config.m_ClFxJumpsPlace, s_apPlaces, 3, "Где");
		DoSlider(g_Config.m_ClFxJumpsSize, "Размер", 50, 200);
		DoColor(Card, s_JumpReset, g_Config.m_ClFxJumpsColor, 9240500u, "Цвет", true);

		Card = BeginCard(Middle, "Время фриза", 4);
		DoToggle(Card, g_Config.m_ClFxFreezeRing, "Сколько ещё во фризе");
		static CButtonContainer s_RingStyle, s_RingReset;
		static const char *const s_apRingStyles[4] = {"Кольцо", "Льдинки", "Полоска над тии", "Неон"};
		DoCycle(s_RingStyle, g_Config.m_ClFxRingStyle, s_apRingStyles, 4, "Вид");
		DoSlider(g_Config.m_ClFxRingSize, "Размер", 60, 180);
		DoColor(Card, s_RingReset, g_Config.m_ClFxRingColor, 9240512u, "Цвет", true);
	}

	Card = BeginCard(Left, "Моменты", 4);
	DoToggle(Card, g_Config.m_ClFxAirBurst, "Крылышки на прыжке в воздухе");
	DoToggle(Card, g_Config.m_ClFxLandWave, "Волна от приземления");
	DoToggle(Card, g_Config.m_ClFxIceBreak, "Лёд разлетается при анфризе");
	{
		static CButtonContainer s_NewColorReset;
		DoColor(Card, s_NewColorReset, g_Config.m_ClFxNewColor, 13107124u, "Цвет", true);
	}

	{
		Card = BeginCard(Left, "Искры хука", 5);
		DoToggle(Card, g_Config.m_ClFxHookSparks, "Искры, где держит хук");
		static CButtonContainer s_SparkStyle, s_SparkReset;
		static const char *const s_apSparks[5] = {"Звёзды", "Молния", "Огонь", "Лёд", "Сердечки"};
		char aText[64];
		str_format(aText, sizeof(aText), "Вид: %s", s_apSparks[std::clamp(g_Config.m_ClFxHookSparksStyle, 0, 4)]);
		CUIRect Row = NextRow(Card, false);
		if(DoButton_Menu(&s_SparkStyle, aText, 0, &Row))
			g_Config.m_ClFxHookSparksStyle = (g_Config.m_ClFxHookSparksStyle + 1) % 5;
		Row = NextRow(Card, false);
		Ui()->DoScrollbarOption(&g_Config.m_ClFxHookSparksSize, &g_Config.m_ClFxHookSparksSize, &Row, "Размер", 50, 200, &CUi::ms_LinearScrollbarScale, 0u, "%");
		DoToggle(Card, g_Config.m_ClFxHookSparksHold, "Горят, пока хук держит");
		DoColor(Card, s_SparkReset, g_Config.m_ClFxHookSparksColor, 1900468u, "Цвет", true);
	}

	Card = BeginCard(Middle, "Другие игроки (видишь только ты)", 7);
	{
		// the gunpack which the others get
		static CButtonContainer s_PackPrev, s_PackNext;
		static std::vector<std::string> s_vPacks;
		static double s_PacksListed = -10.0;
		if(Client()->LocalTime() - s_PacksListed > 3.0)
		{
			s_vPacks = GameClient()->m_Looks.PackNames();
			s_PacksListed = Client()->LocalTime();
		}
		int Current = -1;
		for(int i = 0; i < (int)s_vPacks.size(); i++)
			if(str_comp(s_vPacks[i].c_str(), g_Config.m_ClOthersGunpack) == 0)
				Current = i;
		CUIRect Row = NextRow(Card, false), Prev, Next;
		Row.VSplitLeft(26.0f, &Prev, &Row);
		Row.VSplitRight(26.0f, &Row, &Next);
		char aText[96];
		str_format(aText, sizeof(aText), "Ганпак: %s", g_Config.m_ClOthersGunpack[0] ? g_Config.m_ClOthersGunpack : "как у тебя");
		Ui()->DoLabel(&Row, aText, 13.0f, TEXTALIGN_MC);
		int Step = 0;
		if(DoButton_Menu(&s_PackPrev, "<", 0, &Prev))
			Step = -1;
		if(DoButton_Menu(&s_PackNext, ">", 0, &Next))
			Step = 1;
		if(Step != 0)
		{
			// -1 stands for your own, it comes before the first one
			const int Count = (int)s_vPacks.size() + 1;
			const int Index = (Current + 1 + Step + Count) % Count - 1;
			str_copy(g_Config.m_ClOthersGunpack, Index < 0 ? "" : s_vPacks[Index].c_str());
		}
	}
	{
		static CLineInput s_SkinInput(g_Config.m_ClOthersSkin, sizeof(g_Config.m_ClOthersSkin));
		CUIRect Row = NextRow(Card, false), Label;
		Row.VSplitLeft(100.0f, &Label, &Row);
		Ui()->DoLabel(&Label, "Скин на всех:", 13.0f, TEXTALIGN_ML);
		s_SkinInput.SetEmptyText("свои у каждого");
		Ui()->DoEditBox(&s_SkinInput, &Row, 12.0f);

		Row = NextRow(Card, false);
		CUIRect Mine, Off;
		Row.VSplitMid(&Mine, &Off, 6.0f);
		static CButtonContainer s_MineButton, s_OffButton;
		if(DoButton_Menu(&s_MineButton, "Как мой", 0, &Mine))
			s_SkinInput.Set(g_Config.m_ClPlayerSkin);
		if(DoButton_Menu(&s_OffButton, "Убрать", 0, &Off))
			s_SkinInput.Set("");
		DoToggle(Card, g_Config.m_ClOthersSkinColors, "С моими цветами");

		// how the others look now, two rows high
		CUIRect Preview = NextRow(Card, false);
		const CUIRect Second = NextRow(Card, false);
		Preview.h = Second.y + Second.h - Preview.y;
		if(g_Config.m_ClOthersSkin[0])
		{
			const CTeeRenderInfo TeeInfo = GetTeeRenderInfo(vec2(Preview.h, Preview.h), g_Config.m_ClOthersSkin, g_Config.m_ClOthersSkinColors && g_Config.m_ClPlayerUseCustomColor, g_Config.m_ClPlayerColorBody, g_Config.m_ClPlayerColorFeet);
			RenderTools()->RenderIdleTeeAtCenter(&TeeInfo, vec2(Preview.x + Preview.w / 2.0f, Preview.y + Preview.h * 0.55f));
		}
		DoToggle(Card, g_Config.m_ClHookedMarker, "Метка: кто держит тебя хуком", true);
	}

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

	EndGroup(5);

	s_Scroll.AddRect(CUIRect{MainView.x, MainView.y, MainView.w, Page.y - MainView.y});
	s_Scroll.End();
}
