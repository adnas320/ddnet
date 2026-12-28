#include "menus.h"

#include "fx_painter.h"
#include "fx_shapes.h"
#include "holiday_shapes.h"
#include "paint.h"

#include <base/color.h>
#include <base/str.h>

#include <engine/client.h>
#include <engine/graphics.h>
#include <engine/http.h>
#include <engine/shared/config.h>
#include <engine/storage.h>
#include <engine/textrender.h>

#include <game/client/gameclient.h>
#include <game/client/ui.h>
#include <game/client/ui_listbox.h>
#include <game/client/ui_scrollregion.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

// Все тексты на этих страницах намеренно только на русском (без Localize).

namespace {

const float CARD_PADDING = 10.0f;
const float CARD_TITLE_HEIGHT = 30.0f;
const float ROW_HEIGHT = 20.0f;
const float ROW_SPACING = 5.0f;

} // namespace

// Рисует карточку с заголовком и возвращает область для строк.
#define CARD_HELPERS \
	[[maybe_unused]] const auto BeginCard = [&](CUIRect &Column, const char *pTitle, int NumRows) { \
		CUIRect Card, Label; \
		const float Height = 2.0f * CARD_PADDING + CARD_TITLE_HEIGHT + NumRows * ROW_HEIGHT + (NumRows - 1) * ROW_SPACING; \
		Column.HSplitTop(Height, &Card, &Column); \
		Column.HSplitTop(10.0f, nullptr, &Column); \
		Card.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, 0.25f), IGraphics::CORNER_ALL, 10.0f); \
		Card.Margin(CARD_PADDING, &Card); \
		Card.HSplitTop(CARD_TITLE_HEIGHT, &Label, &Card); \
		Ui()->DoLabel(&Label, pTitle, 18.0f, TEXTALIGN_ML); \
		return Card; \
	}; \
	[[maybe_unused]] const auto NextRow = [&](CUIRect &Card, bool Last = false) { \
		CUIRect Row; \
		Card.HSplitTop(ROW_HEIGHT, &Row, &Card); \
		if(!Last) \
			Card.HSplitTop(ROW_SPACING, nullptr, &Card); \
		return Row; \
	}; \
	[[maybe_unused]] const auto DoToggle = [&](CUIRect &Card, int &Value, const char *pText, bool Last = false) { \
		CUIRect Button = NextRow(Card, Last); \
		if(DoButton_CheckBox(&Value, pText, Value, &Button)) \
			Value ^= 1; \
	}; \
	[[maybe_unused]] const auto DoText = [&](CUIRect &Card, const char *pText, bool Last = false) { \
		CUIRect Row = NextRow(Card, Last); \
		Ui()->DoLabel(&Row, pText, 12.0f, TEXTALIGN_ML); \
	}; \
	[[maybe_unused]] const auto DoColor = [&](CUIRect &Card, unsigned int &Value, const char *pText, bool Last = false) { \
		CUIRect Row = NextRow(Card, Last); \
		CUIRect Label, ColorButton; \
		Row.VSplitRight(60.0f, &Label, &ColorButton); \
		Ui()->DoLabel(&Label, pText, 13.0f, TEXTALIGN_ML); \
		DoButton_ColorPicker(&ColorButton, &Value, false); \
	};

// ---------------------------------------------------------------- Скин и цвета

void CMenus::RenderSettingsSkin(CUIRect MainView)
{
	CARD_HELPERS
	CUIRect Left, Right;
	MainView.VSplitMid(&Left, &Right, 10.0f);

	CUIRect Card = BeginCard(Left, "Автосмена скина и цветов", 14);
	DoToggle(Card, g_Config.m_ClVisualsAutoSkin, "Включить автосмену");
	{
		CUIRect Row = NextRow(Card);
		Ui()->DoScrollbarOption(&g_Config.m_ClVisualsAutoSkinInterval, &g_Config.m_ClVisualsAutoSkinInterval, &Row, "Менять каждые", 6, 120, &CUi::ms_LinearScrollbarScale, 0u, " сек");
	}
	DoText(Card, "Сервер принимает смену скина не чаще раза в 5 секунд (минимум здесь 6).");
	{
		static CButtonContainer s_ColorsButton;
		const char *apModes[3] = {"Цвета не менять", "Цвета: радуга плавно", "Цвета: случайные резко"};
		CUIRect Row = NextRow(Card);
		if(DoButton_Menu(&s_ColorsButton, apModes[std::clamp(g_Config.m_ClVisualsAutoSkinColors, 0, 2)], 0, &Row))
			g_Config.m_ClVisualsAutoSkinColors = (g_Config.m_ClVisualsAutoSkinColors + 1) % 3;
	}
	DoToggle(Card, g_Config.m_ClVisualsAutoSkinList, "Менять скины по списку (до 5)");
	{
		static CLineInput s_aInputs[5] = {
			CLineInput(g_Config.m_ClVisualsAutoSkin1, sizeof(g_Config.m_ClVisualsAutoSkin1)),
			CLineInput(g_Config.m_ClVisualsAutoSkin2, sizeof(g_Config.m_ClVisualsAutoSkin2)),
			CLineInput(g_Config.m_ClVisualsAutoSkin3, sizeof(g_Config.m_ClVisualsAutoSkin3)),
			CLineInput(g_Config.m_ClVisualsAutoSkin4, sizeof(g_Config.m_ClVisualsAutoSkin4)),
			CLineInput(g_Config.m_ClVisualsAutoSkin5, sizeof(g_Config.m_ClVisualsAutoSkin5))};
		static CButtonContainer s_aCurrentButtons[5];
		for(int i = 0; i < 5; i++)
		{
			CUIRect Row = NextRow(Card), Edit, Current;
			Row.VSplitRight(90.0f, &Edit, &Current);
			Edit.VSplitRight(6.0f, &Edit, nullptr);
			Ui()->DoEditBox(&s_aInputs[i], &Edit, 13.0f);
			Current.HMargin(1.0f, &Current);
			if(DoButton_Menu(&s_aCurrentButtons[i], "Мой скин", 0, &Current))
				s_aInputs[i].Set(g_Config.m_ClPlayerSkin);
		}
	}
	DoText(Card, "Имена скинов смотрите во вкладке Tee.");
	{
		static CButtonContainer s_RestoreButton;
		CUIRect Row = NextRow(Card);
		if(DoButton_Menu(&s_RestoreButton, "Вернуть мой скин и цвета", 0, &Row))
		{
			GameClient()->m_Visuals.RestoreSkin();
			g_Config.m_ClVisualsAutoSkin = 0;
		}
	}
	{
		static CButtonContainer s_SaveButton;
		CUIRect Row = NextRow(Card, true);
		if(DoButton_Menu(&s_SaveButton, "Запомнить текущие как мои", 0, &Row))
			GameClient()->m_Visuals.SaveOriginalSkin();
	}

	Card = BeginCard(Right, "Радужный режим (видите только вы)", 8);
	DoToggle(Card, g_Config.m_ClRainbowTee, "Переливается тишка");
	DoToggle(Card, g_Config.m_ClRainbowHook, "Переливается хук");
	DoToggle(Card, g_Config.m_ClRainbowWeapon, "Переливается оружие");
	{
		static CButtonContainer s_StyleButton;
		const char *apStyles[3] = {"Стиль: радуга", "Стиль: свои цвета плавно", "Стиль: свои цвета резко"};
		CUIRect Row = NextRow(Card);
		if(DoButton_Menu(&s_StyleButton, apStyles[std::clamp(g_Config.m_ClRainbowStyle, 0, 2)], 0, &Row))
			g_Config.m_ClRainbowStyle = (g_Config.m_ClRainbowStyle + 1) % 3;
	}
	{
		CUIRect Row = NextRow(Card);
		Ui()->DoScrollbarOption(&g_Config.m_ClRainbowSpeed, &g_Config.m_ClRainbowSpeed, &Row, "Скорость", 1, 10, &CUi::ms_LinearScrollbarScale, 0u, "");
	}
	DoColor(Card, g_Config.m_ClRainbowColor1, "Свой цвет 1");
	DoColor(Card, g_Config.m_ClRainbowColor2, "Свой цвет 2");
	DoColor(Card, g_Config.m_ClRainbowColor3, "Свой цвет 3", true);
}

// ---------------------------------------------------------------- Ганпаки

