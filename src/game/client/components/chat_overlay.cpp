// Mouse controlled parts of the open chat: the emoji picker and copying messages.
#include "chat.h"
#include "emoji_list.h"

#include <base/str.h>

#include <engine/graphics.h>
#include <engine/input.h>
#include <engine/textrender.h>

#include <game/client/gameclient.h>
#include <game/client/ui.h>
#include <game/client/ui_rect.h>

#include <algorithm>
#include <iterator>

namespace
{

	constexpr float BUTTON_SIZE = 12.0f;
	constexpr int COLUMNS = 10;
	constexpr int ROWS = 8;
	constexpr float CELL = 12.0f;
	constexpr float SEARCH_HEIGHT = 11.0f;
	constexpr float PADDING = 2.0f;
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

	const bool Click = m_ClickPending;
	m_ClickPending = false;
	bool ClickUsed = false;

	const CUIRect Button = EmojiButtonRect();
	const CUIRect Panel{std::clamp(Button.x + Button.w / 2.0f - PANEL_WIDTH / 2.0f, PADDING, Width - PANEL_WIDTH - PADDING), Button.y - PANEL_HEIGHT - PADDING, PANEL_WIDTH, PANEL_HEIGHT};
	const bool OverButton = Button.Inside(m_CursorPos);
	const bool OverPanel = m_EmojiOpen && Panel.Inside(m_CursorPos);

	// selected chat message and its copy label
	if(m_SelectedLine >= 0 && (!m_aLines[m_SelectedLine].m_Initialized || m_aLines[m_SelectedLine].m_Time != m_SelectedTime))
		m_SelectedLine = -1;

	CUIRect CopyRect{0.0f, 0.0f, 0.0f, 0.0f};
	int HoveredLine = -1;
	for(int i = 0; i < m_NumVisibleLines; i++)
	{
		const CVisibleLine &Visible = m_aVisibleLines[i];
		const CUIRect Rect{5.0f, Visible.m_Y, Visible.m_Width, Visible.m_Height};
		if(!OverPanel && Rect.Inside(m_CursorPos))
			HoveredLine = Visible.m_Line;
		if(Visible.m_Line == m_SelectedLine)
		{
			Rect.Draw(ColorRGBA(0.65f, 0.45f, 1.0f, 0.25f), IGraphics::CORNER_ALL, MessageRounding());
			const char *pLabel = m_Copied ? "Скопировано" : "Копировать";
			CopyRect = CUIRect{Rect.x + Rect.w + PADDING, Rect.y, TextRender()->TextWidth(FontSize(), pLabel) + 2 * PADDING, FontSize() + 2.0f};
			CopyRect.Draw(ColorRGBA(0.2f, 0.1f, 0.35f, 0.9f), IGraphics::CORNER_ALL, 3.0f);
			TextRender()->Text(CopyRect.x + PADDING, CopyRect.y + 1.0f, FontSize(), pLabel);
		}
	}

	if(Click && OverButton)
	{
		ClickUsed = true;
		if(m_EmojiOpen)
			CloseEmojiPanel();
		else
			m_EmojiOpen = true;
	}

	// button
	Button.Draw(ColorRGBA(0.3f, 0.2f, 0.45f, OverButton || m_EmojiOpen ? 0.95f : 0.6f), IGraphics::CORNER_ALL, Button.w / 2.0f);
	const char *pFace = "\xf0\x9f\x98\x80";
	const float FaceSize = BUTTON_SIZE * 0.7f;
	TextRender()->Text(Button.x + (Button.w - TextRender()->TextWidth(FaceSize, pFace)) / 2.0f, Button.y + (Button.h - FaceSize) / 2.0f - 0.5f, FaceSize, pFace);

	// picker
	if(m_EmojiOpen)
	{
		Panel.Draw(ColorRGBA(0.06f, 0.03f, 0.12f, 0.95f), IGraphics::CORNER_ALL, 4.0f);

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

		const float GridY = Search.y + Search.h + PADDING;
		const int First = m_EmojiScroll * COLUMNS;
		for(int i = First; i < Num && i < First + ROWS * COLUMNS; i++)
		{
			const int Index = i - First;
			const CUIRect Cell{Panel.x + PADDING + (Index % COLUMNS) * CELL, GridY + (Index / COLUMNS) * CELL, CELL, CELL};
			if(Cell.Inside(m_CursorPos))
			{
				Cell.Draw(ColorRGBA(0.65f, 0.45f, 1.0f, 0.45f), IGraphics::CORNER_ALL, 2.0f);
				if(Click && !ClickUsed)
				{
					ClickUsed = true;
					InsertEmoji(gs_aEmojis[aFiltered[i]].m_pUtf8);
				}
			}
			const char *pEmoji = gs_aEmojis[aFiltered[i]].m_pUtf8;
			TextRender()->Text(Cell.x + (CELL - TextRender()->TextWidth(8.0f, pEmoji)) / 2.0f, Cell.y + 1.5f, 8.0f, pEmoji);
		}
		if(Num == 0)
			TextRender()->Text(Panel.x + 4.0f, GridY + 2.0f, 6.0f, "Ничего не найдено");
	}

	// clicks outside of the picker: select and copy messages
	if(Click && !ClickUsed && !OverPanel)
	{
		if(m_EmojiOpen)
			CloseEmojiPanel();
		else if(m_SelectedLine >= 0 && (CopyRect.Inside(m_CursorPos) || HoveredLine == m_SelectedLine))
		{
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

	RenderTools()->RenderCursor(m_CursorPos, 12.0f);
}
