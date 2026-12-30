#ifndef GAME_CLIENT_COMPONENTS_KOG_H
#define GAME_CLIENT_COMPONENTS_KOG_H

#include <base/vmath.h>

#include <game/client/component.h>

// Helpers for gores maps which only change what you see: glowing edges of the freeze, the reach of the
// hook, marks where you froze and the numbers of your attempt.
class CKog : public CComponent
{
public:
	// the numbers are part of the hud and are drawn at another place in the order of the components
	class CPanel : public CComponent
	{
	public:
		CKog *m_pKog = nullptr;
		int Sizeof() const override { return sizeof(*this); }
		void OnRender() override;
	};
	CPanel m_Panel;

	CKog() { m_Panel.m_pKog = this; }
	int Sizeof() const override { return sizeof(*this); }
	void OnReset() override { ResetAttempt(); }
	void OnMapLoad() override { ResetAttempt(); }
	void OnRender() override;

	void ResetAttempt();

private:
	enum
	{
		MAX_MARKS = 32,
	};
	vec2 m_aMarks[MAX_MARKS];
	int m_NumFreezes = 0;
	int m_Dummy = 0;
	bool m_WasFrozen = false;
	bool m_Started = false;
	double m_MapStart = 0.0;
	double m_FreeStart = 0.0;
	double m_Best = 0.0;

	// the player of this client who is played right now, -1 if there is none to follow
	int LocalId() const;
	void Track(int ClientId);
	void RenderEdges();
	void RenderMarks();
	void RenderReach(int ClientId);
};

#endif