void CMenus::RenderSettingsGunpack(CUIRect MainView)
{
	RenderGunpackMixer(MainView);
}

// ---------------------------------------------------------------- Рисование

void CMenus::RenderSettingsPaint(CUIRect MainView)
{
	CARD_HELPERS
	CUIRect Left, Right;
	MainView.VSplitMid(&Left, &Right, 10.0f);
	CPaint &Paint = GameClient()->m_Paint;

	CUIRect Card = BeginCard(Left, "Рисование в игре", 10);
	DoToggle(Card, g_Config.m_ClPaintEnabled, "Рисование включено");
	{
		CUIRect Row = NextRow(Card), Label;
		Row.VSplitLeft(150.0f, &Label, &Row);
		Ui()->DoLabel(&Label, "Клавиша (зажать):", 13.0f, TEXTALIGN_ML);
		static CButtonContainer s_KeyReader, s_KeyClear;
		const CBindSlot Current(g_Config.m_ClPaintKey > 0 ? g_Config.m_ClPaintKey : KEY_UNKNOWN, KeyModifier::NONE);
		const CKeyBinder::CKeyReaderResult Result = GameClient()->m_KeyBinder.DoKeyReader(&s_KeyReader, &s_KeyClear, &Row, Current, false);
		if(!Result.m_Aborted && Result.m_Bind != Current)
			Paint.SetKey(Result.m_Bind.m_Key == KEY_UNKNOWN ? 0 : Result.m_Bind.m_Key);
	}
	DoColor(Card, g_Config.m_ClPaintColor, "Цвет рисунка");
	DoToggle(Card, g_Config.m_ClPaintRainbow, "Радужный рисунок");
	{
		CUIRect Row = NextRow(Card);
		Ui()->DoScrollbarOption(&g_Config.m_ClPaintWidth, &g_Config.m_ClPaintWidth, &Row, "Толщина", 2, 40, &CUi::ms_LinearScrollbarScale, 0u, "");
	}
	{
		static int s_Infinite;
		s_Infinite = g_Config.m_ClPaintLifetime == 0;
		CUIRect Row = NextRow(Card);
		if(DoButton_CheckBox(&s_Infinite, "Рисунок не исчезает (бесконечно)", s_Infinite, &Row))
			g_Config.m_ClPaintLifetime = s_Infinite ? 60 : 0;
	}
	if(g_Config.m_ClPaintLifetime != 0)
	{
		CUIRect Row = NextRow(Card);
		Ui()->DoScrollbarOption(&g_Config.m_ClPaintLifetime, &g_Config.m_ClPaintLifetime, &Row, "Исчезает через", 5, 180, &CUi::ms_LinearScrollbarScale, 0u, " сек");
	}
	else
		DoText(Card, "Рисунки остаются до очистки.");
	{
		static CButtonContainer s_ClearButton;
		CUIRect Row = NextRow(Card);
		if(DoButton_Menu(&s_ClearButton, "Очистить всё", 0, &Row))
			Paint.Clear();
	}
	{
		static CButtonContainer s_UndoButton;
		CUIRect Row = NextRow(Card, true);
		if(DoButton_Menu(&s_UndoButton, "Отменить последний штрих", 0, &Row))
			Paint.Undo();
	}

	// ---- stamps ----
	Card = BeginCard(Right, "Карандаш и штампы", 14);
	DoText(Card, "Выбери штамп и нажми клавишу рисования в игре.");
	{
		static const char *s_apStamps[1 + HolidayShapes::NUM_STAMPS] = {"Карандаш", "Ёлка", "Снеговик", "Подарки", "Колобок", "Крюк", "Кот", "Собака", "Какашка", "Туалет", "Гриб", "Сердце", "Смайл", "Корона", "Цветок", "Утка", "Салют"};
		static CButtonContainer s_aStamps[1 + HolidayShapes::NUM_STAMPS];
		constexpr int COLUMNS = 4;
		constexpr float CELL = 52.0f;
		CUIRect Grid;
		Card.HSplitTop((HolidayShapes::NUM_STAMPS / COLUMNS + 1) * CELL, &Grid, &Card);
		const float Time = (float)std::fmod(Client()->LocalTime(), 10000.0);
		for(int i = 0; i <= HolidayShapes::NUM_STAMPS; i++)
		{
			CUIRect Cell(Grid.x + (i % COLUMNS) * Grid.w / COLUMNS, Grid.y + (i / COLUMNS) * CELL, Grid.w / COLUMNS, CELL);
			Cell.Margin(2.0f, &Cell);
			if(DoButton_Menu(&s_aStamps[i], "", g_Config.m_ClPaintStamp == i, &Cell))
				g_Config.m_ClPaintStamp = i;
			CUIRect Picture, Name;
			Cell.HSplitBottom(12.0f, &Picture, &Name);
			Ui()->DoLabel(&Name, s_apStamps[i], 9.0f, TEXTALIGN_MC);
			if(i == 0)
			{
				Ui()->DoLabel(&Picture, "~", 22.0f, TEXTALIGN_MC);
				continue;
			}
			CFxPainter Painter(Graphics(), GameClient()->m_Visuals.GlowTexture(), GameClient()->m_Visuals.StarTexture());
			HolidayShapes::Stamp(Painter, i - 1, vec2(Picture.x + Picture.w / 2.0f, Picture.y + Picture.h / 2.0f), Picture.h / 120.0f, 1.0f, Time, i);
			Painter.Finish();
		}
	}
	{
		CUIRect Row = NextRow(Card, true);
		Ui()->DoScrollbarOption(&g_Config.m_ClPaintStampSize, &g_Config.m_ClPaintStampSize, &Row, "Размер штампа", 30, 300, &CUi::ms_LinearScrollbarScale, 0u, "%");
	}
}

// ---------------------------------------------------------------- Перевод

void CMenus::RenderSettingsTranslate(CUIRect MainView)
{
	CARD_HELPERS
	CUIRect Left, Right;
	MainView.VSplitMid(&Left, &Right, 10.0f);

	static const char *s_apCodes[3] = {"ru", "en", "zh-CN"};
	static const char *s_apNames[3] = {"Русский", "English", "中文"};
	static CButtonContainer s_aButtons[2][3];

	// три кнопки с языками
	const auto DoLanguages = [&](CUIRect &Card, int Which, char *pLang, size_t LangSize) {
		CUIRect Row = NextRow(Card);
		const float Width = Row.w / 3.0f;
		for(int k = 0; k < 3; k++)
		{
			CUIRect Button(Row.x + k * Width + 2.0f, Row.y, Width - 4.0f, Row.h);
			if(DoButton_Menu(&s_aButtons[Which][k], s_apNames[k], str_comp(pLang, s_apCodes[k]) == 0, &Button))
				str_copy(pLang, s_apCodes[k], LangSize);
		}
	};

	CUIRect Card = BeginCard(Left, "Мои сообщения", 5);
	DoToggle(Card, g_Config.m_ClTranslateSend, "Переводить то, что я пишу");
	DoText(Card, "На какой язык:");
	DoLanguages(Card, 0, g_Config.m_ClTranslateSendLang, sizeof(g_Config.m_ClTranslateSendLang));
	DoText(Card, "В чат сразу уходит перевод, от вашего имени.");
	DoText(Card, "Команды (/...) не переводятся.", true);

	Card = BeginCard(Right, "Сообщения других игроков", 5);
	DoToggle(Card, g_Config.m_ClTranslate, "Переводить чужие сообщения");
	DoText(Card, "На какой язык:");
	DoLanguages(Card, 1, g_Config.m_ClTranslateLang, sizeof(g_Config.m_ClTranslateLang));
	DoToggle(Card, g_Config.m_ClTranslateOwn, "Переводить и мои сообщения");
	DoText(Card, "Перевод идёт строкой [Перевод] под сообщением.", true);

	Card = BeginCard(Left, "Gemini (самый точный перевод)", 5);
	DoToggle(Card, g_Config.m_ClTranslateGemini, "Переводить через Gemini");
	DoText(Card, "Нужен бесплатный ключ API (Google AI Studio).");
	{
		static CLineInput s_KeyInput(g_Config.m_ClTranslateGeminiKey, sizeof(g_Config.m_ClTranslateGeminiKey));
		s_KeyInput.SetEmptyText("Вставьте ключ API сюда");
		s_KeyInput.SetHidden(true);
		CUIRect Row = NextRow(Card);
		Ui()->DoEditBox(&s_KeyInput, &Row, 12.0f);
	}
	{
		static CButtonContainer s_KeyButton;
		CUIRect Row = NextRow(Card);
		if(DoButton_Menu(&s_KeyButton, "Получить ключ (откроется сайт)", 0, &Row))
			Client()->ViewLink("https://aistudio.google.com/apikey");
	}
	DoText(Card, g_Config.m_ClTranslateGeminiKey[0] ? "Ключ задан. Остальные сервисы - запасные." : "Без ключа работают запасные сервисы.", true);
}


