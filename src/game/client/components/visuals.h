#ifndef GAME_CLIENT_COMPONENTS_VISUALS_H
#define GAME_CLIENT_COMPONENTS_VISUALS_H

#include <base/color.h>
#include <base/vmath.h>

#include <engine/console.h>
#include <engine/graphics.h>

#include <game/client/component.h>

#include <array>
#include <vector>

// Cosmetic client side effects: winter hat, capes, trails and more on the own tee,
// fields of snow, petals, bubbles, fireflies and cosmic stars in the game world,
// cosmic weapon and hook effects, kill effects, an aurora and the weapon prediction.
class CVisuals : public CComponent
{
	enum
	{
		NUM_FLAKES = 120, // per tile of the snow field, half of them at the normal amount
		NUM_PETALS = 22, // per tile of the petal field
		NUM_BUBBLES = 16, // per tile of the bubble field
		NUM_FIREFLIES = 14, // per tile of the firefly field
		NUM_STARS = 40, // per tile of the star field
		MAX_BURST_FLAKES = 600,
		MAX_SPARKLES = 300,
		MAX_GLOWS = 500,
		MAX_RINGS = 24,
		MAX_ECHOES = 30,
		MAX_SOULS = 20,
		MAX_METEORS = 8,
		NUM_RECENT_LASERS = 32,
	};

	// flakes of the ambient snowfall, petals and bubbles. Every field is one tile of fixed size in world
	// coordinates that is repeated over the whole map, so zooming never moves or recreates anything.
	struct CFlake
	{
		vec2 m_Base; // start position inside the tile
		float m_FallSpeed;
		float m_DriftSpeed;
		float m_Size;
		float m_Alpha;
		float m_Angle;
		float m_Spin;
		float m_SwayPhase;
		float m_SwayFrequency;
		int m_Type; // look of the flake
	};

	// short living flakes thrown around by weapon hits and landings
	struct CBurstFlake
	{
		vec2 m_Pos;
		vec2 m_Vel;
		float m_Life;
		float m_MaxLife;
		float m_Size;
		float m_Angle;
		float m_Spin;
		int m_Type;
	};

	// short white flash where a weapon hits something
	struct CFlash
	{
		vec2 m_Pos;
		float m_Life;
		float m_MaxLife;
		float m_Size;
	};

	// glowing particle (trails, sparks, fireworks)
	struct CSparkle
	{
		vec2 m_Pos;
		vec2 m_Vel;
		float m_Life;
		float m_MaxLife;
		float m_Size;
		float m_Grow; // size change over the lifetime: -0.6 shrinks, 1.0 grows
		float m_AlphaScale;
		float m_Gravity;
		ColorRGBA m_Color;
		bool m_Star = false; // drawn as a spinning four-pointed star instead of a soft glow
		float m_Angle = 0.0f;
		float m_Spin = 0.0f;
	};

	// expanding ring at the feet of the tee
	struct CRing
	{
		vec2 m_Pos;
		float m_Life;
		float m_MaxLife;
		float m_MaxRadius;
		ColorRGBA m_Color;
		bool m_Flat = true; // flat ellipse at the feet or a round ring
	};

	// glowing dot of the firefly field
	struct CFirefly
	{
		vec2 m_Base;
		vec2 m_Amp;
		vec2 m_Freq;
		vec2 m_Phase;
		float m_Size;
		float m_TwinkleFreq;
		float m_TwinklePhase;
		int m_Type; // color and behavior
	};

	// star of the star field
	struct CStar
	{
		vec2 m_Base;
		float m_Size;
		float m_TwinkleFreq;
		float m_TwinklePhase;
		float m_Spin;
		int m_Type; // color
	};

	// ghost that rises from the place where a tee was killed
	struct CSoul
	{
		vec2 m_Pos;
		float m_Life;
		float m_MaxLife;
		float m_Size;
		float m_Phase;
		ColorRGBA m_Color;
	};

	// black hole of the kill effect
	struct CBlackHole
	{
		vec2 m_Pos;
		float m_Life;
		float m_MaxLife;
		float m_Hue;
		bool m_Exploded = false;
	};

	// tee that turns into pixels and crumbles
	struct CPixelTee
	{
		vec2 m_Pos;
		float m_Age;
		float m_Life;
		ColorRGBA m_Body;
		ColorRGBA m_Feet;
		unsigned m_Seed;
		float m_Size = 64.0f;
		IGraphics::CTextureHandle m_BodyTex;
		IGraphics::CTextureHandle m_BodyOutlineTex;
		IGraphics::CTextureHandle m_FeetTex;
		IGraphics::CTextureHandle m_FeetOutlineTex;
	};

	// shooting star
	struct CMeteor
	{
		vec2 m_Pos;
		vec2 m_Vel;
		float m_Life;
		float m_MaxLife;
		float m_Length;
		float m_Size;
		float m_EmberTimer;
	};

