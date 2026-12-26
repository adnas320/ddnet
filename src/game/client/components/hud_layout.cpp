#include "hud_layout.h"

#include <base/str.h>

#include <engine/client.h>
#include <engine/shared/config.h>
#include <engine/textrender.h>

#include <game/client/gameclient.h>
#include <game/client/ui.h>
#include <game/client/ui_rect.h>

#include <algorithm>
#include <cstdio>

namespace
{

	const char *const ELEMENT_NAMES[CHudLayout::NUM_ELEMENTS] = {
		"Здоровье и патроны", "Способности", "Таймер", "Счёт", "Рекорд", "Время на карте", "FPS и пинг",
		"Часы", "Скорость и позиция", "Наблюдатели", "Панель наблюдения", "Дамми", "Разминка", "Голосование",
		"Лента убийств", "Чат", "Объявления", "Клавиатура и мышь", "Радар", "Замороженные"};

	enum EButton
	{
		BUTTON_RESET_SELECTED = 0,
		BUTTON_UNDO,
		BUTTON_RESET_ALL,
		BUTTON_DONE,
		NUM_BUTTONS,
	};
	const char *const BUTTON_NAMES[NUM_BUTTONS] = {"Сбросить выбранный", "Вернуть как было", "Сбросить всё", "Готово"};

	CUIRect ButtonRect(int Button, float Width)
	{
		const float ButtonWidth = 76.0f, Gap = 4.0f;
		const float Left = Width / 2.0f - ((int)NUM_BUTTONS * ButtonWidth + ((int)NUM_BUTTONS - 1) * Gap) / 2.0f;
		return {Left + (float)Button * (ButtonWidth + Gap), 132.0f, ButtonWidth, 14.0f};
	}

} // namespace

// where the game draws an element by default, the screen being 300 units high and Width wide
CUIRect CHudLayout::DefaultRect(int Element, float Width)
{
	switch(Element)
	{
	case CHudLayout::HEALTH: return {5.0f, 5.0f, 122.0f, 23.0f};
	case CHudLayout::PLAYER_STATE: return {5.0f, 29.0f, 122.0f, 40.0f};
	case CHudLayout::TIMER: return {Width / 2.0f - 25.0f, 1.0f, 50.0f, 13.0f};
	case CHudLayout::SCORE: return {Width - 80.0f, 227.0f, 80.0f, 60.0f};
	case CHudLayout::RECORD: return {5.0f, 74.0f, 80.0f, 15.0f};
	case CHudLayout::RACE_TIME: return {Width / 2.0f - 45.0f, 19.0f, 90.0f, 27.0f};
	case CHudLayout::FPS: return {Width - 52.0f, 3.0f, 50.0f, 30.0f};
	case CHudLayout::LOCAL_TIME: return {Width / 7.0f * 3.0f - 27.0f, 1.0f, 28.0f, 11.0f};
	case CHudLayout::MOVEMENT: return {Width - 62.0f, 170.0f, 62.0f, 54.0f};
	case CHudLayout::SPECTATOR_COUNT: return {Width - 40.0f, 118.0f, 40.0f, 15.0f};
	case CHudLayout::SPECTATOR_INFO: return {Width - 180.0f, 285.0f, 180.0f, 15.0f};
	case CHudLayout::DUMMY_ACTIONS: return {Width - 18.0f, 137.0f, 18.0f, 30.0f};
	case CHudLayout::WARMUP: return {Width / 2.0f - 60.0f, 48.0f, 120.0f, 45.0f};
	case CHudLayout::VOTE: return {0.0f, 92.0f, 120.0f, 40.0f};
	case CHudLayout::KILLFEED: return {Width - 120.0f, 36.0f, 118.0f, 60.0f};
	case CHudLayout::CHAT: return {5.0f, 190.0f, 200.0f, 105.0f};
	case CHudLayout::KEYS: return {Width / 2.0f - 55.0f, 248.0f, 109.0f, 46.0f};
	case CHudLayout::RADAR:
	{
		const float Size = 54.0f * g_Config.m_ClHudRadarSize / 100.0f;
		return {5.0f, 134.0f, Size, Size};
	}
	case CHudLayout::FROZEN: return {Width / 2.0f - 90.0f, 58.0f, 180.0f, 24.0f};
	default: return {Width / 2.0f - 90.0f, 38.0f, 180.0f, 17.0f};
	}
}