// ---------------------------------------------------------------- Шрифт

namespace {

int FontScan(const char *pName, int IsDir, int StorageType, void *pUser)
{
	if(IsDir || pName[0] == '.')
		return 0;
	if(!str_endswith_nocase(pName, ".ttf") && !str_endswith_nocase(pName, ".otf") && !str_endswith_nocase(pName, ".ttc"))
		return 0;
	((std::vector<std::string> *)pUser)->emplace_back(pName);
	return 0;
}

} // namespace

void CMenus::RenderSettingsFonts(CUIRect MainView)
{
	if(m_ShowFontEditor)
	{
		RenderFontEditor(MainView);
		return;
	}
	CARD_HELPERS
	static std::vector<std::string> s_vUserFonts;
	static bool s_Loaded = false;
	static std::shared_ptr<IHttpRequest> s_pDownload;
	static char s_aDownloadName[128] = "";
	static char s_aStatus[160] = "";
	static CLineInputBuffered<256> s_UrlInput;

	const auto Refresh = [&]() {
		s_vUserFonts.clear();
		Storage()->ListDirectory(IStorage::TYPE_SAVE, "fonts", FontScan, &s_vUserFonts);
		std::sort(s_vUserFonts.begin(), s_vUserFonts.end());
	};
	if(!s_Loaded)
	{
		s_Loaded = true;
		Storage()->CreateFolder("fonts", IStorage::TYPE_SAVE);
		Refresh();
	}

	// finished download
	if(s_pDownload && s_pDownload->State() != EHttpState::RUNNING && s_pDownload->State() != EHttpState::QUEUED)
	{
		if(s_pDownload->State() == EHttpState::DONE)
		{
			str_format(s_aStatus, sizeof(s_aStatus), "Готово: %s", s_aDownloadName);
			Refresh();
		}
		else
			str_copy(s_aStatus, "Не удалось скачать шрифт (проверьте ссылку).");
		s_pDownload = nullptr;
	}

	const auto Select = [&](const char *pPath) {
		str_copy(g_Config.m_ClCustomFont, pPath, sizeof(g_Config.m_ClCustomFont));
		if(!TextRender()->SetCustomFont(pPath))
		{
			g_Config.m_ClCustomFont[0] = '\0';
			TextRender()->SetCustomFont("");
			str_copy(s_aStatus, "Этот файл не удалось открыть как шрифт.");
		}
	};

	CUIRect Left, Right;
	MainView.VSplitMid(&Left, &Right, 10.0f);

	// bundled fonts
	static const char *s_apBundledNames[4] = {"Стандартный (DejaVu)", "Russo One — спортивный", "Press Start 2P — пиксельный", "Pacifico — рукописный"};
	static const char *s_apBundledPaths[4] = {"", "fonts/RussoOne-Regular.ttf", "fonts/PressStart2P-Regular.ttf", "fonts/Pacifico-Regular.ttf"};
	static CButtonContainer s_aBundled[4];
	CUIRect Card = BeginCard(Left, "Шрифты клиента", 6);
	for(int i = 0; i < 4; i++)
	{
		CUIRect Row = NextRow(Card);
		if(DoButton_Menu(&s_aBundled[i], s_apBundledNames[i], str_comp(g_Config.m_ClCustomFont, s_apBundledPaths[i]) == 0, &Row))
			Select(s_apBundledPaths[i]);
	}
	DoText(Card, "Меняет шрифт во всём интерфейсе и чате.");
	DoText(Card, "Русский текст есть у всех, кроме Press Start 2P.", true);

	// create own font
	Card = BeginCard(Left, "Сделать свой шрифт", 5);
	DoText(Card, "Рисуйте буквы мышкой (А Б В, а б в, A B C,");
	DoText(Card, "цифры, знаки, китайские иероглифы), нажмите");
	DoText(Card, "«Готово» и получите настоящий файл шрифта.");
	static CButtonContainer s_MakerButton;
	CUIRect Row = NextRow(Card);
	if(DoButton_Menu(&s_MakerButton, "Открыть редактор шрифта", 0, &Row))
		m_ShowFontEditor = true;
	DoText(Card, "Неготовые буквы берутся из обычного шрифта.", true);

	// user fonts
	const int NumShown = std::min<int>((int)s_vUserFonts.size(), 5);
	Card = BeginCard(Right, "Мои шрифты", 6);
	static CButtonContainer s_aUser[5];
	if(s_vUserFonts.empty())
		DoText(Card, "Пока пусто. Скачайте шрифт ниже или");
	if(s_vUserFonts.empty())
		DoText(Card, "положите .ttf / .otf в папку шрифтов.");
	for(int i = 0; i < NumShown; i++)
	{
		char aPath[160];
		str_format(aPath, sizeof(aPath), "fonts/%s", s_vUserFonts[i].c_str());
		CUIRect UserRow = NextRow(Card);
		if(DoButton_Menu(&s_aUser[i], s_vUserFonts[i].c_str(), str_comp(g_Config.m_ClCustomFont, aPath) == 0, &UserRow))
			Select(aPath);
	}
	static CButtonContainer s_FolderButton, s_RefreshButton;
	CUIRect Buttons = NextRow(Card);
	CUIRect FolderRect, RefreshRect;
	Buttons.VSplitMid(&FolderRect, &RefreshRect, 6.0f);
	if(DoButton_Menu(&s_FolderButton, "Открыть папку", 0, &FolderRect))
	{
		char aFull[IO_MAX_PATH_LENGTH];
		Storage()->GetCompletePath(IStorage::TYPE_SAVE, "fonts", aFull, sizeof(aFull));
		Client()->ViewFile(aFull);
	}
	if(DoButton_Menu(&s_RefreshButton, "Обновить список", 0, &RefreshRect))
		Refresh();

	// download
	Card = BeginCard(Right, "Загрузить шрифт из интернета", 5);
	DoText(Card, "Ссылка на файл .ttf или .otf (например, с GitHub):");
	CUIRect Edit = NextRow(Card);
	Ui()->DoEditBox(&s_UrlInput, &Edit, 13.0f);
	static CButtonContainer s_DownloadButton;
	CUIRect DownRow = NextRow(Card);
	if(DoButton_Menu(&s_DownloadButton, s_pDownload ? "Скачивается..." : "Скачать", 0, &DownRow) && !s_pDownload)
	{
		const char *pUrl = s_UrlInput.GetString();
		char aName[128];
		const char *pSlash = str_rchr(pUrl, '/');
		str_copy(aName, pSlash ? pSlash + 1 : pUrl, sizeof(aName));
		for(char *pQ = aName; *pQ; pQ++)
			if(*pQ == '?' || *pQ == '#')
			{
				*pQ = '\0';
				break;
			}
		for(char *pC = aName; *pC; pC++)
			if(*pC == '/' || *pC == '\\' || *pC == ':' || *pC == '%')
				*pC = '_';
		if(!str_startswith(pUrl, "https://") && !str_startswith(pUrl, "http://"))
			str_copy(s_aStatus, "Ссылка должна начинаться с https://");
		else if(!str_endswith_nocase(aName, ".ttf") && !str_endswith_nocase(aName, ".otf"))
			str_copy(s_aStatus, "Ссылка должна вести прямо на файл .ttf или .otf");
		else
		{
			str_copy(s_aDownloadName, aName, sizeof(s_aDownloadName));
			char aDest[160];
			str_format(aDest, sizeof(aDest), "fonts/%s", aName);
			s_pDownload = HttpGetFile(pUrl, Storage(), aDest, IStorage::TYPE_SAVE);
			s_pDownload->MaxResponseSize(20 * 1024 * 1024);
			s_pDownload->LogProgress(HTTPLOG::NONE);
			Http()->Run(s_pDownload);
			str_copy(s_aStatus, "Скачиваю...");
		}
	}
	DoText(Card, s_aStatus[0] ? s_aStatus : "После загрузки шрифт появится в списке выше.", true);
	DoText(Card, "Шрифты лежат у вас в папке fonts.", true);
}


