#include "ddstats_panel.h"

#include <base/str.h>

#include <engine/client.h>
#include <engine/shared/config.h>

#include <game/client/gameclient.h>
#include <game/client/ui.h>

#include <algorithm>

// Все тексты здесь намеренно только на русском (без Localize).

void CDdStatsPanel::OnConsoleInit()
{
	Console()->Register("ddstats_tee", "", CFGFLAG_CLIENT, ConDdStatsTee, this, "Show the statistics of the player under the crosshair");
}

void CDdStatsPanel::ConDdStatsTee(IConsole::IResult *pResult, void *pUserData)
{
	CDdStatsPanel *pSelf = static_cast<CDdStatsPanel *>(pUserData);
	const int ClientId = pSelf->AimedPlayer();
	if(ClientId >= 0)
		pSelf->Open(pSelf->GameClient()->m_aClients[ClientId].m_aName);
	else
		pSelf->m_Open = false;
}

bool CDdStatsPanel::Online() const
{
	return Client()->State() == IClient::STATE_ONLINE || Client()->State() == IClient::STATE_DEMOPLAYBACK;
}

void CDdStatsPanel::Open(const char *pName)
{
	m_Open = true;
	GameClient()->m_DdStats.Request(pName);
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
		if(i == Local || !Snap.m_aCharacters[i].m_Active || !GameClient()->m_aClients[i].m_Active)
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
	if((Event.m_Flags & IInput::FLAG_PRESS) == 0)
		return false;
	if(Event.m_Key == KEY_ESCAPE && m_Open && Online())
	{
		m_Open = false;
		return true;
	}
	if(Event.m_Key != KEY_MOUSE_3 || GameClient()->m_Menus.IsActive())
		return false;
	const int ClientId = AimedPlayer();
	if(ClientId >= 0)
	{
		Open(GameClient()->m_aClients[ClientId].m_aName);
		return true;
	}
	// without a tee under the crosshair the key keeps its normal meaning
	if(m_Open)
	{
		m_Open = false;
		return true;
	}
	return false;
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
		m_Open = false;
		return;
	}
	if(GameClient()->m_Menus.IsActive())
		return;

	const CScreenRect Old = Graphics()->GetScreen();
	Ui()->MapScreen();
	const CUIRect *pScreen = Ui()->Screen();

	const CDdStats &Stats = GameClient()->m_DdStats;
	const CDdStats::SPlayer *pPlayer = Stats.Player();
	CUIRect Panel{pScreen->w - 330.0f, 70.0f, 320.0f, pPlayer ? 480.0f : 70.0f};
	Panel.Draw(ColorRGBA(0.04f, 0.04f, 0.08f, 0.85f), IGraphics::CORNER_ALL, 10.0f);
	Panel.Margin(10.0f, &Panel);

	CUIRect Line;
	Panel.HSplitTop(20.0f, &Line, &Panel);
	Ui()->DoLabel(&Line, Stats.Name(), 16.0f, TEXTALIGN_ML);
	Ui()->DoLabel(&Line, "Esc: закрыть", 10.0f, TEXTALIGN_MR);
	Panel.HSplitTop(18.0f, &Line, &Panel);
	if(!pPlayer)
	{
		const char *pText = Stats.State() == CDdStats::EState::FAILED ? "Не удалось получить статистику." : "Загрузка...";
		Ui()->DoLabel(&Line, pText, 12.0f, TEXTALIGN_ML);
	}
	else
	{
		char aBuf[160], aTime[48] = "";
		if(pPlayer->m_SecondsTotal >= 0)
			str_format(aTime, sizeof(aTime), "  •  в игре %lld ч.", (long long)(pPlayer->m_SecondsTotal / 3600));
		else if(pPlayer->m_HoursPastYear >= 0)
			str_format(aTime, sizeof(aTime), "  •  за год %lld ч.", (long long)pPlayer->m_HoursPastYear);
		str_format(aBuf, sizeof(aBuf), "Очки: %lld%s", (long long)std::max<int64_t>(0, pPlayer->m_Total.m_Points), aTime);
		Ui()->DoLabel(&Line, aBuf, 12.0f, TEXTALIGN_ML);

		CUIRect Maps, Months, Recent;
		Panel.HSplitTop(8.0f, nullptr, &Panel);
		Panel.HSplitTop(20.0f + CDdStats::MAX_TOP_MAPS * 17.0f, &Maps, &Panel);
		Panel.HSplitTop(8.0f, nullptr, &Panel);
		Panel.HSplitTop(100.0f, &Months, &Panel);
		Panel.HSplitTop(8.0f, nullptr, &Recent);
		DrawTopMaps(Ui(), Maps, *pPlayer, 11.0f);
		DrawMonths(Ui(), Months, *pPlayer, 11.0f);
		DrawRecent(Ui(), Recent, *pPlayer, 10.0f);
	}
	Graphics()->MapScreen(Old);
}
