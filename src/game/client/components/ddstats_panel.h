#ifndef GAME_CLIENT_COMPONENTS_DDSTATS_PANEL_H
#define GAME_CLIENT_COMPONENTS_DDSTATS_PANEL_H

#include "ddstats.h"

#include <engine/console.h>

#include <game/client/component.h>
#include <game/client/lineinput.h>
#include <game/client/ui.h>
#include <game/client/ui_rect.h>

// Statistics right in the game: aim at a tee (the own one as well) and press the middle mouse button.
// While the panel is open it has a cursor and a box for another nick.
class CDdStatsPanel : public CComponent
{
public:
	int Sizeof() const override { return sizeof(*this); }
	void OnConsoleInit() override;
	void OnReset() override { Close(); }
	void OnRender() override;
	bool OnInput(const IInput::CEvent &Event) override;
	bool OnCursorMove(float x, float y, IInput::ECursorType CursorType) override;

	// shows the panel for this player
	void Open(const char *pName);

	// the nick which was saved as the own one, otherwise the name of the own tee
	const char *OwnName();

	// parts which the settings page shows as well
	static void DrawStats(CUi *pUi, CUIRect View, const CDdStats::SPlayer &Player, float FontSize);
	static void DrawTopMaps(CUi *pUi, CUIRect View, const CDdStats::SPlayer &Player, float FontSize);
	static void DrawMonths(CUi *pUi, CUIRect View, const CDdStats::SPlayer &Player, float FontSize);
	static void DrawRecent(CUi *pUi, CUIRect View, const CDdStats::SPlayer &Player, float FontSize);

private:
	bool m_Open = false;
	CLineInputBuffered<16> m_Name;
	CButtonContainer m_SearchButton;
	CButtonContainer m_MineButton;
	CButtonContainer m_SaveButton;

	bool Online() const;
	// whether the panel is on the screen and takes the input
	bool Shown() const;
	void Close();
	// the player under the crosshair, or -1
	int AimedPlayer();
	static void ConDdStatsTee(IConsole::IResult *pResult, void *pUserData);
};

#endif
