#include "menus.h"

#include <base/color.h>

#include <engine/graphics.h>
#include <engine/keys.h>
#include <engine/shared/config.h>
#include <engine/textrender.h>

#include <game/client/gameclient.h>
#include <game/client/ui.h>
#include <game/client/ui_scrollregion.h>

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

	// три колонки карточек, разделы идут друг под другом
	CUIRect Left, Middle, Right, Rest;
	MainView.VSplitLeft((MainView.w - 20.0f) / 3.0f, &Left, &Rest);
	Rest.VSplitLeft(10.0f, nullptr, &Rest);
	Rest.VSplitLeft((MainView.w - 20.0f) / 3.0f, &Middle, &Right);
	Right.VSplitLeft(10.0f, nullptr, &Right);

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

	// сверху эффекты, ниже остальные визуалы
	RenderVisualsFx(Left, Middle, Right);
	const float Below = std::max(Left.y, std::max(Middle.y, Right.y));
	for(CUIRect *pColumn : {&Left, &Middle, &Right})
		pColumn->y = Below;

	// левая колонка
	CUIRect Card = BeginCard(Left, "Новый год", 4);
	DoToggle(Card, g_Config.m_ClVisualsWinterHat, "Шапка на вашей тишке");
	{
		CUIRect Row = NextRow(Card, false);
		Ui()->DoScrollbarOption(&g_Config.m_ClVisualsWinterHatScale, &g_Config.m_ClVisualsWinterHatScale, &Row, "Размер шапки (большие тии — больше)", 50, 300, &CUi::ms_LinearScrollbarScale, 0u, "%");
	}
	DoToggle(Card, g_Config.m_ClVisualsSnow, "Падающий снег");
	DoToggle(Card, g_Config.m_ClVisualsSnowLanding, "Снег при приземлении", true);

	Card = BeginCard(Left, "Мир", 3);
	DoToggle(Card, g_Config.m_ClVisualsFireflies, "Светлячки");
	DoToggle(Card, g_Config.m_ClVisualsPetals, "Лепестки сакуры");
	DoToggle(Card, g_Config.m_ClVisualsBubbles, "Мыльные пузыри", true);


	Card = BeginCard(Left, "Атмосфера", 3);
	DoToggle(Card, g_Config.m_ClFxEmbers, "Угольки снизу");
	DoToggle(Card, g_Config.m_ClFxHearts, "Сердечки");
	DoToggle(Card, g_Config.m_ClFxLightning, "Гроза со вспышками", true);

	Card = BeginCard(Left, "Курсор", 1);
	DoToggle(Card, g_Config.m_ClVisualsCursorTrail, "Белый след курсора", true);

	// средняя колонка
	Card = BeginCard(Middle, "Линейка", 4);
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

	Card = BeginCard(Middle, "Эффекты тишки", 5);
	DoToggle(Card, g_Config.m_ClVisualsAura, "Аура цвета скина");
	DoToggle(Card, g_Config.m_ClVisualsTrail, "Радужный след");
	DoToggle(Card, g_Config.m_ClVisualsJumpRings, "Кольца при прыжке");
	DoToggle(Card, g_Config.m_ClVisualsEcho, "Шлейф из копий тии");
	DoToggle(Card, g_Config.m_ClVisualsDust, "Пыль при беге", true);

	Card = BeginCard(Middle, "Плащ", 1);
	{
		static CButtonContainer s_CapeButton;
		const char *apCapes[4] = {"Выключен", "Королевский", "RGB", "Тёмный с маской"};
		char aText[64];
		str_format(aText, sizeof(aText), "Плащ: %s", apCapes[std::clamp(g_Config.m_ClVisualsCape, 0, 3)]);
		CUIRect Button = NextRow(Card, true);
		if(DoButton_Menu(&s_CapeButton, aText, 0, &Button))
			g_Config.m_ClVisualsCape = (g_Config.m_ClVisualsCape + 1) % 4;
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

	Card = BeginCard(Middle, "Шлейф тии: настройка", 3);
	{
		CUIRect Row = NextRow(Card, false);
		Ui()->DoScrollbarOption(&g_Config.m_ClVisualsEchoCount, &g_Config.m_ClVisualsEchoCount, &Row, "Копий", 3, 30, &CUi::ms_LinearScrollbarScale, 0u, "");
		Row = NextRow(Card, false);
		Ui()->DoScrollbarOption(&g_Config.m_ClVisualsEchoGap, &g_Config.m_ClVisualsEchoGap, &Row, "Расстояние", 4, 40, &CUi::ms_LinearScrollbarScale, 0u, "");
		Row = NextRow(Card, true);
		Ui()->DoScrollbarOption(&g_Config.m_ClVisualsEchoAlpha, &g_Config.m_ClVisualsEchoAlpha, &Row, "Видимость", 10, 100, &CUi::ms_LinearScrollbarScale, 0u, "%");
	}

	Card = BeginCard(Middle, "Снаряды", 6);
	DoToggle(Card, g_Config.m_ClVisualsGrenadeGlow, "Свечение гранаты вместо дыма");
	{
		CUIRect Row = NextRow(Card, false);
		Ui()->DoScrollbarOption(&g_Config.m_ClVisualsGrenadeGlowSize, &g_Config.m_ClVisualsGrenadeGlowSize, &Row, "Размер свечения", 50, 300, &CUi::ms_LinearScrollbarScale, 0u, "%");
		static CButtonContainer s_GlowReset;
		DoColor(Card, s_GlowReset, g_Config.m_ClVisualsGrenadeGlowColor, 1179519u, "Цвет свечения");
	}
	DoToggle(Card, g_Config.m_ClVisualsAfterimage, "Копии снарядов с затуханием");
	{
		CUIRect Row = NextRow(Card, false);
		Ui()->DoScrollbarOption(&g_Config.m_ClVisualsAfterimageCount, &g_Config.m_ClVisualsAfterimageCount, &Row, "Копий", 2, 16, &CUi::ms_LinearScrollbarScale, 0u, "");
		Row = NextRow(Card, true);
		Ui()->DoScrollbarOption(&g_Config.m_ClVisualsAfterimageGap, &g_Config.m_ClVisualsAfterimageGap, &Row, "Расстояние", 1, 10, &CUi::ms_LinearScrollbarScale, 0u, "");
	}

	// правая колонка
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

	Card = BeginCard(Right, "Скорость", 3);
	DoToggle(Card, g_Config.m_ClVisualsSpeedLines, "Линии скорости");
	DoToggle(Card, g_Config.m_ClVisualsSpeedVignette, "Свечение по краям экрана");
	DoToggle(Card, g_Config.m_ClVisualsSpeedMeter, "Шкала скорости внизу", true);

	Card = BeginCard(Right, "Камера в игре (мульти-просмотр)", 6);
	DoToggle(Card, g_Config.m_ClSelfCam, "Держать в кадре себя и других");
	DoToggle(Card, g_Config.m_ClSelfCamZoom, "Отдалять (где зум разрешён)");
	{
		CUIRect Row = NextRow(Card, false);
		Ui()->DoScrollbarOption(&g_Config.m_ClSelfCamDistance, &g_Config.m_ClSelfCamDistance, &Row, "Не дальше", 10, 80, &CUi::ms_LinearScrollbarScale, 0u, " тайлов");
		Row = NextRow(Card, false);
		Ui()->DoScrollbarOption(&g_Config.m_ClSelfCamSpeed, &g_Config.m_ClSelfCamSpeed, &Row, "Скорость камеры", 1, 20, &CUi::ms_LinearScrollbarScale, 0u, "");
		Row = NextRow(Card, false);
		Ui()->DoLabel(&Row, "В игре: правый Shift — выбрать игроков", 11.0f, TEXTALIGN_ML);
		Row = NextRow(Card, true);
		Ui()->DoLabel(&Row, "Клавиша вкл/выкл: bind <клавиша> \"toggle cl_self_cam 0 1\"", 11.0f, TEXTALIGN_ML);
	}

	Card = BeginCard(Right, "Переливающийся ник (везде)", 7);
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

	const float Bottom = std::max(Left.y, std::max(Middle.y, Right.y));
	s_Scroll.AddRect(CUIRect(MainView.x, MainView.y, MainView.w, Bottom - MainView.y));
	s_Scroll.End();

}
