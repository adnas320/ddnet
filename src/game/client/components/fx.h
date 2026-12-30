#ifndef GAME_CLIENT_COMPONENTS_FX_H
#define GAME_CLIENT_COMPONENTS_FX_H

#include <base/color.h>
#include <base/vmath.h>

#include <game/client/component.h>

#include <vector>

// Effects behind the own tee, winter effects, hammer combo, laser and shotgun effects (tab "Visuals")
// and three atmosphere effects (embers, hearts, storm).
class CFx : public CComponent
{
	struct CCombo
	{
		int m_ClientId;
		int m_Count;
		float m_Last; // time of the last hit
		float m_Milestone; // time when a multiple of 100 was reached, or -1
		float m_LastHitTime;
		vec2 m_HitOffset; // where the blow landed, seen from the tee which was hit
	};
	struct CHit
	{
		vec2 m_Pos;
		float m_Time;
	};
	struct CLaserSeg
	{
		vec2 m_From;
		vec2 m_To;
		float m_Fade;
		int m_Seed;
		ColorRGBA m_Outer;
		ColorRGBA m_Inner;
		int m_Style;
		int m_Power;
	};
	std::vector<CCombo> m_vCombos;
	std::vector<CHit> m_vHits;
	std::vector<CLaserSeg> m_vLasers;
	int m_LastFire = 0;
	bool m_FireInitialized = false;
	float m_LastSwing = -100.0f;

	// last positions of the own tee for the comet and the snow which falls off, the newest at m_HistoryHead
	static constexpr int HISTORY_LENGTH = 48;
	vec2 m_aHistory[HISTORY_LENGTH];
	float m_aHistoryTime[HISTORY_LENGTH];
	int m_aHistoryId[HISTORY_LENGTH];
	int m_HistoryHead = 0;
	int m_HistorySize = 0;
	int m_HistoryNextId = 0;
	int m_HistoryOwner = -1;

	float m_WingPhase = 0.0f;
	float m_WingFall = 0.0f;
	void AddHistory(vec2 Pos, float Now);
	// the colors of the effects behind the tee
	void BackColors(float Now, ColorRGBA &Color, ColorRGBA &Color2) const;
	void RenderBack(vec2 P, float Now);

public:
	enum
	{
		SHOT_GUN = 0,
		SHOT_SHOTGUN,
		SHOT_LASER,
	};
	// the settings of the effect of one weapon
	struct SShot
	{
		bool m_Enabled;
		int m_Style;
		int m_Power;
		int m_ColorMode;
		unsigned int m_Color;
	};
	static SShot Shot(int Weapon);
	static void ShotColors(const SShot &Shot, float Time, ColorRGBA &Outer, ColorRGBA &Inner);
	// the pattern behind a bullet of the pistol or the shotgun, called by the items component
	void DrawBulletFx(vec2 From, vec2 To, int Weapon, float Alpha, int Seed);

	int Sizeof() const override { return sizeof(*this); }
	void OnReset() override;
	// called by the players component: after the hooks were drawn and before the tees, so the effects cover the hook but not the tee
	void RenderEffects();
	// the blows and numbers of the combo, called by the players component after the tees were drawn
	void RenderHits();

	// a hit of a hammer, called when the event arrives
	void OnHammerHit(vec2 Pos);
	// a laser beam that is drawn right now (called by the items component every frame)
	void OnLaser(vec2 From, vec2 To, float Fade, int Type, ColorRGBA Outer, ColorRGBA Inner);
	// the parts of the effects which are in front of the own tee, called after it was drawn
	void RenderFront(vec2 P);

	// also used by the settings page for the previews
	void DrawCombo(vec2 Pos, int Count, float SinceHit, float Remaining, float SinceMilestone, int Style, float Power, ColorRGBA Col);
	void DrawLaserFx(vec2 From, vec2 To, float Fade, float Time, int Style, float Power, ColorRGBA Outer, ColorRGBA Inner, int Seed);
};

#endif
