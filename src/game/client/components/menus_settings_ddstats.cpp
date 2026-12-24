#include "menus.h"

#include <base/color.h>
#include <base/str.h>

#include <engine/client.h>
#include <engine/font_icons.h>
#include <engine/graphics.h>
#include <engine/http.h>
#include <engine/shared/config.h>

#include <game/client/components/ddstats_panel.h>
#include <game/client/gameclient.h>
#include <game/client/ui.h>

// Все тексты на этой странице намеренно только на русском (без Localize).

void CMenus::RenderSettingsDdStats(CUIRect MainView)
{
	CDdStats &Stats = GameClient()->m_DdStats;

	static CLineInputBuffered<MAX_NAME_LENGTH> s_Name;
	static bool s_Init = false;
	if(!s_Init)
	{
		s_Init = true;
		s_Name.Set(GameClient()->m_DdStatsPanel.OwnName());
		Stats.Request(s_Name.GetString());
	}

	// the player can also have been chosen by clicking a tee in the game
	static char s_aShown[64] = "";
	if(str_comp(s_aShown, Stats.Name()) != 0)
	{
		str_copy(s_aShown, Stats.Name());
		s_Name.Set(s_aShown);
	}

	CUIRect Top, Name, Load, Mine, Site;
	MainView.HSplitTop(24.0f, &Top, &MainView);
	MainView.HSplitTop(10.0f, nullptr, &MainView);
	Top.VSplitRight(110.0f, &Top, &Site);
	Top.VSplitRight(6.0f, &Top, nullptr);
	Top.VSplitRight(90.0f, &Top, &Mine);
	Top.VSplitRight(6.0f, &Top, nullptr);
	Top.VSplitRight(34.0f, &Name, &Load);
	Name.VSplitRight(6.0f, &Name, nullptr);
	Ui()->DoEditBox(&s_Name, &Name, 13.0f);

	static CButtonContainer s_Load, s_Mine, s_Site;
	TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
	if(DoButton_Menu(&s_Load, FontIcon::MAGNIFYING_GLASS, 0, &Load))
		Stats.Request(s_Name.GetString(), true);
	TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
	if(DoButton_Menu(&s_Mine, "Мой ник", 0, &Mine))
	{
		s_Name.Set(GameClient()->m_DdStatsPanel.OwnName());
		Stats.Request(s_Name.GetString());
	}
	if(DoButton_Menu(&s_Site, "Открыть сайт", 0, &Site))
	{
		char aName[256];
		EscapeUrl(aName, s_Name.GetString());
		char aUrl[384];
		str_format(aUrl, sizeof(aUrl), "https://ddstats.tw/player/%s", aName);
		Client()->ViewLink(aUrl);
	}

	const CDdStats::SPlayer *pPlayer = Stats.Player();
	if(!pPlayer)
	{
		CUIRect Label;
		MainView.HSplitTop(20.0f, &Label, &MainView);
		const char *pText = "Введите ник и нажмите на лупу.";
		if(Stats.State() == CDdStats::EState::LOADING)
			pText = "Загрузка...";
		else if(Stats.State() == CDdStats::EState::FAILED)
			pText = "Не удалось получить статистику.";
		Ui()->DoLabel(&Label, pText, 14.0f, TEXTALIGN_ML);
		if(Stats.State() == CDdStats::EState::FAILED)
		{
			MainView.HSplitTop(20.0f, &Label, &MainView);
			Ui()->DoLabel(&Label, Stats.Error(), 11.0f, TEXTALIGN_ML);
		}
		return;
	}

	MainView.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, 0.25f), IGraphics::CORNER_ALL, 10.0f);
	MainView.Margin(10.0f, &MainView);

	// numbers on the left, maps and latest days on the right, the months below
	CUIRect Columns, Months, Right;
	MainView.HSplitBottom(105.0f, &Columns, &Months);
	Columns.VSplitMid(&MainView, &Right, 20.0f);
	CUIRect Maps, Recent;
	Right.HSplitTop(20.0f + CDdStats::MAX_TOP_MAPS * 17.0f, &Maps, &Recent);
	Recent.HSplitTop(8.0f, nullptr, &Recent);
	CDdStatsPanel::DrawTopMaps(Ui(), Maps, *pPlayer, 12.0f);
	CDdStatsPanel::DrawRecent(Ui(), Recent, *pPlayer, 12.0f);
	CDdStatsPanel::DrawMonths(Ui(), Months, *pPlayer, 12.0f);

	CDdStatsPanel::DrawStats(Ui(), MainView, *pPlayer, 13.0f);
}