// ---------------------------------------------------------------- Эффекты

// the cards of the effects for the tab "Visuals", the tab decides where they are
void CMenus::RenderVisualsFx(EVisualsFxCard Which, CUIRect &Column)
{
	CARD_HELPERS

	CUIRect Card;
	if(Which == VISUALS_FX_HUD_EDITOR)
	{
		Card = BeginCard(Column, "Modular HUD", 2);
		static CButtonContainer s_HudButton;
		static bool s_HudOffline = false;
		CUIRect Row = NextRow(Card);
		if(DoButton_Menu(&s_HudButton, "Настроить HUD", 0, &Row))
		{
			s_HudOffline = !GameClient()->m_HudLayout.StartEditor();
			if(!s_HudOffline)
				SetActive(false);
		}
		DoText(Card, s_HudOffline && Client()->State() == IClient::STATE_OFFLINE ? "Откройте на сервере или в демке." : "Двигать, прозрачность, сброс.", true);
		return;
	}
	if(Which == VISUALS_FX_OWN_ALPHA)
	{
		Card = BeginCard(Column, "Прозрачность своего тии", 1);
		CUIRect Row = NextRow(Card, true);
		Ui()->DoScrollbarOption(&g_Config.m_ClOwnTeeAlpha, &g_Config.m_ClOwnTeeAlpha, &Row, "Видимость", 0, 100, &CUi::ms_LinearScrollbarScale, 0u, "%");
		return;
	}
	const auto DoColorRow = [&](CUIRect &Card, CButtonContainer &ResetId, unsigned int &Color, unsigned int DefaultColor) {
		CUIRect ColorRow = NextRow(Card), ColorLabel, ColorRest, ResetButton, ColorButton;
		ColorRow.VSplitRight(60.0f, &ColorRest, &ColorButton);
		ColorRest.VSplitRight(70.0f, &ColorLabel, &ResetButton);
		ResetButton.VSplitRight(66.0f, nullptr, &ResetButton);
		Ui()->DoLabel(&ColorLabel, "Цвет", 13.0f, TEXTALIGN_ML);
		if(DoButton_Menu(&ResetId, "Сброс", 0, &ResetButton))
			Color = DefaultColor;
		DoButton_ColorPicker(&ColorButton, &Color, false);
	};
	// a checkbox for every effect, pBits are the places of the effects in the mask
	const auto DoBits = [&](CUIRect &Card, int &Mask, const char *const *apNames, const int *pBits, int *pIds, int Num) {
		for(int i = 0; i < Num; i++)
		{
			CUIRect Button = NextRow(Card);
			if(DoButton_CheckBox(&pIds[i], apNames[i], (Mask >> pBits[i]) & 1, &Button))
				Mask ^= 1 << pBits[i];
		}
	};
	if(Which == VISUALS_FX_BACK)
	{
		static const char *const s_apNames[4] = {"Крылья света", "Комета за спиной", "Портал из света", "Ленты вокруг"};
		static const int s_aBits[4] = {0, 1, 2, 4};
		static int s_aIds[4];
		static CButtonContainer s_ModeButton, s_ColorReset;
		Card = BeginCard(Column, "Эффекты позади тии", 7);
		DoBits(Card, g_Config.m_ClFxBack, s_apNames, s_aBits, s_aIds, 4);
		static const char *const s_apModes[3] = {"Цвет скина", "Свой цвет", "Радуга"};
		char aText[64];
		str_format(aText, sizeof(aText), "Окраска: %s", s_apModes[std::clamp(g_Config.m_ClFxBackColorMode, 0, 2)]);
		CUIRect Row = NextRow(Card);
		if(DoButton_Menu(&s_ModeButton, aText, 0, &Row))
			g_Config.m_ClFxBackColorMode = (g_Config.m_ClFxBackColorMode + 1) % 3;
		DoColorRow(Card, s_ColorReset, g_Config.m_ClFxBackColor, 9240486u);
		Row = NextRow(Card, true);
		Ui()->DoScrollbarOption(&g_Config.m_ClFxBackSize, &g_Config.m_ClFxBackSize, &Row, "Размер", 50, 160, &CUi::ms_LinearScrollbarScale, 0u, "%");
		return;
	}
	if(Which == VISUALS_FX_XMAS)
	{
		static const char *const s_apNames[2] = {"Снег осыпается следом", "Салют в небе"};
		static const int s_aBits[2] = {3, 4};
		static int s_aIds[2];
		Card = BeginCard(Column, "Новогодние эффекты", 3);
		DoBits(Card, g_Config.m_ClFxXmas, s_apNames, s_aBits, s_aIds, 2);
		CUIRect Row = NextRow(Card, true);
		Ui()->DoScrollbarOption(&g_Config.m_ClFxXmasAmount, &g_Config.m_ClFxXmasAmount, &Row, "Много снега", 30, 200, &CUi::ms_LinearScrollbarScale, 0u, "%");
		return;
	}

	const float Now = (float)std::fmod(Client()->LocalTime(), 10000.0);

	// the card of the hammer combo: switch, power, color, style, preview
	const auto DoEffectCard = [&](CUIRect &Column, const char *pTitle, int &Enabled, int &Power, unsigned int &Color, unsigned int DefaultColor, int &Style, const char *const *apStyles) {
		Card = BeginCard(Column, pTitle, 10);
		DoToggle(Card, Enabled, "Включить");
		CUIRect Row = NextRow(Card);
		Ui()->DoScrollbarOption(&Power, &Power, &Row, "Мощность", 30, 200, &CUi::ms_LinearScrollbarScale, 0u, "%");
		static CButtonContainer s_ColorReset;
		DoColorRow(Card, s_ColorReset, Color, DefaultColor);
		for(int Line = 0; Line < 2; Line++)
		{
			CUIRect StyleRow = NextRow(Card), A, B;
			StyleRow.VSplitMid(&A, &B, 4.0f);
			static CButtonContainer s_aStyleButtons[2][2];
			for(int k = 0; k < 2; k++)
			{
				const int Index = Line * 2 + k;
				if(DoButton_Menu(&s_aStyleButtons[Line][k], apStyles[Index], Style == Index, k == 0 ? &A : &B))
					Style = Index;
			}
		}
		CUIRect Preview = NextRow(Card);
		CUIRect Last = Preview;
		for(int k = 0; k < 3; k++)
			Last = NextRow(Card, k == 2);
		Preview.h = Last.y + Last.h - Preview.y;
		Preview.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, 0.35f), IGraphics::CORNER_ALL, 8.0f);
		const ColorRGBA Col = color_cast<ColorRGBA>(ColorHSLA(Color));
		const float PowerF = Power / 100.0f;
		// a series of hits, then a pause, and the 100 combo animation at the end
		const float Cycle = std::fmod(Now, 8.0f);
		const float Step = 0.4f;
		const int Count = std::min(12, (int)(Cycle / Step) + 1);
		const float Since = Cycle - (Count - 1) * Step;
		const float Remaining = std::clamp(1.0f - Since, 0.0f, 1.0f);
		const float Milestone = (Cycle > 5.6f && Cycle < 6.9f) ? Cycle - 5.6f : -1.0f;
		if(Cycle < 5.0f + 0.4f || Milestone >= 0.0f)
			GameClient()->m_Fx.DrawCombo(vec2(Preview.x + Preview.w / 2.0f, Preview.y + Preview.h / 2.0f + 6.0f), Milestone >= 0.0f ? 100 : Count, Milestone >= 0.0f ? Milestone : Since, Milestone >= 0.0f ? 1.0f : Remaining, Milestone, Style, PowerF, Col);
	};
	static const char *s_apComboStyles[4] = {"Цифры", "Рамка", "Искры", "Неон"};
	if(Which == VISUALS_FX_LASER)
	{
		// the shots of the three weapons: every one has its own pattern and color
		static int s_Weapon = CFx::SHOT_LASER;
		static const char *const s_apWeapons[3] = {"Пистолет", "Шотган", "Лазер"};
		static const char *const s_apStyles[FxShapes::NUM_LASER_STYLES] = {"Свечение", "Искры", "Спираль", "Молния", "Снег"};
		static CButtonContainer s_aWeaponButtons[3], s_StyleButton, s_ModeButton, s_ColorReset, s_OutlineReset, s_InnerReset;
		int *apEnabled[3] = {&g_Config.m_ClFxGun, &g_Config.m_ClFxShotgun, &g_Config.m_ClFxLaser};
		int *apStyle[3] = {&g_Config.m_ClFxGunStyle, &g_Config.m_ClFxShotgunStyle, &g_Config.m_ClFxLaserStyle};
		int *apMode[3] = {&g_Config.m_ClFxGunColorMode, &g_Config.m_ClFxShotgunColorMode, &g_Config.m_ClFxLaserColorMode};
		int *apPower[3] = {&g_Config.m_ClFxGunPower, &g_Config.m_ClFxShotgunPower, &g_Config.m_ClFxLaserPower};
		unsigned int *apColor[3] = {&g_Config.m_ClFxGunColor, &g_Config.m_ClFxShotgunColor, &g_Config.m_ClFxLaserColor};
		static const unsigned int s_aDefaultColor[3] = {9240486u, 1900400u, 9240486u};

		const bool Beam = s_Weapon != CFx::SHOT_GUN;
		Card = BeginCard(Column, "Выстрелы оружия", Beam ? 13 : 10);
		{
			CUIRect Row = NextRow(Card);
			const float Width = Row.w / 3.0f;
			for(int i = 0; i < 3; i++)
			{
				CUIRect Button;
				Row.VSplitLeft(Width, &Button, &Row);
				Button.VMargin(1.0f, &Button);
				if(DoButton_Menu(&s_aWeaponButtons[i], s_apWeapons[i], s_Weapon == i, &Button))
					s_Weapon = i;
			}
		}
		const int W = s_Weapon;
		static int s_aEnabledIds[3];
		{
			CUIRect Button = NextRow(Card);
			if(DoButton_CheckBox(&s_aEnabledIds[W], "Узор на выстрелах", *apEnabled[W], &Button))
				*apEnabled[W] ^= 1;
		}
		char aText[64];
		str_format(aText, sizeof(aText), "Узор: %s", s_apStyles[std::clamp(*apStyle[W], 0, FxShapes::NUM_LASER_STYLES - 1)]);
		CUIRect Row = NextRow(Card);
		if(DoButton_Menu(&s_StyleButton, aText, 0, &Row))
			*apStyle[W] = (*apStyle[W] + 1) % FxShapes::NUM_LASER_STYLES;
		static const char *const s_apModes[3] = {"Цвет узора: как у оружия", "Цвет узора: свой", "Цвет узора: радуга"};
		Row = NextRow(Card);
		if(DoButton_Menu(&s_ModeButton, s_apModes[std::clamp(*apMode[W], 0, 2)], 0, &Row))
			*apMode[W] = (*apMode[W] + 1) % 3;
		DoColorRow(Card, s_ColorReset, *apColor[W], s_aDefaultColor[W]);
		Row = NextRow(Card);
		Ui()->DoScrollbarOption(apPower[W], apPower[W], &Row, "Мощность узора", 30, 200, &CUi::ms_LinearScrollbarScale, 0u, "%");

		// the beam itself, the colors are the same settings as in "Appearance" - "Laser"
		unsigned int *pOutline = W == CFx::SHOT_SHOTGUN ? &g_Config.m_ClLaserShotgunOutlineColor : &g_Config.m_ClLaserRifleOutlineColor;
		unsigned int *pInner = W == CFx::SHOT_SHOTGUN ? &g_Config.m_ClLaserShotgunInnerColor : &g_Config.m_ClLaserRifleInnerColor;
		int *pWidth = W == CFx::SHOT_SHOTGUN ? &g_Config.m_ClFxShotgunWidth : &g_Config.m_ClFxLaserWidth;
		if(Beam)
		{
			const auto DoBeamColor = [&](const char *pText, unsigned int &Color, unsigned int Default, CButtonContainer &ResetId) {
				CUIRect ColorRow = NextRow(Card), Label, ColorButton, Reset;
				ColorRow.VSplitRight(60.0f, &ColorRow, &ColorButton);
				ColorRow.VSplitRight(70.0f, &Label, &Reset);
				Reset.VSplitRight(66.0f, nullptr, &Reset);
				Ui()->DoLabel(&Label, pText, 13.0f, TEXTALIGN_ML);
				if(DoButton_Menu(&ResetId, "Сброс", 0, &Reset))
					Color = Default;
				DoButton_ColorPicker(&ColorButton, &Color, false);
			};
			DoBeamColor("Луч: края", *pOutline, W == CFx::SHOT_SHOTGUN ? 1866773u : 11176233u, s_OutlineReset);
			DoBeamColor("Луч: середина", *pInner, W == CFx::SHOT_SHOTGUN ? 1467241u : 11206591u, s_InnerReset);
			Row = NextRow(Card);
			Ui()->DoScrollbarOption(pWidth, pWidth, &Row, "Толщина луча", 40, 250, &CUi::ms_LinearScrollbarScale, 0u, "%");
		}

		CUIRect Preview = NextRow(Card);
		CUIRect Last = Preview;
		for(int k = 0; k < 3; k++)
			Last = NextRow(Card, k == 2);
		Preview.h = Last.y + Last.h - Preview.y;
		Preview.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, 0.55f), IGraphics::CORNER_ALL, 8.0f);
		const CFx::SShot Settings = CFx::Shot(W);
		const float y = Preview.y + Preview.h / 2.0f;
		const vec2 From(Preview.x + 18.0f, y), To(Preview.x + Preview.w - 18.0f, y);
		Ui()->ClipEnable(&Preview);
		if(Beam)
		{
			ColorRGBA Outer = color_cast<ColorRGBA>(ColorHSLA(*pOutline));
			ColorRGBA Inner = color_cast<ColorRGBA>(ColorHSLA(*pInner));
			const float Half = 3.0f * *pWidth / 100.0f;
			Graphics()->TextureClear();
			Graphics()->QuadsBegin();
			Graphics()->SetColor(Outer.r, Outer.g, Outer.b, 1.0f);
			const IGraphics::CFreeformItem OuterItem(From.x, From.y - Half, To.x, To.y - Half, From.x, From.y + Half, To.x, To.y + Half);
			Graphics()->QuadsDrawFreeform(&OuterItem, 1);
			Graphics()->SetColor(Inner.r, Inner.g, Inner.b, 1.0f);
			const IGraphics::CFreeformItem InnerItem(From.x, From.y - Half * 0.45f, To.x, To.y - Half * 0.45f, From.x, From.y + Half * 0.45f, To.x, To.y + Half * 0.45f);
			Graphics()->QuadsDrawFreeform(&InnerItem, 1);
			Graphics()->QuadsEnd();
			Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
			if(Settings.m_Enabled)
			{
				CFx::ShotColors(Settings, Now, Outer, Inner);
				GameClient()->m_Fx.DrawLaserFx(From, To, 1.0f, Now, Settings.m_Style, Settings.m_Power / 100.0f * 0.7f, Outer, Inner, 7);
			}
		}
		else
		{
			// a bullet which flies through the preview again and again
			const float Along = std::fmod(Now * 0.9f, 1.0f);
			const vec2 Bullet = mix(From, To, Along);
			if(Settings.m_Enabled)
				GameClient()->m_Fx.DrawBulletFx(vec2(std::max(From.x, Bullet.x - 90.0f), y), Bullet, W, 1.0f, 7);
			Graphics()->TextureSet(GameClient()->m_GameSkin.m_aSpriteWeaponProjectiles[WEAPON_GUN]);
			Graphics()->QuadsBegin();
			IGraphics::CQuadItem Item(Bullet.x, Bullet.y, 16.0f, 16.0f);
			Graphics()->QuadsDraw(&Item, 1);
			Graphics()->QuadsEnd();
		}
		Ui()->ClipDisable();
		return;
	}
	DoEffectCard(Column, "Комбо хаммера", g_Config.m_ClFxHammer, g_Config.m_ClFxHammerPower, g_Config.m_ClFxHammerColor, 1769369u, g_Config.m_ClFxHammerStyle, s_apComboStyles);
	Card = BeginCard(Column, "Как работает комбо", 4);
	DoText(Card, "Бейте игрока хаммером: под ним");
	DoText(Card, "появляется x1, x2, x3...");
	DoText(Card, "Секунда без удара сбрасывает комбо,");
	DoText(Card, "на 100 ударах будет анимация.", true);
}