CHudLayout::CScope::CScope(CHudLayout &Layout, EElement Element) :
	m_pGraphics(Layout.Graphics()),
	m_ScreenRect(Layout.Graphics()->GetScreen())
{
	// the mapping of an element can have another size than the 300 units high one
	const float Scale = (m_ScreenRect.m_BottomRight.y - m_ScreenRect.m_TopLeft.y) / 300.0f;
	m_pGraphics->MapScreen(m_ScreenRect.Move(Layout.Offset(Element) * -Scale));
	m_pGraphics->SetAlphaMultiplier(Layout.Alpha(Element));
}

CHudLayout::CScope::~CScope()
{
	m_pGraphics->SetAlphaMultiplier(1.0f);
	m_pGraphics->MapScreen(m_ScreenRect);
}

void CHudLayout::OnConsoleInit()
{
	Console()->Register("hud_editor", "", CFGFLAG_CLIENT, ConHudEditor, this, "Move the parts of the HUD and change their transparency");
}

void CHudLayout::ConHudEditor(IConsole::IResult *pResult, void *pUserData)
{
	static_cast<CHudLayout *>(pUserData)->StartEditor();
}

void CHudLayout::OnReset()
{
	m_Editing = false;
	m_Dragged = -1;
	m_Selected = -1;
}

void CHudLayout::Close()
{
	m_Editing = false;
	m_Dragged = -1;
	m_Selected = -1;
	Save();
}

bool CHudLayout::IsUsed(int Element) const
{
	const CNetObj_GameInfo *pGameInfo = GameClient()->m_Snap.m_pGameInfoObj;
	const bool Hud = g_Config.m_ClShowhud != 0;
	switch(Element)
	{
	case HEALTH: return Hud && g_Config.m_ClShowhudHealthAmmo;
	case PLAYER_STATE: return Hud && g_Config.m_ClShowhudDDRace && GameClient()->m_GameInfo.m_HudDDRace;
	case TIMER: return Hud && g_Config.m_ClShowhudTimer;
	case SCORE: return Hud && g_Config.m_ClShowhudScore;
	case RECORD: return Hud && g_Config.m_ClShowRecord;
	case RACE_TIME: return Hud && g_Config.m_ClShowhudDDRace;
	case FPS: return Hud && (g_Config.m_ClShowfps || g_Config.m_ClShowpred);
	case LOCAL_TIME: return Hud && g_Config.m_ClShowLocalTimeAlways;
	case MOVEMENT: return Hud && (g_Config.m_ClShowhudPlayerPosition || g_Config.m_ClShowhudPlayerSpeed || g_Config.m_ClShowhudPlayerAngle);
	case SPECTATOR_COUNT: return Hud && g_Config.m_ClShowhudSpectatorCount;
	case SPECTATOR_INFO: return Hud && g_Config.m_ClShowhudSpectator;
	case DUMMY_ACTIONS: return Hud && g_Config.m_ClShowhudDummyActions && Client()->DummyConnected();
	case WARMUP: return Hud && pGameInfo && pGameInfo->m_WarmupTimer > 0 && (pGameInfo->m_GameStateFlags & GAMESTATEFLAG_RACETIME) == 0;
	case VOTE: return Hud;
	case KILLFEED: return g_Config.m_ClShowKillMessages || g_Config.m_ClShowFinishMessages;
	case CHAT: return g_Config.m_ClShowChat != 0;
	case BROADCAST: return g_Config.m_ClShowBroadcasts != 0;
	case KEYS: return Hud && g_Config.m_ClHudKeys;
	case RADAR: return Hud && g_Config.m_ClHudRadar;
	case FROZEN: return Hud && g_Config.m_ClHudFrozen;
	default: return false;
	}
}

bool CHudLayout::Online() const
{
	return Client()->State() == IClient::STATE_ONLINE || Client()->State() == IClient::STATE_DEMOPLAYBACK;
}

bool CHudLayout::StartEditor()
{
	if(!Online())
		return false;
	m_Editing = true;
	m_Dragged = -1;
	m_Selected = -1;
	Load();
	std::copy(std::begin(m_aElements), std::end(m_aElements), std::begin(m_aBackup));
	m_Cursor = vec2(150.0f * Graphics()->ScreenAspect(), 150.0f);
	return true;
}

