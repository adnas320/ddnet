// Mouse controlled parts of the open chat: the emoji picker and copying messages.
#include "chat.h"
#include "emoji_list.h"

#include <base/str.h>

#include <engine/font_icons.h>
#include <engine/graphics.h>
#include <engine/input.h>
#include <engine/shared/config.h>
#include <engine/textrender.h>

#include <game/client/gameclient.h>
#include <game/client/ui.h>
#include <game/client/ui_rect.h>

#include <algorithm>
#include <iterator>
#include <optional>

namespace
{

	constexpr float BUTTON_SIZE = 12.0f;
	constexpr int COLUMNS = 10;
	constexpr int ROWS = 8;
	constexpr float CELL = 12.0f;
	constexpr float SEARCH_HEIGHT = 11.0f;
	constexpr float PADDING = 2.0f;
	constexpr float CLOCK_HEIGHT = 8.0f;
	constexpr int MAX_RECENT = 10;
	static_assert(MAX_RECENT <= COLUMNS, "recent emojis are shown in one row");
	// clock icon, one row of emojis and the gap to the full list
	constexpr float RECENT_HEIGHT = CLOCK_HEIGHT + CELL + PADDING;
	constexpr float PANEL_WIDTH = COLUMNS * CELL + 2 * PADDING;
	constexpr float PANEL_HEIGHT = ROWS * CELL + SEARCH_HEIGHT + 3 * PADDING;
	constexpr int NUM_EMOJIS = std::size(gs_aEmojis);

	int FilterEmojis(const char *pSearch, int (&aResult)[NUM_EMOJIS])
	{
		int Num = 0;
		for(int i = 0; i < NUM_EMOJIS; i++)
			if(pSearch[0] == '\0' || str_utf8_find_nocase(gs_aEmojis[i].m_pKeywords, pSearch))
				aResult[Num++] = i;
		return Num;
	}

	// indices into gs_aEmojis, newest first
	int LoadRecentEmojis(int (&aResult)[MAX_RECENT])
	{
		int Num = 0;
		const char *pRest = g_Config.m_ClChatRecentEmojis;
		char aToken[32];
		while(Num < MAX_RECENT && (pRest = str_next_token(pRest, " ", aToken, sizeof(aToken))))
		{
			for(int i = 0; i < NUM_EMOJIS; i++)
			{
				if(str_comp(gs_aEmojis[i].m_pUtf8, aToken) == 0)
				{
					aResult[Num++] = i;
					break;
				}
			}
		}
		return Num;
	}

	void AddRecentEmoji(const char *pEmoji)
	{
		int aRecent[MAX_RECENT];
		const int Num = LoadRecentEmojis(aRecent);
		char aNew[sizeof(g_Config.m_ClChatRecentEmojis)];
		str_copy(aNew, pEmoji);
		int NumNew = 1;
		for(int i = 0; i < Num && NumNew < MAX_RECENT; i++)
		{
			const char *pOld = gs_aEmojis[aRecent[i]].m_pUtf8;
			if(str_comp(pOld, pEmoji) == 0)
				continue;
			str_append(aNew, " ");
			str_append(aNew, pOld);
			NumNew++;
		}
		str_copy(g_Config.m_ClChatRecentEmojis, aNew);
	}

} // namespace

CUIRect CChat::EmojiButtonRect() const
{
	const float Width = 300.0f * Graphics()->ScreenAspect();
	const float InputY = 300.0f - 20.0f * FontSize() / 6.0f;
	const float InputHeight = FontSize() * (8.0f / 6.0f);
	return CUIRect{Width * 0.4f - BUTTON_SIZE / 2.0f, InputY + (InputHeight - BUTTON_SIZE) / 2.0f, BUTTON_SIZE, BUTTON_SIZE};
}

void CChat::ResetOverlay()
{
	m_EmojiOpen = false;
	m_EmojiSearch.Deactivate();
	m_EmojiSearch.Clear();
	m_EmojiScroll = 0;
	m_ClickPending = false;
	m_SelectedLine = -1;
	m_Copied = false;
}

void CChat::CloseEmojiPanel()
{
	m_EmojiOpen = false;
	m_EmojiSearch.Deactivate();
	m_EmojiSearch.Clear();
	m_EmojiScroll = 0;
}

void CChat::InsertEmoji(const char *pEmoji)
{
	// the chat input is inactive while searching, inserting works anyway
	m_Input.Insert(pEmoji, m_Input.GetCursorOffset());
	m_CompletionUsed = false;
	AddRecentEmoji(pEmoji);
}