// ---------------------------------------------------------------- Скачивание скинов

namespace
{

	struct SSkinSource
	{
		const char *m_pName;
		const char *m_pBase;
		const char *m_pFallback; // tried when a skin is not found at the base url
		const char *m_apListings[2]; // directory listings of the site which name all its skins
	};
	constexpr int NUM_SKIN_SOURCES = 2;
	const SSkinSource SKIN_SOURCES[NUM_SKIN_SOURCES] = {
		{"DDSkins", "https://skins.ddstats.tw/", "https://ddstats.tw/skins/original/", {"https://ddstats.tw/skins/original/", nullptr}},
		{"DDNet", "https://skins.ddnet.org/skin/", "https://skins.ddnet.org/skin/community/", {"https://skins.ddnet.org/skin/", "https://skins.ddnet.org/skin/community/"}}};

	enum class ESkinList
	{
		NONE,
		LOADING,
		SITE,
		BUILTIN,
	};

	struct SSkinBrowser
	{
		std::vector<std::string> m_vNames;
		std::vector<char> m_vHave;
		std::vector<std::shared_ptr<IHttpRequest>> m_vActive;
		std::vector<int> m_vActiveIndex;
		std::vector<char> m_vActiveFallback;
		std::vector<int> m_vQueue;
		size_t m_QueuePos = 0;
		int m_Done = 0;
		int m_Failed = 0;
		int m_Source = 0;

