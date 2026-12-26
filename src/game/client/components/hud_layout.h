#ifndef GAME_CLIENT_COMPONENTS_HUD_LAYOUT_H
#define GAME_CLIENT_COMPONENTS_HUD_LAYOUT_H

#include <base/vmath.h>

#include <engine/console.h>
#include <engine/graphics.h>

#include <game/client/component.h>
#include <game/client/ui_rect.h>

// Modular HUD: every part of the HUD can be moved and made transparent with the in-game editor.
class CHudLayout : public CComponent
{
public:
	// the numbers are saved in cl_hud_layout, only append new elements
	enum EElement
	{
		HEALTH = 0,
		PLAYER_STATE,
		TIMER,
		SCORE,
		RECORD,
		RACE_TIME,
		FPS,
		LOCAL_TIME,
		MOVEMENT,
		SPECTATOR_COUNT,
		SPECTATOR_INFO,
		DUMMY_ACTIONS,
		WARMUP,
		VOTE,
		KILLFEED,
		CHAT,
		BROADCAST,
		KEYS,
		RADAR,
		FROZEN,
		NUM_ELEMENTS,
	};

	// Everything drawn while this exists is moved and faded like the element is configured.
	// Create it after the screen mapping of the element was set.
	class CScope
	{
		IGraphics *m_pGraphics;
		CScreenRect m_ScreenRect;

	public:
		CScope(CHudLayout &Layout, EElement Element);
		~CScope();
		CScope(const CScope &) = delete;
		CScope &operator=(const CScope &) = delete;
	};

	int Sizeof() const override { return sizeof(*this); }
	void OnConsoleInit() override;
	void OnReset() override;
	void OnRender() override;
	bool OnInput(const IInput::CEvent &Event) override;
	bool OnCursorMove(float x, float y, IInput::ECursorType CursorType) override;

	// where the game draws an element by default, the screen being 300 units high and Width wide
	static CUIRect DefaultRect(int Element, float Width);

	// movement of an element, the screen being 300 units high
	vec2 Offset(EElement Element);
	float Alpha(EElement Element);
	// starts the editor, does nothing outside of a server or demo
	bool StartEditor();

private:
	struct SElement
	{
		vec2 m_Offset = vec2(0.0f, 0.0f);
		int m_Alpha = 100;
	};
	SElement m_aElements[NUM_ELEMENTS];
	char m_aLoaded[640] = "";
	bool m_Editing = false;
	int m_Dragged = -1;
	int m_Selected = -1; // the element the reset button works on
	SElement m_aBackup[NUM_ELEMENTS]; // as it was when the editor was opened
	vec2 m_Cursor = vec2(0.0f, 0.0f);

	void Load();
	void Save();
	void Close();
	bool Online() const;
	// false for parts which are switched off, the editor does not show them
	bool IsUsed(int Element) const;
	int ElementAt(vec2 Point);
	static void ConHudEditor(IConsole::IResult *pResult, void *pUserData);
};

#endif