	// faded copy of the own tee that is left behind when moving fast
	struct CEcho
	{
		vec2 m_Pos;
		float m_Life;
		float m_MaxLife;
	};
	// the newest echo is at the back, the distance travelled decides where the next one is put
	vec2 m_LastEchoPos = vec2(0.0f, 0.0f);

	struct CRecentLaser
	{
		int m_StartTick = -1;
		vec2 m_To = vec2(0.0f, 0.0f);
	};

	IGraphics::CTextureHandle m_HatTexture;
	IGraphics::CTextureHandle m_GlowTexture;
	IGraphics::CTextureHandle m_StarTexture;
	IGraphics::CTextureHandle m_CircleTexture;
	IGraphics::CTextureHandle m_SoulTexture;

	CFlake m_aFlakes[NUM_FLAKES];
	CFlake m_aPetals[NUM_PETALS];
	CFlake m_aBubbles[NUM_BUBBLES];
	CFirefly m_aFireflies[NUM_FIREFLIES];
	CStar m_aStars[NUM_STARS];
	bool m_FlakesInitialized = false;
	std::vector<CBurstFlake> m_vBurstFlakes;
	std::vector<CFlash> m_vFlashes;
	std::vector<CSparkle> m_vSparkles; // drawn behind the own tee
	std::vector<CSparkle> m_vGlows; // drawn in the world
	std::vector<CRing> m_vRings;
	std::vector<CSoul> m_vSouls;
	std::vector<CBlackHole> m_vBlackHoles;
	std::vector<CPixelTee> m_vPixelTees;
	std::vector<CMeteor> m_vMeteors;
	std::vector<CEcho> m_vEchoes;
	CRecentLaser m_aRecentLasers[NUM_RECENT_LASERS];
	int m_NextRecentLaser = 0;
	float m_MeteorTimer = 1.0f;
	float m_AutoSkinTimer = 0.0f;
	float m_CapeSway = 0.0f; // -1 to 1
	float m_CapeLift = 0.0f;
	float m_CapePhase = 0.0f;
	float m_CapeLook = 0.0f; // follows the look softly
	float m_CapeFacing = 1.0f;
	float m_CircleAngle = 0.0f;

	// state of the hat animation, all springs are integrated in small fixed steps
	bool m_HatInitialized = false;
	float m_HatFlip = 1.0f; // 1: looking right, -1: looking left, animated in between
	float m_HatFlipTarget = 1.0f;
	float m_HatAngle = 0.0f;
	float m_HatAngleSpeed = 0.0f;
	float m_HatBob = 0.0f;
	float m_HatBobSpeed = 0.0f;
	vec2 m_SmoothVel = vec2(0.0f, 0.0f);
	vec2 m_LastVel = vec2(0.0f, 0.0f);

	// state of the own tee for landing, jump, trail and echo effects
	// short effects at a place: a jump in the air, a landing, a hook which takes hold, the end of the freeze
	struct CMoment
	{
		int m_Type;
		vec2 m_Pos;
		double m_Time = -100.0;
	};
	std::array<CMoment, 12> m_aMoments;
	int m_NextMoment = 0;
	// the own tee in the last frame, to see what changed
	bool m_ExtraHave = false;
	int m_ExtraClientId = -1;
	vec2 m_ExtraPos = vec2(0.0f, 0.0f);
	bool m_ExtraAirJumped = false;
	bool m_ExtraFrozen = false;
	bool m_ExtraHooked = false;
	float m_ExtraFallSpeed = 0.0f;
	void AddMoment(int Type, vec2 Pos);
	void ResetExtras();

	bool m_WasInAir = false;
	float m_FallSpeed = 0.0f;
	float m_TrailAccumulator = 0.0f;
	int m_LastJumped = 0;
	bool m_JumpedInitialized = false;
	float m_DustAccumulator = 0.0f;

	// speed lines and teleport effect
	vec2 m_TeePos = vec2(0.0f, 0.0f);
	float m_TeePosTime = -100.0f;
	vec2 m_PrevTeePos = vec2(0.0f, 0.0f);
	bool m_HavePrevTee = false;
	float m_SmoothSpeed = 0.0f; // pixels per tick
	struct CPortal
	{
		vec2 m_Pos;
		float m_Age;
		float m_Life;
		float m_Seed;
		ColorRGBA m_Color;
	};
	std::vector<CPortal> m_vPortals;
	void RenderSpeedFx(float DeltaTime, double Time);
	void RenderRuler();
	static void ConRuler(IConsole::IResult *pResult, void *pUserData);
	int m_RulerStage = 0; // 0 nothing, 1 start set, 2 end set
	ivec2 m_RulerA = ivec2(0, 0);
	ivec2 m_RulerB = ivec2(0, 0);
	vec2 m_SfxPos = vec2(0.0f, 0.0f);
	bool m_SfxHave = false;
	float m_SfxSpeed = 0.0f; // px/s
	float m_SfxPower = 0.0f;
	float m_SfxPeak = 0.0f; // px/s, falls back slowly