		// names of all skins of each source
		std::vector<std::string> m_avSiteNames[NUM_SKIN_SOURCES];
		std::shared_ptr<IHttpRequest> m_aapListings[NUM_SKIN_SOURCES][2];
		ESkinList m_aList[NUM_SKIN_SOURCES] = {ESkinList::NONE, ESkinList::NONE};
		// changes whenever m_vNames is replaced, all indices are invalid then
		int m_Generation = 0;
	};
	SSkinBrowser gs_SkinBrowser;

	// Previews are only kept by the browser, so looking at a skin does not add it to the skin list
	struct SSkinPreview
	{
		std::shared_ptr<IHttpRequest> m_pRequest;
		std::unique_ptr<CSkin> m_pSkin;
		bool m_Failed = false;
		bool m_Fallback = false;
		int m_LastFrame = 0;
	};

	constexpr int MAX_PREVIEW_REQUESTS = 16;
	constexpr int MAX_PREVIEW_DECODES_PER_FRAME = 4;
	constexpr size_t MAX_PREVIEWS = 600;

	void SkinPath(int Index, char *pBuf, size_t Size)
	{
		str_format(pBuf, Size, "skins/%s.png", gs_SkinBrowser.m_vNames[Index].c_str());
	}

	int HexValue(char c)
	{
		if(c >= '0' && c <= '9')
			return c - '0';
		if(c >= 'a' && c <= 'f')
			return c - 'a' + 10;
		if(c >= 'A' && c <= 'F')
			return c - 'A' + 10;
		return -1;
	}

	// adds the names of all png files linked by a directory listing
	void ParseSkinListing(const std::string &Html, std::vector<std::string> &vNames)
	{
		size_t Pos = 0;
		while((Pos = Html.find("href=\"", Pos)) != std::string::npos)
		{
			Pos += 6;
			const size_t End = Html.find('"', Pos);
			if(End == std::string::npos)
				break;
			size_t Start = Html.rfind('/', End);
			Start = Start == std::string::npos || Start < Pos ? Pos : Start + 1;
			const size_t Length = End - Start;
			const size_t Begin = Start;
			Pos = End;
			if(Length <= 4 || Html.compare(End - 4, 4, ".png") != 0)
				continue;
			std::string Name;
			for(size_t i = Begin; i < End - 4; i++)
			{
				if(Html[i] == '%' && i + 2 < End - 4 && HexValue(Html[i + 1]) >= 0 && HexValue(Html[i + 2]) >= 0)
				{
					Name += (char)(HexValue(Html[i + 1]) * 16 + HexValue(Html[i + 2]));
					i += 2;
				}
				else if(Html.compare(i, 5, "&amp;") == 0)
				{
					Name += '&';
					i += 4;
				}
				else
					Name += Html[i];
			}
			// names which the game cannot use as a skin name are left out
			if(CSkin::IsValidName(Name.c_str()) && str_utf8_check(Name.c_str()))
				vNames.push_back(std::move(Name));
		}
	}

	int CollectSkinFile(const char *pName, int IsDir, int StorageType, void *pUser)
	{
		if(!IsDir && str_endswith(pName, ".png"))
			static_cast<std::unordered_set<std::string> *>(pUser)->emplace(pName, str_length(pName) - 4);
		return 0;
	}

	// replaces the shown names, everything that refers to an index is dropped
	void SetSkinNames(IStorage *pStorage, std::vector<std::string> &&vNames)
	{
		SSkinBrowser &Browser = gs_SkinBrowser;
		for(auto &pRequest : Browser.m_vActive)
			pRequest->Abort();
		Browser.m_vActive.clear();
		Browser.m_vActiveIndex.clear();
		Browser.m_vActiveFallback.clear();
		Browser.m_vQueue.clear();
		Browser.m_QueuePos = 0;
		Browser.m_Done = Browser.m_Failed = 0;
		Browser.m_vNames = std::move(vNames);
		std::unordered_set<std::string> Files;
		pStorage->ListDirectory(IStorage::TYPE_ALL, "skins", CollectSkinFile, &Files);
		Browser.m_vHave.assign(Browser.m_vNames.size(), 0);
		for(size_t i = 0; i < Browser.m_vNames.size(); i++)
			Browser.m_vHave[i] = Files.count(Browser.m_vNames[i]) != 0;
		Browser.m_Generation++;
	}

	// the list which is shipped with the client, used until the site answers
	std::vector<std::string> BuiltinSkinNames(IStorage *pStorage)
	{
		std::vector<std::string> vNames;
		void *pData;
		unsigned Size;
		if(!pStorage->ReadFile("skin_names.txt", IStorage::TYPE_ALL, &pData, &Size))
			return vNames;
		const std::string All((const char *)pData, Size);
		free(pData);
		size_t Pos = 0;
		while(Pos < All.size())
		{
			size_t End = All.find('\n', Pos);
			if(End == std::string::npos)
				End = All.size();
			std::string Line = All.substr(Pos, End - Pos);
			while(!Line.empty() && (Line.back() == '\r' || Line.back() == ' '))
				Line.pop_back();
			if(!Line.empty() && CSkin::IsValidName(Line.c_str()))
				vNames.push_back(Line);
			Pos = End + 1;
		}
		return vNames;
	}

} // namespace

// asks the site of the current source for its skins and takes over the answer
void CMenus::UpdateSkinBrowserList()
{
	SSkinBrowser &Browser = gs_SkinBrowser;
	const int Source = Browser.m_Source;
	if(Browser.m_aList[Source] == ESkinList::NONE)
	{
		Browser.m_aList[Source] = ESkinList::LOADING;
		for(int i = 0; i < 2; i++)
		{
			const char *pUrl = SKIN_SOURCES[Source].m_apListings[i];
			if(pUrl == nullptr)
				continue;
			std::shared_ptr<IHttpRequest> pRequest = HttpGet(pUrl);
			pRequest->MaxResponseSize(16 * 1024 * 1024);
			pRequest->LogProgress(HTTPLOG::NONE);
			Browser.m_aapListings[Source][i] = pRequest;
			Http()->Run(pRequest);
		}
	}
	if(Browser.m_aList[Source] != ESkinList::LOADING)
		return;
	for(const auto &pRequest : Browser.m_aapListings[Source])
	{
		if(pRequest && (pRequest->State() == EHttpState::RUNNING || pRequest->State() == EHttpState::QUEUED))
			return;
	}
	std::vector<std::string> vNames;
	bool Complete = true;
	for(auto &pRequest : Browser.m_aapListings[Source])
	{
		if(!pRequest)
			continue;
		if(pRequest->State() == EHttpState::DONE)
		{
			unsigned char *pResult;
			size_t ResultSize;
			pRequest->Result(&pResult, &ResultSize);
			ParseSkinListing(std::string((const char *)pResult, ResultSize), vNames);
		}
		else
			Complete = false;
		pRequest = nullptr;
	}
	if(!Complete || vNames.empty())
	{
		Browser.m_aList[Source] = ESkinList::BUILTIN;
		return;
	}
	std::sort(vNames.begin(), vNames.end(), [](const std::string &a, const std::string &b) {
		const int Result = str_comp_nocase(a.c_str(), b.c_str());
		return Result != 0 ? Result < 0 : a < b;
	});
	vNames.erase(std::unique(vNames.begin(), vNames.end()), vNames.end());
	Browser.m_avSiteNames[Source] = std::move(vNames);
	Browser.m_aList[Source] = ESkinList::SITE;
	SetSkinNames(Storage(), std::vector<std::string>(Browser.m_avSiteNames[Source]));
}

