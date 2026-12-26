#include "ddstats_panel.h"

#include <base/str.h>

#include <engine/client.h>
#include <engine/font_icons.h>
#include <engine/shared/config.h>
#include <engine/textrender.h>

#include <game/client/gameclient.h>
#include <game/client/ui.h>

#include <algorithm>

// Все тексты здесь намеренно только на русском (без Localize).

namespace
{

	void FormatRank(char *pBuf, int Size, const CDdStats::SRank &Rank)
	{
		if(Rank.m_Points < 0)
			str_copy(pBuf, "нет данных", Size);
		else if(Rank.m_Rank < 0)
			str_format(pBuf, Size, "%lld очк.", (long long)Rank.m_Points);
		else
			str_format(pBuf, Size, "%lld очк., место #%lld", (long long)Rank.m_Points, (long long)Rank.m_Rank);
	}

} // namespace

void CDdStatsPanel::OnConsoleInit()
{
	Console()->Register("ddstats_tee", "", CFGFLAG_CLIENT, ConDdStatsTee, this, "Show the statistics of the player under the crosshair");
}

void CDdStatsPanel::ConDdStatsTee(IConsole::IResult *pResult, void *pUserData)
{
	CDdStatsPanel *pSelf = static_cast<CDdStatsPanel *>(pUserData);
	const int ClientId = pSelf->AimedPlayer();
	if(ClientId >= 0)
		pSelf->Open(ClientId == pSelf->GameClient()->m_Snap.m_LocalClientId ? pSelf->OwnName() : pSelf->GameClient()->m_aClients[ClientId].m_aName);
	else
		pSelf->Close();
}

bool CDdStatsPanel::Online() const
{
	return Client()->State() == IClient::STATE_ONLINE || Client()->State() == IClient::STATE_DEMOPLAYBACK;
}

const char *CDdStatsPanel::OwnName()
{
	if(g_Config.m_ClDdStatsNick[0] != '\0')
		return g_Config.m_ClDdStatsNick;
	const int Local = GameClient()->m_Snap.m_LocalClientId;
	if(Online() && Local >= 0 && Local < MAX_CLIENTS && GameClient()->m_aClients[Local].m_Active)
		return GameClient()->m_aClients[Local].m_aName;
	return g_Config.m_PlayerName[0] ? g_Config.m_PlayerName : Client()->PlayerName();
}

void CDdStatsPanel::Open(const char *pName)
{
	m_Open = true;
	m_Name.Set(pName);
	GameClient()->m_DdStats.Request(pName);
}

void CDdStatsPanel::Close()
{
	if(!m_Open)
		return;
	m_Open = false;
	if(CLineInput::GetActiveInput() == &m_Name)
	{
		m_Name.Deactivate();
		Ui()->SetActiveItem(nullptr);
	}
}

bool CDdStatsPanel::Shown() const
{
	// the menu and the scoreboard have their own cursor
	return m_Open && Online() && !GameClient()->m_Menus.IsActive() && !GameClient()->m_Scoreboard.IsActive();
}

bool CDdStatsPanel::OnCursorMove(float x, float y, IInput::ECursorType CursorType)
{
	if(!Shown())
		return false;
	Ui()->ConvertMouseMove(&x, &y, CursorType);
	Ui()->OnCursorMove(x, y);
	return true;
}

int CDdStatsPanel::AimedPlayer()
{
	if(!Online())
		return -1;
	const auto &Snap = GameClient()->m_Snap;
	const int Local = Snap.m_LocalClientId;
	vec2 Target;
	if(Snap.m_SpecInfo.m_Active)
		Target = GameClient()->m_Camera.m_Center; // the crosshair of free view is in the middle
	else if(Local >= 0 && Local < MAX_CLIENTS)
		Target = GameClient()->m_aClients[Local].m_RenderPos + GameClient()->m_Controls.m_aMousePos[g_Config.m_ClDummy];
	else
		return -1;

	int Best = -1;
	float BestDistance = 42.0f;
	for(int i = 0; i < MAX_CLIENTS; i++)
	{
		if(!Snap.m_aCharacters[i].m_Active || !GameClient()->m_aClients[i].m_Active)
			continue;
		const float Distance = distance(GameClient()->m_aClients[i].m_RenderPos, Target);
		if(Distance < BestDistance)
		{
			Best = i;
			BestDistance = Distance;
		}
	}
	return Best;
}