	int m_LastOwnId = -1;
	void CheckOwnTee();
	void RenderFrost();

	void InitFlakes();
	void SpawnBurst(vec2 Pos, vec2 Dir, float Spread, int Num, float MinSpeed, float MaxSpeed);
	void SpawnFlash(vec2 Pos, float Size, float Life);
	void SpawnRing(vec2 Pos, float MaxRadius, ColorRGBA Color, bool Flat = true);
	void SpawnStar(vec2 Pos, vec2 Vel, float Life, float Size, float AlphaScale, ColorRGBA Color, float Gravity = 0.0f);
	void UpdateAutoSkin(float DeltaTime);
	// draws one layer of the background, defined and only used in visuals.cpp
	template<typename TDraw>
	void DrawBackgroundLayer(vec2 Center, float Zoom, float Parallax, TDraw Draw);
	int m_AutoSkinIndex = -1;
	float m_ScarfSway = 0.0f;
	float m_AutoHue = 0.0f;
	void DrawFlatCircle(IGraphics::CTextureHandle Texture, vec2 Center, float Radius, float Angle, float Squash, ColorRGBA Color) const;
	void DrawWavy(IGraphics::CTextureHandle Texture, vec2 Center, float Width, float Height, float Rotation, bool Flip, ColorRGBA Color, float WaveAmp, float WaveSpeed, float Phase) const;
	void SpawnGlow(vec2 Pos, vec2 Vel, float Life, float Size, float Grow, float AlphaScale, ColorRGBA Color, float Gravity = 0.0f);
	void StepGlows(std::vector<CSparkle> &vGlows, float DeltaTime);
	void DrawSprite(IGraphics::CTextureHandle Texture, vec2 Center, float Width, float Height, float Rotation, bool Flip, ColorRGBA Color) const;
	void DrawFlake(vec2 Center, float Size, float Angle, int Type) const;
	void UpdateHat(vec2 LookDir, vec2 Vel, float DeltaTime);
	ColorRGBA Rainbow(float Offset) const;

public:
	int Sizeof() const override { return sizeof(*this); }
	void OnConsoleInit() override;
	void OnInit() override;
	void OnReset() override;
	// the shadow, footprints and reach of the hook behind the own tee, the rest in front of it
	void RenderExtrasFront(vec2 Position, float Alpha);
	void OnRender() override;

	// the textures of the soft light and of the sparkle, also used by the other effects
	IGraphics::CTextureHandle GlowTexture() const { return m_GlowTexture; }
	IGraphics::CTextureHandle StarTexture() const { return m_StarTexture; }

	// the fireworks in the sky, in world coordinates
	void RenderSkySalute(vec2 Center, float Zoom);

	// The next functions are only called for the own tee.
	// cape behind the tee, it hangs to the floor and streams out when moving
	void RenderCape(vec2 Position, float TeeSize, float Alpha, vec2 LookDir, vec2 Vel, bool InAir);
	// ages the echoes and draws the sparkle trail, called before the tee is rendered
	void RenderBehindTee();
	// Hat, pet and effect spawning, drawn on top of the tee. LookDir is the aim direction,
	// Vel the velocity of the tee in units per tick.
	void RenderTeeAccessories(vec2 Position, vec2 BodyPos, float TeeSize, float Alpha, vec2 LookDir, vec2 Vel, bool InAir, int Jumped, ColorRGBA TeeColor);

	// echoes of the own tee that have to be drawn (faded copies) before the tee itself
	int NumEchoes() const { return (int)m_vEchoes.size(); }
	void GetEcho(int Index, vec2 &Pos, float &Alpha) const;

	// the light of a flying grenade as set up with cl_visuals_glow_*. pTail are the places the grenade
	// was at before, the newest first, at most MAX_GLOW_TAIL of them.
	static constexpr int MAX_GLOW_TAIL = 30;
	void RenderGrenadeGlow(vec2 Pos, const vec2 *pTail, int NumTail, float Alpha, int Seed, float Scale = 1.0f) const;

	// color of the shimmering own name in the scoreboard for the character with the given index
	ColorRGBA NameShimmerColor(int CharIndex) const;
	// whether the name of this player shimmers (everyone, only you or the names of a list)
	bool ShouldShimmer(int ClientId) const;

	// hooks of other components
	// called when a kill message arrives
	void OnKill(int Killer, int Victim);
	// puts back the skin and colors you had before the automatic changes
	void RestoreSkin();
	// remembers the current skin and colors as your own
	void SaveOriginalSkin();
	// color for the rainbow mode of your own tee, hook and weapon
	ColorRGBA MeColor(float Offset) const;
};

#endif