bool CChat::OnOverlayInput(const IInput::CEvent &Event)
{
	const bool Press = (Event.m_Flags & IInput::FLAG_PRESS) != 0;
	if(Event.m_Key == KEY_MOUSE_1)
	{
		if(Press)
			m_ClickPending = true;
		return true;
	}
	if(!m_EmojiOpen)
		return false;

	if(Event.m_Key == KEY_MOUSE_WHEEL_UP || Event.m_Key == KEY_MOUSE_WHEEL_DOWN)
	{
		if(Press)
			m_EmojiScroll += Event.m_Key == KEY_MOUSE_WHEEL_UP ? -1 : 1;
	}
	else if(Press && Event.m_Key == KEY_ESCAPE)
		CloseEmojiPanel();
	else if(Press && (Event.m_Key == KEY_RETURN || Event.m_Key == KEY_KP_ENTER))
	{
		// enter takes the first match, it does not send the message
		int aFiltered[NUM_EMOJIS];
		if(FilterEmojis(m_EmojiSearch.GetString(), aFiltered) > 0)
			InsertEmoji(gs_aEmojis[aFiltered[0]].m_pUtf8);
		CloseEmojiPanel();
	}
	else
	{
		m_EmojiSearch.ProcessInput(Event);
		m_EmojiScroll = 0;
	}
	return true;
}

bool CChat::OnCursorMove(float x, float y, IInput::ECursorType CursorType)
{
	if(m_Mode == MODE_NONE || Client()->State() != IClient::STATE_ONLINE)
		return false;

	Ui()->ConvertMouseMove(&x, &y, CursorType);
	const float Scale = 300.0f / Graphics()->WindowHeight();
	m_CursorPos.x = std::clamp(m_CursorPos.x + x * Scale, 0.0f, 300.0f * Graphics()->ScreenAspect());
	m_CursorPos.y = std::clamp(m_CursorPos.y + y * Scale, 0.0f, 300.0f);
	return true;
}