bool CDdStatsPanel::OnInput(const IInput::CEvent &Event)
{
	const bool Press = (Event.m_Flags & IInput::FLAG_PRESS) != 0;
	if(Shown())
	{
		if(Press && (Event.m_Key == KEY_ESCAPE || Event.m_Key == KEY_MOUSE_3))
		{
			Close();
			return true;
		}
		Ui()->OnInput(Event);
		// releases go on to the game, otherwise keys held while opening the panel would stick
		return (Event.m_Flags & IInput::FLAG_RELEASE) == 0;
	}
	// while spectating the key belongs to the spectator menu
	if(!Press || Event.m_Key != KEY_MOUSE_3 || GameClient()->m_Menus.IsActive() || GameClient()->m_Snap.m_SpecInfo.m_Active)
		return false;
	const int ClientId = AimedPlayer();
	if(ClientId < 0)
		return false; // without a tee under the crosshair the key keeps its normal meaning
	Open(ClientId == GameClient()->m_Snap.m_LocalClientId ? OwnName() : GameClient()->m_aClients[ClientId].m_aName);
	return true;
}

void CDdStatsPanel::DrawStats(CUi *pUi, CUIRect View, const CDdStats::SPlayer &Player, float FontSize)
{
	const auto Row = [&](const char *pTitle, const char *pValue) {
		CUIRect Line, Title;
		View.HSplitTop(FontSize + 5.0f, &Line, &View);
		Line.VSplitLeft(Line.w * 0.45f, &Title, &Line);
		pUi->DoLabel(&Title, pTitle, FontSize, TEXTALIGN_ML);
		pUi->DoLabel(&Line, pValue, FontSize, TEXTALIGN_ML);
	};

	char aBuf[192];
	if(Player.m_aClan[0])
		str_format(aBuf, sizeof(aBuf), "%s [%s]", Player.m_aName, Player.m_aClan);
	else
		str_copy(aBuf, Player.m_aName);
	Row("Игрок", aBuf);

	if(Player.m_SecondsTotal >= 0)
	{
		str_format(aBuf, sizeof(aBuf), "%lld ч.", (long long)(Player.m_SecondsTotal / 3600));
		Row("Время в игре", aBuf);
	}
	else if(Player.m_HoursPastYear >= 0)
	{
		str_format(aBuf, sizeof(aBuf), "%lld ч.", (long long)Player.m_HoursPastYear);
		Row("Часы за 365 дней", aBuf);
	}
	if(Player.m_aPlayingSince[0])
		Row("Учёт с", Player.m_aPlayingSince);

	if(Player.m_Total.m_Points >= 0)
		str_format(aBuf, sizeof(aBuf), "%lld", (long long)Player.m_Total.m_Points);
	else
		str_copy(aBuf, "нет данных");
	Row("Очки", aBuf);
	FormatRank(aBuf, sizeof(aBuf), Player.m_Rank);
	Row("Общий топ", aBuf);
	FormatRank(aBuf, sizeof(aBuf), Player.m_TeamRank);
	Row("Командный топ", aBuf);
	FormatRank(aBuf, sizeof(aBuf), Player.m_Year);
	Row("За год", aBuf);
	FormatRank(aBuf, sizeof(aBuf), Player.m_Month);
	Row("За месяц", aBuf);
	FormatRank(aBuf, sizeof(aBuf), Player.m_Week);
	Row("За неделю", aBuf);

	if(Player.m_Finishes >= 0)
	{
		str_format(aBuf, sizeof(aBuf), "%d", Player.m_Finishes);
		Row("Пройдено карт", aBuf);
	}
	if(Player.m_Top10 >= 0)
	{
		str_format(aBuf, sizeof(aBuf), "%d (первых мест: %d)", Player.m_Top10, Player.m_Top1);
		Row("Мест в топ-10", aBuf);
	}
	if(Player.m_aFavoriteMap[0])
		Row("Любимая карта", Player.m_aFavoriteMap);
	if(Player.m_aFavoriteCategory[0])
		Row("Любимая категория", Player.m_aFavoriteCategory);
	if(Player.m_aFavoriteServer[0])
		Row("Любимый сервер", Player.m_aFavoriteServer);

	Row("Источник", Player.m_Source == CDdStats::ESource::DDSTATS ? "ddstats.tw" : "ddnet.org (ddstats.tw недоступен)");
}