void CMenus::UpdateSkinBrowserDownloads()
{
	SSkinBrowser &Browser = gs_SkinBrowser;
	const auto Start = [&](int Index, bool Fallback) {
		char aPath[128], aEscaped[128], aUrl[256];
		SkinPath(Index, aPath, sizeof(aPath));
		EscapeUrl(aEscaped, Browser.m_vNames[Index].c_str());
		const SSkinSource &Source = SKIN_SOURCES[Browser.m_Source];
		str_format(aUrl, sizeof(aUrl), "%s%s.png", Fallback ? Source.m_pFallback : Source.m_pBase, aEscaped);
		std::shared_ptr<IHttpRequest> pRequest = HttpGetFile(aUrl, Storage(), aPath, IStorage::TYPE_SAVE);
		pRequest->MaxResponseSize(2 * 1024 * 1024);
		pRequest->LogProgress(HTTPLOG::NONE);
		Http()->Run(pRequest);
		Browser.m_vActive.push_back(pRequest);
		Browser.m_vActiveIndex.push_back(Index);
		Browser.m_vActiveFallback.push_back(Fallback);
	};
	for(size_t i = 0; i < Browser.m_vActive.size();)
	{
		const EHttpState State = Browser.m_vActive[i]->State();
		if(State == EHttpState::RUNNING || State == EHttpState::QUEUED)
		{
			i++;
			continue;
		}
		const int Index = Browser.m_vActiveIndex[i];
		const bool WasFallback = Browser.m_vActiveFallback[i];
		Browser.m_vActive.erase(Browser.m_vActive.begin() + i);
		Browser.m_vActiveIndex.erase(Browser.m_vActiveIndex.begin() + i);
		Browser.m_vActiveFallback.erase(Browser.m_vActiveFallback.begin() + i);
		if(State == EHttpState::DONE)
		{
			Browser.m_Done++;
			Browser.m_vHave[Index] = 1;
			GameClient()->m_Skins.AddDownloadedSkin(Browser.m_vNames[Index].c_str());
		}
		else if(!WasFallback && SKIN_SOURCES[Browser.m_Source].m_pFallback != nullptr)
		{
			Start(Index, true);
		}
		else
		{
			Browser.m_Failed++;
			char aPath[128];
			SkinPath(Index, aPath, sizeof(aPath));
			Storage()->RemoveFile(aPath, IStorage::TYPE_SAVE);
		}
	}
	while(Browser.m_vActive.size() < 6 && Browser.m_QueuePos < Browser.m_vQueue.size())
		Start(Browser.m_vQueue[Browser.m_QueuePos++], false);
}