// format of cl_hud_layout: "element:x:y:alpha" for every changed element, separated by spaces
void CHudLayout::Load()
{
	if(str_comp(m_aLoaded, g_Config.m_ClHudLayout) == 0)
		return;
	str_copy(m_aLoaded, g_Config.m_ClHudLayout);
	std::fill(std::begin(m_aElements), std::end(m_aElements), SElement());
	const char *pRest = m_aLoaded;
	char aToken[64];
	while((pRest = str_next_token(pRest, " ", aToken, sizeof(aToken))))
	{
		int Element, X, Y, Alpha;
		if(sscanf(aToken, "%d:%d:%d:%d", &Element, &X, &Y, &Alpha) != 4 || Element < 0 || Element >= NUM_ELEMENTS)
			continue;
		m_aElements[Element].m_Offset = vec2(std::clamp(X, -2000, 2000), std::clamp(Y, -300, 300));
		m_aElements[Element].m_Alpha = std::clamp(Alpha, 0, 100);
	}
}

void CHudLayout::Save()
{
	char aLayout[sizeof(g_Config.m_ClHudLayout)] = "";
	for(int i = 0; i < NUM_ELEMENTS; i++)
	{
		const SElement &Element = m_aElements[i];
		const int X = round_to_int(Element.m_Offset.x), Y = round_to_int(Element.m_Offset.y);
		if(X == 0 && Y == 0 && Element.m_Alpha == 100)
			continue;
		char aEntry[64];
		str_format(aEntry, sizeof(aEntry), "%d:%d:%d:%d ", i, X, Y, Element.m_Alpha);
		str_append(aLayout, aEntry);
	}
	str_copy(g_Config.m_ClHudLayout, aLayout);
	str_copy(m_aLoaded, aLayout);
}

vec2 CHudLayout::Offset(EElement Element)
{
	Load();
	return m_aElements[Element].m_Offset;
}

float CHudLayout::Alpha(EElement Element)
{
	Load();
	return m_aElements[Element].m_Alpha / 100.0f;
}

// the smallest box under the point, so small elements inside of big ones can be picked
int CHudLayout::ElementAt(vec2 Point)
{
	const float Width = 300.0f * Graphics()->ScreenAspect();
	int Best = -1;
	float BestArea = 0.0f;
	for(int i = 0; i < NUM_ELEMENTS; i++)
	{
		if(!IsUsed(i))
			continue;
		CUIRect Rect = DefaultRect(i, Width);
		Rect.x += m_aElements[i].m_Offset.x;
		Rect.y += m_aElements[i].m_Offset.y;
		const float Area = Rect.w * Rect.h;
		if(Rect.Inside(Point) && (Best < 0 || Area < BestArea))
		{
			Best = i;
			BestArea = Area;
		}
	}
	return Best;
}

bool CHudLayout::OnCursorMove(float x, float y, IInput::ECursorType CursorType)
{
	if(!m_Editing)
		return false;

	Ui()->ConvertMouseMove(&x, &y, CursorType);
	const float Scale = 300.0f / Graphics()->WindowHeight();
	const float Width = 300.0f * Graphics()->ScreenAspect();
	const vec2 Old = m_Cursor;
	m_Cursor.x = std::clamp(m_Cursor.x + x * Scale, 0.0f, Width);
	m_Cursor.y = std::clamp(m_Cursor.y + y * Scale, 0.0f, 300.0f);
	if(m_Dragged >= 0)
	{
		// the element stays on the screen
		const CUIRect Rect = DefaultRect(m_Dragged, Width);
		vec2 &Moved = m_aElements[m_Dragged].m_Offset;
		Moved += m_Cursor - Old;
		Moved.x = std::clamp(Moved.x, -Rect.x, std::max(-Rect.x, Width - Rect.w - Rect.x));
		Moved.y = std::clamp(Moved.y, -Rect.y, std::max(-Rect.y, 300.0f - Rect.h - Rect.y));
	}
	return true;
}