void CDdStatsPanel::DrawTopMaps(CUi *pUi, CUIRect View, const CDdStats::SPlayer &Player, float FontSize)
{
	CUIRect Line, Name, Hours;
	View.HSplitTop(20.0f, &Line, &View);
	pUi->DoLabel(&Line, "Топ-10 карт по часам", FontSize + 2.0f, TEXTALIGN_ML);
	if(Player.m_NumTopMaps == 0)
	{
		View.HSplitTop(17.0f, &Line, &View);
		pUi->DoLabel(&Line, "Нет данных (их отдаёт только ddstats.tw).", FontSize, TEXTALIGN_ML);
		return;
	}
	const float Longest = std::max<float>(1.0f, (float)Player.m_aTopMaps[0].m_Seconds);
	for(int i = 0; i < Player.m_NumTopMaps; i++)
	{
		View.HSplitTop(17.0f, &Line, &View);
		CUIRect Bar = Line;
		Bar.HMargin(1.0f, &Bar);
		Bar.w *= std::clamp(Player.m_aTopMaps[i].m_Seconds / Longest, 0.02f, 1.0f);
		Bar.Draw(ColorRGBA(0.55f, 0.35f, 1.0f, 0.3f), IGraphics::CORNER_ALL, 3.0f);
		Line.VMargin(4.0f, &Line);
		Line.VSplitRight(70.0f, &Name, &Hours);
		char aBuf[96];
		str_format(aBuf, sizeof(aBuf), "%d. %s", i + 1, Player.m_aTopMaps[i].m_aName);
		pUi->DoLabel(&Name, aBuf, FontSize, TEXTALIGN_ML);
		str_format(aBuf, sizeof(aBuf), "%.1f ч", Player.m_aTopMaps[i].m_Seconds / 3600.0f);
		pUi->DoLabel(&Hours, aBuf, FontSize, TEXTALIGN_MR);
	}
}

