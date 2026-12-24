#ifndef GAME_CLIENT_COMPONENTS_DDSTATS_PANEL_H
#define GAME_CLIENT_COMPONENTS_DDSTATS_PANEL_H

#include "ddstats.h"

#include <engine/console.h>

#include <game/client/component.h>
#include <game/client/ui_rect.h>

class CUi;

// Statistics of another player right in the game: aim at a tee and press the middle mouse button.
class CDdStatsPanel : public CComponent
{
public:
	int Sizeof() const override { return sizeof(*this); }
	void OnConsoleInit() override;
	void OnReset() override { m_Open = false; }
	void OnRender() override;
	bool OnInput(const IInput::CEvent &Event) override;

	// shows the panel for this player
	void Open(const char *pName);

	// parts which the settings page shows as well
	static void DrawTopMaps(CUi *pUi, CUIRect View, const CDdStats::SPlayer &Player, float FontSize);
	static void DrawMonths(CUi *pUi, CUIRect View, const CDdStats::SPlayer &Player, float FontSize);
	static void DrawRecent(CUi *pUi, CUIRect View, const CDdStats::SPlayer &Player, float FontSize);

private:
	bool m_Open = false;

	bool Online() const;
	// the other player under the crosshair, or -1
	int AimedPlayer();
	static void ConDdStatsTee(IConsole::IResult *pResult, void *pUserData);
};

#endif