void CMenus::RenderSkinBrowser(CUIRect MainView)
{
	std::vector<std::string> &s_vNames = gs_SkinBrowser.m_vNames;
	std::vector<char> &s_vHave = gs_SkinBrowser.m_vHave;
	std::vector<std::shared_ptr<IHttpRequest>> &s_vActive = gs_SkinBrowser.m_vActive;
	std::vector<int> &s_vActiveIndex = gs_SkinBrowser.m_vActiveIndex;
	std::vector<int> &s_vQueue = gs_SkinBrowser.m_vQueue;
	size_t &s_QueuePos = gs_SkinBrowser.m_QueuePos;
	int &s_Done = gs_SkinBrowser.m_Done;
	int &s_Failed = gs_SkinBrowser.m_Failed;
	int &s_Source = gs_SkinBrowser.m_Source;
	static std::vector<int> s_vShown;
	static std::string s_LastFilter = "\x01";
	static CLineInputBuffered<32> s_Filter;
	static bool s_Loaded = false;
	static std::string s_HoveredName;
	static std::unordered_map<int, SSkinPreview> s_Previews;
	static int s_Frame = 0;
	s_Frame++;

	const auto ClearPreview = [&](SSkinPreview &Preview) {
		if(Preview.m_pRequest)
			Preview.m_pRequest->Abort();
		if(Preview.m_pSkin)
			GameClient()->m_Skins.UnloadPreviewSkin(*Preview.m_pSkin);
	};

	if(!s_Loaded)
	{
		s_Loaded = true;
		Storage()->CreateFolder("skins", IStorage::TYPE_SAVE);
		SetSkinNames(Storage(), BuiltinSkinNames(Storage()));
	}
	UpdateSkinBrowserList();

	static int s_Generation = 0;
	if(s_Generation != gs_SkinBrowser.m_Generation)
	{
		s_Generation = gs_SkinBrowser.m_Generation;
		for(auto &[_, Preview] : s_Previews)
			ClearPreview(Preview);
		s_Previews.clear();
		s_LastFilter = "\x01";
	}

	int NumPreviewRequests = 0;
	for(const auto &[_, Preview] : s_Previews)
		NumPreviewRequests += Preview.m_pRequest != nullptr;
	int NumDecodes = 0;

	// one tab for each source
	CUIRect Row, Button;
	MainView.HSplitTop(24.0f, &Row, &MainView);
	static CButtonContainer s_aSourceButtons[NUM_SKIN_SOURCES];
	const float ButtonWidth = Row.w / NUM_SKIN_SOURCES;
	for(int i = 0; i < NUM_SKIN_SOURCES; i++)
	{
		Row.VSplitLeft(ButtonWidth, &Button, &Row);
		const int Corners = i == 0 ? IGraphics::CORNER_L : IGraphics::CORNER_R;
		if(DoButton_MenuTab(&s_aSourceButtons[i], SKIN_SOURCES[i].m_pName, s_Source == i, &Button, Corners, nullptr, nullptr, nullptr, nullptr, 4.0f))
		{
			// clicking the open tab asks a site which did not answer once more
			if(gs_SkinBrowser.m_aList[i] == ESkinList::BUILTIN)
				gs_SkinBrowser.m_aList[i] = ESkinList::NONE;
			if(s_Source != i)
			{
				s_Source = i;
				SetSkinNames(Storage(), gs_SkinBrowser.m_aList[i] == ESkinList::SITE ? std::vector<std::string>(gs_SkinBrowser.m_avSiteNames[i]) : BuiltinSkinNames(Storage()));
			}
		}
	}
	MainView.HSplitTop(6.0f, nullptr, &MainView);

	if(s_Generation != gs_SkinBrowser.m_Generation)
		return;

	// search and status
	CUIRect Search, Edit, Status;
	MainView.HSplitTop(22.0f, &Search, &MainView);
	Search.VSplitLeft(260.0f, &Edit, &Status);
	Ui()->DoEditBox(&s_Filter, &Edit, 13.0f);
	const ESkinList List = gs_SkinBrowser.m_aList[s_Source];
	const char *pList = List == ESkinList::SITE ? "список с сайта" : List == ESkinList::BUILTIN ? "сайт не ответил, встроенный список" : "загружаю список...";
	char aStatus[256];
	str_format(aStatus, sizeof(aStatus), "  %s: %d, скачано %d, ошибок %d, в очереди %d   %s", pList, (int)s_vNames.size(), s_Done, s_Failed, (int)(s_vQueue.size() - s_QueuePos + s_vActive.size()), s_HoveredName.c_str());
	Ui()->DoLabel(&Status, aStatus, 12.0f, TEXTALIGN_ML);
	MainView.HSplitTop(6.0f, nullptr, &MainView);

	if(s_LastFilter != s_Filter.GetString())
	{
		s_LastFilter = s_Filter.GetString();
		s_vShown.clear();
		for(size_t i = 0; i < s_vNames.size(); i++)
		{
			if(s_LastFilter.empty() || str_find_nocase(s_vNames[i].c_str(), s_LastFilter.c_str()))
				s_vShown.push_back((int)i);
		}
	}

	// bottom: buttons and the hint for ddstats
	CUIRect Bottom;
	MainView.HSplitBottom(28.0f, &MainView, &Bottom);
	CUIRect ActionRow;
	Bottom.HSplitBottom(22.0f, &Bottom, &ActionRow);
	CUIRect AllButton, StopButton, ApplyButton;
	ActionRow.VSplitLeft(250.0f, &AllButton, &ActionRow);
	ActionRow.VSplitLeft(6.0f, nullptr, &ActionRow);
	ActionRow.VSplitLeft(130.0f, &StopButton, &ActionRow);
	ActionRow.VSplitLeft(6.0f, nullptr, &ApplyButton);
	char aAll[96];
	str_format(aAll, sizeof(aAll), "Скачать все показанные (%d)", (int)s_vShown.size());
	static CButtonContainer s_AllButton, s_StopButton, s_ApplyButton;
	if(DoButton_Menu(&s_AllButton, aAll, 0, &AllButton) && s_QueuePos >= s_vQueue.size())
	{
		s_vQueue.clear();
		s_QueuePos = 0;
		s_Done = s_Failed = 0;
		for(const int Index : s_vShown)
			if(!s_vHave[Index])
				s_vQueue.push_back(Index);
	}
	if(DoButton_Menu(&s_StopButton, "Остановить", 0, &StopButton))
		s_QueuePos = s_vQueue.size();
	if(DoButton_Menu(&s_ApplyButton, "Включить скины сообщества в игре", g_Config.m_ClDownloadCommunitySkins, &ApplyButton))
	{
		g_Config.m_ClDownloadCommunitySkins = 1;
		// the game already downloads the official DDNet skins itself, only the other source has to be set
		const SSkinSource &Source = SKIN_SOURCES[s_Source];
		str_copy(g_Config.m_ClSkinCommunityDownloadUrl, Source.m_pFallback != nullptr ? Source.m_pFallback : Source.m_pBase, sizeof(g_Config.m_ClSkinCommunityDownloadUrl));
	}
	// grid of tees: the skin is shown as it looks in the game, the name only appears while hovering
	static CScrollRegion s_Scroll;
	static std::vector<char> s_vQueued;
	if(s_vQueued.size() != s_vNames.size())
		s_vQueued.assign(s_vNames.size(), 0);
	for(size_t i = 0; i < s_vActiveIndex.size(); i++)
		s_vQueued[s_vActiveIndex[i]] = 1;
	CScrollRegionParams ScrollParams;
	ScrollParams.m_ScrollUnit = 60.0f;
	CUIRect Content = MainView;
	s_Scroll.Begin(&Content, &ScrollParams);
	const float Cell = 50.0f, Gap = 4.0f;
	const int Columns = std::max(1, (int)((Content.w - 10.0f) / (Cell + Gap)));
	int RowIndex = 0;
	const void *pHovered = nullptr;
	int HoveredIndex = -1;
	for(size_t Start = 0; Start < s_vShown.size(); Start += Columns, RowIndex++)
	{
		CUIRect RowRect;
		Content.HSplitTop(Cell + Gap, &RowRect, &Content);
		if(!s_Scroll.AddRect(RowRect))
			continue;
		for(int c = 0; c < Columns && Start + c < s_vShown.size(); c++)
		{
			const int Index = s_vShown[Start + c];
			CUIRect CellRect = {RowRect.x + c * (Cell + Gap), RowRect.y, Cell, Cell};
			const void *pId = &s_vNames[Index];
			const int Clicked = Ui()->DoButtonLogic(pId, 0, &CellRect, BUTTONFLAG_LEFT);
			const bool Hot = Ui()->HotItem() == pId;
			if(Hot)
			{
				pHovered = pId;
				HoveredIndex = Index;
			}
			ColorRGBA Back(0.0f, 0.0f, 0.0f, 0.3f);
			if(s_vHave[Index])
				Back = ColorRGBA(0.2f, 0.7f, 0.3f, 0.45f);
			else if(s_vQueued[Index])
				Back = ColorRGBA(0.9f, 0.7f, 0.2f, 0.45f);
			if(Hot)
				Back.a += 0.25f;
			CellRect.Draw(Back, IGraphics::CORNER_ALL, 6.0f);
			SSkinPreview &Preview = s_Previews[Index];
			Preview.m_LastFrame = s_Frame;
			if(!Preview.m_pSkin && !Preview.m_Failed && NumDecodes < MAX_PREVIEW_DECODES_PER_FRAME)
			{
				const char *pName = s_vNames[Index].c_str();
				void *pFileData = nullptr;
				unsigned FileSize = 0;
				char aPath[128];
				SkinPath(Index, aPath, sizeof(aPath));
				if(!Preview.m_pRequest && s_vHave[Index] && Storage()->ReadFile(aPath, IStorage::TYPE_ALL, &pFileData, &FileSize))
				{
					NumDecodes++;
					Preview.m_pSkin = GameClient()->m_Skins.LoadPreviewSkin(pName, static_cast<const uint8_t *>(pFileData), FileSize);
					Preview.m_Failed = !Preview.m_pSkin;
					free(pFileData);
				}
				else if(!Preview.m_pRequest && NumPreviewRequests < MAX_PREVIEW_REQUESTS)
				{
					char aEscaped[128], aUrl[256];
					EscapeUrl(aEscaped, pName);
					str_format(aUrl, sizeof(aUrl), "%s%s.png", Preview.m_Fallback ? SKIN_SOURCES[s_Source].m_pFallback : SKIN_SOURCES[s_Source].m_pBase, aEscaped);
					std::shared_ptr<IHttpRequest> pRequest = HttpGet(aUrl);
					pRequest->MaxResponseSize(2 * 1024 * 1024);
					pRequest->LogProgress(HTTPLOG::NONE);
					Preview.m_pRequest = pRequest;
					Http()->Run(pRequest);
					NumPreviewRequests++;
				}
				else if(Preview.m_pRequest && Preview.m_pRequest->State() != EHttpState::RUNNING && Preview.m_pRequest->State() != EHttpState::QUEUED)
				{
					if(Preview.m_pRequest->State() == EHttpState::DONE)
					{
						NumDecodes++;
						unsigned char *pResult;
						size_t ResultSize;
						Preview.m_pRequest->Result(&pResult, &ResultSize);
						Preview.m_pSkin = GameClient()->m_Skins.LoadPreviewSkin(pName, pResult, ResultSize);
					}
					if(!Preview.m_pSkin && !Preview.m_Fallback && SKIN_SOURCES[s_Source].m_pFallback != nullptr)
						Preview.m_Fallback = true; // requested again on the next frame
					else
						Preview.m_Failed = !Preview.m_pSkin;
					Preview.m_pRequest = nullptr;
					NumPreviewRequests--;
				}
			}
			const CSkin *pSkin = Preview.m_pSkin.get();
			if(pSkin != nullptr)
			{
				CTeeRenderInfo Info;
				Info.Apply(pSkin);
				Info.m_Size = 38.0f;
				RenderTools()->RenderIdleTeeAtCenter(&Info, vec2(CellRect.x + CellRect.w / 2.0f, CellRect.y + CellRect.h / 2.0f));
			}
			else
				Ui()->DoLabel(&CellRect, Preview.m_Failed ? "×" : "...", 12.0f, TEXTALIGN_MC);
			if(Clicked && !s_vHave[Index] && !s_vQueued[Index])
			{
				if(s_QueuePos >= s_vQueue.size())
				{
					s_vQueue.clear();
					s_QueuePos = 0;
				}
				s_vQueue.push_back(Index);
				s_vQueued[Index] = 1;
			}
		}
	}
	s_Scroll.End();
	// requests of skins which were scrolled away must not block the visible ones
	for(auto It = s_Previews.begin(); It != s_Previews.end();)
	{
		if(It->second.m_LastFrame != s_Frame && (It->second.m_pRequest || s_Previews.size() > MAX_PREVIEWS))
		{
			ClearPreview(It->second);
			It = s_Previews.erase(It);
		}
		else
			++It;
	}
	(void)pHovered;
	s_HoveredName = HoveredIndex >= 0 ? s_vNames[HoveredIndex] : std::string();
}