void CDdStatsPanel::DrawMonths(CUi *pUi, CUIRect View, const CDdStats::SPlayer &Player, float FontSize)
{
	CUIRect Title, Labels;
	View.HSplitTop(20.0f, &Title, &View);
	pUi->DoLabel(&Title, "Активность по месяцам (часы)", FontSize + 2.0f, TEXTALIGN_ML);
	if(Player.m_NumMonths == 0)
	{
		View.HSplitTop(17.0f, &Title, &View);
		pUi->DoLabel(&Title, "Нет данных.", FontSize, TEXTALIGN_ML);
		return;
	}
	View.HSplitBottom(FontSize + 2.0f, &View, &Labels);
	float Most = 1.0f;
	for(int i = 0; i < Player.m_NumMonths; i++)
		Most = std::max(Most, Player.m_aMonths[i].m_Hours);
	const float Width = View.w / CDdStats::MAX_MONTHS;
	const float ValueHeight = FontSize + 1.0f;
	for(int i = 0; i < Player.m_NumMonths; i++)
	{
		const float x = View.x + i * Width;
		const float Height = std::max(1.0f, (View.h - ValueHeight) * Player.m_aMonths[i].m_Hours / Most);
		const CUIRect Bar{x + 3.0f, View.y + View.h - Height, Width - 6.0f, Height};
		Bar.Draw(ColorRGBA(0.35f, 0.75f, 1.0f, 0.55f), IGraphics::CORNER_T, 3.0f);
		char aBuf[16];
		const CUIRect Value{x, Bar.y - ValueHeight, Width, ValueHeight};
		str_format(aBuf, sizeof(aBuf), "%d", round_to_int(Player.m_aMonths[i].m_Hours));
		pUi->DoLabel(&Value, aBuf, FontSize - 2.0f, TEXTALIGN_MC);
		// "YYYY-MM" is shown as "MM.YY"
		const char *pMonth = Player.m_aMonths[i].m_aMonth;
		if(str_length(pMonth) >= 7)
			str_format(aBuf, sizeof(aBuf), "%c%c.%c%c", pMonth[5], pMonth[6], pMonth[2], pMonth[3]);
		else
			str_copy(aBuf, pMonth);
		const CUIRect Label{x, Labels.y, Width, Labels.h};
		pUi->DoLabel(&Label, aBuf, FontSize - 2.0f, TEXTALIGN_MC);
	}
}

void CDdStatsPanel::DrawRecent(CUi *pUi, CUIRect View, const CDdStats::SPlayer &Player, float FontSize)
{
	if(Player.m_NumRecent == 0)
		return;
	CUIRect Line, Date, Time;
	View.HSplitTop(20.0f, &Line, &View);
	pUi->DoLabel(&Line, "Последние дни", FontSize + 2.0f, TEXTALIGN_ML);
	for(int i = 0; i < Player.m_NumRecent && View.h >= 16.0f; i++)
	{
		View.HSplitTop(16.0f, &Line, &View);
		Line.VSplitLeft(80.0f, &Date, &Line);
		Line.VSplitRight(60.0f, &Line, &Time);
		pUi->DoLabel(&Date, Player.m_aRecent[i].m_aDate, FontSize, TEXTALIGN_ML);
		pUi->DoLabel(&Line, Player.m_aRecent[i].m_aMap, FontSize, TEXTALIGN_ML);
		char aBuf[32];
		str_format(aBuf, sizeof(aBuf), "%.1f ч", std::max<int64_t>(0, Player.m_aRecent[i].m_Seconds) / 3600.0f);
		pUi->DoLabel(&Time, aBuf, FontSize, TEXTALIGN_MR);
	}
}