bool CHudLayout::OnInput(const IInput::CEvent &Event)
{
	if(!m_Editing)
		return false;
	// releases go on to the game, otherwise keys held while opening the editor would stick
	if((Event.m_Flags & IInput::FLAG_PRESS) == 0)
	{
		if(Event.m_Key == KEY_MOUSE_1 && m_Dragged >= 0)
		{
			m_Dragged = -1;
			Save();
		}
		return false;
	}

	Load();
	const float Width = 300.0f * Graphics()->ScreenAspect();
	// the buttons lie above the elements
	if(Event.m_Key == KEY_MOUSE_1 && m_Dragged < 0)
	{
		for(int Button = 0; Button < NUM_BUTTONS; Button++)
		{
			if(!ButtonRect(Button, Width).Inside(m_Cursor))
				continue;
			if(Button == BUTTON_RESET_SELECTED && m_Selected >= 0)
				m_aElements[m_Selected] = SElement();
			else if(Button == BUTTON_UNDO)
				std::copy(std::begin(m_aBackup), std::end(m_aBackup), std::begin(m_aElements));
			else if(Button == BUTTON_RESET_ALL)
				std::fill(std::begin(m_aElements), std::end(m_aElements), SElement());
			else if(Button == BUTTON_DONE)
			{
				Close();
				return true;
			}
			Save();
			return true;
		}
	}

	const int Hovered = m_Dragged >= 0 ? m_Dragged : ElementAt(m_Cursor);
	if(Event.m_Key == KEY_ESCAPE)
		Close();
	else if(Event.m_Key == KEY_BACKSPACE || Event.m_Key == KEY_DELETE)
	{
		std::fill(std::begin(m_aElements), std::end(m_aElements), SElement());
		m_Dragged = -1;
		Save();
	}
	else if(Hovered >= 0)
	{
		SElement &Element = m_aElements[Hovered];
		m_Selected = Hovered;
		if(Event.m_Key == KEY_MOUSE_1)
			m_Dragged = Hovered;
		else if(Event.m_Key == KEY_MOUSE_2)
		{
			Element = SElement();
			m_Dragged = -1;
			Save();
		}
		else if(Event.m_Key == KEY_MOUSE_WHEEL_UP || Event.m_Key == KEY_MOUSE_WHEEL_DOWN)
		{
			Element.m_Alpha = std::clamp(Element.m_Alpha + (Event.m_Key == KEY_MOUSE_WHEEL_UP ? 10 : -10), 0, 100);
			Save();
		}
	}
	return true;
}

void CHudLayout::OnRender()
{
	if(!m_Editing || !Online())
		return;
	Load();

	const float Width = 300.0f * Graphics()->ScreenAspect();
	Graphics()->MapScreenToSize(Width, 300.0f);
	const int Hovered = m_Dragged >= 0 ? m_Dragged : ElementAt(m_Cursor);
	for(int i = 0; i < NUM_ELEMENTS; i++)
	{
		if(!IsUsed(i))
			continue;
		const SElement &Element = m_aElements[i];
		CUIRect Rect = DefaultRect(i, Width);
		Rect.x += Element.m_Offset.x;
		Rect.y += Element.m_Offset.y;
		const bool Changed = Element.m_Offset != vec2(0.0f, 0.0f) || Element.m_Alpha != 100;
		ColorRGBA Color(1.0f, 1.0f, 1.0f, 0.12f);
		if(i == Hovered || i == m_Selected)
			Color = ColorRGBA(0.55f, 0.35f, 1.0f, 0.5f);
		else if(Changed)
			Color = ColorRGBA(1.0f, 0.75f, 0.2f, 0.3f);
		Rect.Draw(Color, IGraphics::CORNER_ALL, 3.0f);
		char aLabel[96];
		str_format(aLabel, sizeof(aLabel), "%s %d%%", ELEMENT_NAMES[i], Element.m_Alpha);
		TextRender()->Text(Rect.x + 2.0f, Rect.y + 2.0f, 5.0f, aLabel);
	}

	for(int Button = 0; Button < NUM_BUTTONS; Button++)
	{
		const CUIRect Rect = ButtonRect(Button, Width);
		const bool Enabled = Button != BUTTON_RESET_SELECTED || m_Selected >= 0;
		Rect.Draw(Enabled && Rect.Inside(m_Cursor) ? ColorRGBA(0.55f, 0.35f, 1.0f, 0.95f) : ColorRGBA(0.0f, 0.0f, 0.0f, 0.75f), IGraphics::CORNER_ALL, 3.0f);
		TextRender()->TextColor(1.0f, 1.0f, 1.0f, Enabled ? 1.0f : 0.4f);
		TextRender()->Text(Rect.x + Rect.w / 2.0f - TextRender()->TextWidth(6.0f, BUTTON_NAMES[Button]) / 2.0f, Rect.y + 3.5f, 6.0f, BUTTON_NAMES[Button]);
	}
	TextRender()->TextColor(TextRender()->DefaultTextColor());

	const char *pHelp = "ЛКМ: двигать   Колесо: прозрачность   ПКМ: вернуть элемент   Жёлтые — изменённые   Esc: готово";
	const float HelpWidth = TextRender()->TextWidth(6.0f, pHelp);
	const CUIRect Help{Width / 2.0f - HelpWidth / 2.0f - 4.0f, 150.0f, HelpWidth + 8.0f, 11.0f};
	Help.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, 0.6f), IGraphics::CORNER_ALL, 3.0f);
	TextRender()->Text(Help.x + 4.0f, Help.y + 2.0f, 6.0f, pHelp);

	RenderTools()->RenderCursor(m_Cursor, 12.0f);
}