void CChat::RenderOverlay()
{
	const float Width = 300.0f * Graphics()->ScreenAspect();
	Graphics()->MapScreenToSize(Width, 300.0f);
	// the overlay moves together with the chat, the mouse is compared in the coordinates of the chat
	const vec2 Mouse = m_CursorPos - GameClient()->m_HudLayout.Offset(CHudLayout::CHAT);
	std::optional<CHudLayout::CScope> Scope;
	Scope.emplace(GameClient()->m_HudLayout, CHudLayout::CHAT);

	const bool Click = m_ClickPending;
	m_ClickPending = false;
	bool ClickUsed = false;

	const CUIRect Button = EmojiButtonRect();
	int aRecent[MAX_RECENT];
	const int NumRecent = LoadRecentEmojis(aRecent);
	const float PanelHeight = PANEL_HEIGHT + (NumRecent > 0 ? RECENT_HEIGHT : 0.0f);
	const CUIRect Panel{std::clamp(Button.x + Button.w / 2.0f - PANEL_WIDTH / 2.0f, PADDING, Width - PANEL_WIDTH - PADDING), Button.y - PanelHeight - PADDING, PANEL_WIDTH, PanelHeight};
	const bool OverButton = Button.Inside(Mouse);
	const bool OverPanel = m_EmojiOpen && Panel.Inside(Mouse);

	// the highlight of the selected message is drawn behind its text in RenderChat
	if(m_SelectedLine >= 0 && (!m_aLines[m_SelectedLine].m_Initialized || m_aLines[m_SelectedLine].m_Time != m_SelectedTime))
		m_SelectedLine = -1;

	int HoveredLine = -1;
	for(int i = 0; i < m_NumVisibleLines; i++)
	{
		const CVisibleLine &Visible = m_aVisibleLines[i];
		const CUIRect Rect{5.0f, Visible.m_Y, Visible.m_Width, Visible.m_Height};
		if(!OverPanel && Rect.Inside(Mouse))
			HoveredLine = Visible.m_Line;
	}

	if(Click && OverButton)
	{
		ClickUsed = true;
		if(m_EmojiOpen)
			CloseEmojiPanel();
		else
			m_EmojiOpen = true;
	}

	// button, only the emoji itself
	const char *pFace = "\xf0\x9f\x98\x8e";
	const float FaceSize = BUTTON_SIZE * (OverButton || m_EmojiOpen ? 0.95f : 0.8f);
	TextRender()->Text(Button.x + (Button.w - TextRender()->TextWidth(FaceSize, pFace)) / 2.0f, Button.y + (Button.h - FaceSize) / 2.0f - 0.5f, FaceSize, pFace);

	// picker
	if(m_EmojiOpen)
	{
		Panel.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, 0.35f), IGraphics::CORNER_ALL, 4.0f);

		const CUIRect Search{Panel.x + PADDING, Panel.y + PADDING, Panel.w - 2 * PADDING, SEARCH_HEIGHT};
		Search.Draw(ColorRGBA(1.0f, 1.0f, 1.0f, 0.15f), IGraphics::CORNER_ALL, 3.0f);
		if(m_EmojiSearch.IsEmpty())
		{
			TextRender()->TextColor(1.0f, 1.0f, 1.0f, 0.4f);
			TextRender()->Text(Search.x + 4.0f, Search.y + 2.0f, 6.0f, "Поиск...");
			TextRender()->TextColor(TextRender()->DefaultTextColor());
		}
		m_EmojiSearch.Activate(EInputPriority::CHAT);
		const CUIRect SearchText{Search.x + 3.0f, Search.y + 2.0f, 0.0f, 0.0f};
		const bool Changed = m_EmojiSearch.WasChanged() || m_EmojiSearch.WasCursorChanged();
		m_EmojiSearch.Render(&SearchText, 6.0f, TEXTALIGN_TL, Changed, -1.0f, 0.0f);

		int aFiltered[NUM_EMOJIS];
		const int Num = FilterEmojis(m_EmojiSearch.GetString(), aFiltered);
		m_EmojiScroll = std::clamp(m_EmojiScroll, 0, std::max(0, (Num + COLUMNS - 1) / COLUMNS - ROWS));

		const auto RenderCell = [&](const CUIRect &Cell, int Emoji) {
			const char *pEmoji = gs_aEmojis[Emoji].m_pUtf8;
			if(Cell.Inside(Mouse))
			{
				Cell.Draw(ColorRGBA(1.0f, 1.0f, 1.0f, 0.3f), IGraphics::CORNER_ALL, 2.0f);
				if(Click && !ClickUsed)
				{
					ClickUsed = true;
					InsertEmoji(pEmoji);
				}
			}
			TextRender()->Text(Cell.x + (CELL - TextRender()->TextWidth(8.0f, pEmoji)) / 2.0f, Cell.y + 1.5f, 8.0f, pEmoji);
		};

		float GridY = Search.y + Search.h + PADDING;
		if(NumRecent > 0)
		{
			TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
			TextRender()->TextColor(1.0f, 1.0f, 1.0f, 0.7f);
			TextRender()->Text(Panel.x + PADDING + 2.0f, GridY + 1.0f, 6.0f, FontIcon::CLOCK);
			TextRender()->TextColor(TextRender()->DefaultTextColor());
			TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
			for(int i = 0; i < NumRecent; i++)
				RenderCell(CUIRect{Panel.x + PADDING + i * CELL, GridY + CLOCK_HEIGHT, CELL, CELL}, aRecent[i]);
			GridY += RECENT_HEIGHT;
			const CUIRect Separator{Panel.x + PADDING, GridY - PADDING / 2.0f - 0.25f, Panel.w - 2 * PADDING, 0.5f};
			Separator.Draw(ColorRGBA(1.0f, 1.0f, 1.0f, 0.25f), IGraphics::CORNER_NONE, 0.0f);
		}

		const int First = m_EmojiScroll * COLUMNS;
		for(int i = First; i < Num && i < First + ROWS * COLUMNS; i++)
		{
			const int Index = i - First;
			RenderCell(CUIRect{Panel.x + PADDING + (Index % COLUMNS) * CELL, GridY + (Index / COLUMNS) * CELL, CELL, CELL}, aFiltered[i]);
		}
		if(Num == 0)
			TextRender()->Text(Panel.x + 4.0f, GridY + 2.0f, 6.0f, "Ничего не найдено");
	}

	// clicks outside of the picker: select and copy messages
	if(Click && !ClickUsed && !OverPanel)
	{
		if(m_EmojiOpen)
			CloseEmojiPanel();
		else if(m_SelectedLine >= 0 && HoveredLine == m_SelectedLine)
		{
			// second click on the selected message copies it
			Input()->SetClipboardText(m_aLines[m_SelectedLine].m_aText);
			m_Copied = true;
		}
		else
		{
			m_SelectedLine = HoveredLine;
			if(HoveredLine >= 0)
				m_SelectedTime = m_aLines[HoveredLine].m_Time;
			m_Copied = false;
		}
	}

	Scope.reset();
	RenderTools()->RenderCursor(m_CursorPos, 12.0f);
}