void CDdStatsPanel::OnRender()
{
	if(!m_Open)
		return;
	if(!Online())
	{
		Close();
		return;
	}
	if(!Shown())
		return;

	const CScreenRect Old = Graphics()->GetScreen();
	Ui()->MapScreen();
	const CUIRect *pScreen = Ui()->Screen();
	// in a demo the menu is drawn as well and keeps track of the items itself
	const bool OwnUi = Client()->State() == IClient::STATE_ONLINE;
	if(OwnUi)
	{
		Ui()->StartCheck();
		Ui()->Update();
	}

	CDdStats &Stats = GameClient()->m_DdStats;
	CUIRect Panel{pScreen->w - 550.0f, 40.0f, 540.0f, 520.0f};
	Panel.Draw(ColorRGBA(0.04f, 0.04f, 0.08f, 0.9f), IGraphics::CORNER_ALL, 10.0f);
	Panel.Margin(10.0f, &Panel);

	CUIRect Line, Edit, Search, Mine, Save;
	Panel.HSplitTop(20.0f, &Line, &Panel);
	Ui()->DoLabel(&Line, "DDStats", 16.0f, TEXTALIGN_ML);
	Ui()->DoLabel(&Line, "Esc или СКМ: закрыть", 10.0f, TEXTALIGN_MR);
	Panel.HSplitTop(4.0f, nullptr, &Panel);

	// the nick: the own one or the clicked one, any other can be typed
	Panel.HSplitTop(22.0f, &Line, &Panel);
	Line.VSplitLeft(200.0f, &Edit, &Line);
	Line.VSplitLeft(6.0f, nullptr, &Line);
	Line.VSplitLeft(34.0f, &Search, &Line);
	Line.VSplitLeft(6.0f, nullptr, &Line);
	Line.VSplitLeft(100.0f, &Mine, &Line);
	Line.VSplitLeft(6.0f, nullptr, &Save);
	Ui()->DoEditBox(&m_Name, &Edit, 13.0f);
	TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
	const bool SearchClicked = Ui()->DoButton_FontIcon(&m_SearchButton, FontIcon::MAGNIFYING_GLASS, 0, &Search, BUTTONFLAG_LEFT);
	TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
	const bool Entered = CLineInput::GetActiveInput() == &m_Name && Ui()->ConsumeHotkey(CUi::HOTKEY_ENTER);
	if(SearchClicked || Entered)
		Stats.Request(m_Name.GetString(), true);
	if(Ui()->DoButton_PopupMenu(&m_MineButton, "Мой ник", &Mine, 11.0f, TEXTALIGN_MC))
	{
		m_Name.Set(OwnName());
		Stats.Request(m_Name.GetString());
	}
	const bool IsOwn = str_comp(g_Config.m_ClDdStatsNick, m_Name.GetString()) == 0 && !m_Name.IsEmpty();
	if(Ui()->DoButton_PopupMenu(&m_SaveButton, IsOwn ? "Это мой ник ✓" : "Запомнить как мой", &Save, 11.0f, TEXTALIGN_MC))
		str_copy(g_Config.m_ClDdStatsNick, m_Name.GetString()); // an empty box goes back to the player name
	Panel.HSplitTop(8.0f, nullptr, &Panel);

	const CDdStats::SPlayer *pPlayer = Stats.Player();
	if(!pPlayer)
	{
		const char *pText = "Введите ник и нажмите на лупу.";
		if(Stats.State() == CDdStats::EState::LOADING)
			pText = "Загрузка...";
		else if(Stats.State() == CDdStats::EState::FAILED)
			pText = "Не удалось получить статистику.";
		Panel.HSplitTop(18.0f, &Line, &Panel);
		Ui()->DoLabel(&Line, pText, 13.0f, TEXTALIGN_ML);
		if(Stats.State() == CDdStats::EState::FAILED)
		{
			Panel.HSplitTop(16.0f, &Line, &Panel);
			Ui()->DoLabel(&Line, Stats.Error(), 10.0f, TEXTALIGN_ML);
		}
	}
	else
	{
		CUIRect Columns, Months, Numbers, Right, Maps, Recent;
		Panel.HSplitBottom(100.0f, &Columns, &Months);
		Columns.VSplitMid(&Numbers, &Right, 16.0f);
		Right.HSplitTop(20.0f + CDdStats::MAX_TOP_MAPS * 17.0f, &Maps, &Recent);
		Recent.HSplitTop(6.0f, nullptr, &Recent);
		DrawStats(Ui(), Numbers, *pPlayer, 11.0f);
		DrawTopMaps(Ui(), Maps, *pPlayer, 11.0f);
		DrawRecent(Ui(), Recent, *pPlayer, 10.0f);
		DrawMonths(Ui(), Months, *pPlayer, 11.0f);
	}

	if(OwnUi)
	{
		Ui()->FinishCheck();
		Ui()->ClearHotkeys();
	}
	RenderTools()->RenderCursor(Ui()->MousePos(), 24.0f);
	Graphics()->MapScreen(Old);
}
