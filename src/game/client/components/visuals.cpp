#include "visuals.h"

#include "fx_painter.h"
#include "fx_shapes.h"
#include "winter_scene.h"

#include <base/math.h>

#include <engine/client.h>
#include <engine/shared/config.h>
#include <engine/storage.h>
#include <engine/textrender.h>

#include <game/client/gameclient.h>

#include <algorithm>
#include <cmath>

namespace
{

	// positions and sizes are in units of the tee size, relative to the center of the tee body

	// hat: the picture shows a hat whose pompom hangs on the left side, this is used when looking right
	constexpr float HAT_CENTER_X = -0.14f;
	constexpr float HAT_CENTER_Y = -0.42f;
	constexpr float HAT_WIDTH = 0.92f;
	constexpr float HAT_ASPECT = 166.0f / 239.0f; // height / width of winter_hat.png
	constexpr float HAT_PIVOT_Y = -0.22f; // the hat swings around this point on the head

	// the snow field is one tile in world coordinates that repeats over the whole map
	constexpr float SNOW_TILE_WIDTH = 1400.0f;
	constexpr float SNOW_TILE_HEIGHT = 900.0f;

	constexpr float PETAL_TILE_WIDTH = 1300.0f;
	constexpr float PETAL_TILE_HEIGHT = 900.0f;
	constexpr float BUBBLE_TILE_WIDTH = 1200.0f;
	constexpr float BUBBLE_TILE_HEIGHT = 900.0f;
	constexpr float STAR_TILE_WIDTH = 1500.0f;
	constexpr float STAR_TILE_HEIGHT = 1000.0f;
	constexpr float FIREFLY_TILE_WIDTH = 1100.0f;
	constexpr float FIREFLY_TILE_HEIGHT = 800.0f;

	// mixes a color with white
	ColorRGBA Lighten(ColorRGBA Color, float Amount)
	{
		return ColorRGBA(Color.r + (1.0f - Color.r) * Amount, Color.g + (1.0f - Color.g) * Amount, Color.b + (1.0f - Color.b) * Amount, Color.a);
	}

} // namespace

void CVisuals::OnInit()
{
	m_HatTexture = Graphics()->LoadTexture("visuals/winter_hat.png", IStorage::TYPE_ALL);
	m_GlowTexture = Graphics()->LoadTexture("visuals/glow.png", IStorage::TYPE_ALL);
	m_StarTexture = Graphics()->LoadTexture("visuals/star.png", IStorage::TYPE_ALL);
	m_CircleTexture = Graphics()->LoadTexture("visuals/circle.png", IStorage::TYPE_ALL);
	m_SoulTexture = Graphics()->LoadTexture("visuals/soul.png", IStorage::TYPE_ALL);
	m_vEchoes.reserve(MAX_ECHOES);
}

void CVisuals::OnReset()
{
	ResetExtras();
	m_vBurstFlakes.clear();
	m_vFlashes.clear();
	m_vSparkles.clear();
	m_vRings.clear();
	m_vGlows.clear();
	m_vSouls.clear();
	m_vBlackHoles.clear();
	m_vPixelTees.clear();
	m_vMeteors.clear();
	m_vEchoes.clear();
	m_HavePrevTee = false;
	m_LastOwnId = -1;
	m_AutoSkinTimer = 0.0f;
	m_JumpedInitialized = false;
	m_FlakesInitialized = false;
	m_HatInitialized = false;
	m_WasInAir = false;
	m_FallSpeed = 0.0f;
	for(CRecentLaser &Laser : m_aRecentLasers)
		Laser = CRecentLaser();
}

ColorRGBA CVisuals::Rainbow(float Offset) const
{
	const float Hue = std::fmod(Client()->LocalTime() * 0.35f + Offset, 1.0f);
	return color_cast<ColorRGBA>(ColorHSLA(Hue, 1.0f, 0.5f));
}

void CVisuals::DrawSprite(IGraphics::CTextureHandle Texture, vec2 Center, float Width, float Height, float Rotation, bool Flip, ColorRGBA Color) const
{
	if(!Texture.IsValid())
		return;
	Graphics()->TextureSet(Texture);
	Graphics()->QuadsBegin();
	Graphics()->SetColor(Color);
	Graphics()->QuadsSetRotation(Rotation);
	if(Flip)
		Graphics()->QuadsSetSubset(1.0f, 0.0f, 0.0f, 1.0f);
	IGraphics::CQuadItem Item(Center.x, Center.y, Width, Height);
	Graphics()->QuadsDraw(&Item, 1);
	Graphics()->QuadsEnd();
	Graphics()->QuadsSetRotation(0.0f);
	Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
}

void CVisuals::SpawnGlow(vec2 Pos, vec2 Vel, float Life, float Size, float Grow, float AlphaScale, ColorRGBA Color, float Gravity)
{
	if(m_vGlows.size() >= MAX_GLOWS)
		return;
	CSparkle Glow;
	Glow.m_Pos = Pos;
	Glow.m_Vel = Vel;
	Glow.m_MaxLife = Life;
	Glow.m_Life = Life;
	Glow.m_Size = Size;
	Glow.m_Grow = Grow;
	Glow.m_AlphaScale = AlphaScale;
	Glow.m_Gravity = Gravity;
	Glow.m_Color = Color;
	m_vGlows.push_back(Glow);
}

void CVisuals::SpawnStar(vec2 Pos, vec2 Vel, float Life, float Size, float AlphaScale, ColorRGBA Color, float Gravity)
{
	if(m_vGlows.size() >= MAX_GLOWS)
		return;
	SpawnGlow(Pos, Vel, Life, Size, -0.5f, AlphaScale, Color, Gravity);
	CSparkle &Star = m_vGlows.back();
	Star.m_Star = true;
	Star.m_Angle = random_float(0.0f, 2.0f * pi);
	Star.m_Spin = random_float(-3.0f, 3.0f);
}

// a texture drawn as a flat tilted disc, rotating around its own axis
void CVisuals::DrawFlatCircle(IGraphics::CTextureHandle Texture, vec2 Center, float Radius, float Angle, float Squash, ColorRGBA Color) const
{
	if(!Texture.IsValid())
		return;
	const float SinAngle = std::sin(Angle);
	const float CosAngle = std::cos(Angle);
	const auto Point = [&](float X, float Y) {
		return Center + vec2((X * CosAngle - Y * SinAngle) * Radius, (X * SinAngle + Y * CosAngle) * Radius * Squash);
	};
	Graphics()->TextureSet(Texture);
	Graphics()->QuadsBegin();
	Graphics()->SetColor(Color);
	Graphics()->QuadsSetSubsetFree(0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f);
	const IGraphics::CFreeformItem Item(Point(-1.0f, -1.0f), Point(1.0f, -1.0f), Point(-1.0f, 1.0f), Point(1.0f, 1.0f));
	Graphics()->QuadsDrawFreeform(&Item, 1);
	Graphics()->QuadsEnd();
	Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
}

// a sprite cut into thin horizontal slices that sway sideways: the lower the slice the stronger the sway.
// Smooth waving of soft bodies (jellyfish tentacles, ghost hem) without any visible parts.
void CVisuals::DrawWavy(IGraphics::CTextureHandle Texture, vec2 Center, float Width, float Height, float Rotation, bool Flip, ColorRGBA Color, float WaveAmp, float WaveSpeed, float Phase) const
{
	if(!Texture.IsValid())
		return;
	constexpr int SLICES = 16;
	const float SinRot = std::sin(Rotation);
	const float CosRot = std::cos(Rotation);
	const auto Point = [&](float X, float Y) {
		return Center + vec2(X * CosRot - Y * SinRot, X * SinRot + Y * CosRot);
	};
	const float UL = Flip ? 1.0f : 0.0f;
	const float UR = Flip ? 0.0f : 1.0f;
	Graphics()->TextureSet(Texture);
	Graphics()->QuadsBegin();
	Graphics()->SetColor(Color);
	for(int i = 0; i < SLICES; i++)
	{
		const float V0 = (float)i / SLICES;
		const float V1 = (float)(i + 1) / SLICES;
		const float Y0 = (V0 - 0.5f) * Height;
		const float Y1 = (V1 - 0.5f) * Height;
		const float O0 = std::sin(Phase + V0 * WaveSpeed) * WaveAmp * Width * V0 * V0;
		const float O1 = std::sin(Phase + V1 * WaveSpeed) * WaveAmp * Width * V1 * V1;
		Graphics()->QuadsSetSubsetFree(UL, V0, UR, V0, UL, V1, UR, V1);
		const IGraphics::CFreeformItem Item(Point(-Width / 2.0f + O0, Y0), Point(Width / 2.0f + O0, Y0), Point(-Width / 2.0f + O1, Y1), Point(Width / 2.0f + O1, Y1));
		Graphics()->QuadsDrawFreeform(&Item, 1);
	}
	Graphics()->QuadsEnd();
	Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
}

// moves and draws glowing particles, the caller has to enable additive blending
void CVisuals::StepGlows(std::vector<CSparkle> &vGlows, float DeltaTime)
{
	for(size_t i = 0; i < vGlows.size();)
	{
		CSparkle &Glow = vGlows[i];
		Glow.m_Life -= DeltaTime;
		if(Glow.m_Life <= 0.0f)
		{
			Glow = vGlows.back();
			vGlows.pop_back();
			continue;
		}
		Glow.m_Vel.y += Glow.m_Gravity * DeltaTime;
		Glow.m_Pos += Glow.m_Vel * DeltaTime;
		const float Remaining = std::clamp(Glow.m_Life / Glow.m_MaxLife, 0.0f, 1.0f);
		ColorRGBA Color = Glow.m_Color;
		Color.a = Remaining * Glow.m_AlphaScale;
		const float Size = Glow.m_Size * std::max(0.2f, 1.0f + Glow.m_Grow * (1.0f - Remaining));
		if(Glow.m_Star)
		{
			Glow.m_Angle += Glow.m_Spin * DeltaTime;
			DrawSprite(m_StarTexture, Glow.m_Pos, Size * 1.7f, Size * 1.7f, Glow.m_Angle, false, Color);
		}
		else
			DrawSprite(m_GlowTexture, Glow.m_Pos, Size, Size, 0.0f, false, Color);
		i++;
	}
}

void CVisuals::GetEcho(int Index, vec2 &Pos, float &Alpha) const
{
	const CEcho &Echo = m_vEchoes[Index];
	Pos = Echo.m_Pos;
	// the farther back a copy is, the more transparent it gets
	const float Order = (float)(Index + 1) / (float)m_vEchoes.size();
	const float Fade = std::clamp(Echo.m_Life / Echo.m_MaxLife * 2.0f, 0.0f, 1.0f);
	Alpha = Order * Fade * (g_Config.m_ClVisualsEchoAlpha / 100.0f);
}

void CVisuals::RenderGrenadeGlow(vec2 Pos, const vec2 *pTail, int NumTail, float Alpha, int Seed, float Scale) const
{
	const float Time = (float)std::fmod(Client()->LocalTime(), 1000.0f);
	const int Mode = g_Config.m_ClVisualsGlowColorMode;
	const int Style = g_Config.m_ClVisualsGlowStyle;
	const float Size = 64.0f * Scale * g_Config.m_ClVisualsGrenadeGlowSize / 100.0f;
	const float Light = Alpha * g_Config.m_ClVisualsGlowBrightness / 80.0f;
	const float Pulse = 1.0f + g_Config.m_ClVisualsGlowPulse / 250.0f * std::sin(Time * g_Config.m_ClVisualsGlowPulseSpeed + Seed);
	const ColorRGBA Main = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClVisualsGrenadeGlowColor));
	const ColorRGBA Second = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClVisualsGlowColor2));

	// Part goes from 1 at the grenade to 0 at the end of the tail
	const auto ColorAt = [&](float Part, float A) {
		ColorRGBA Color = Main;
		if(Mode == 1)
			Color = ColorRGBA(mix(Second.r, Main.r, Part), mix(Second.g, Main.g, Part), mix(Second.b, Main.b, Part), 1.0f);
		else if(Mode == 2)
			Color = color_cast<ColorRGBA>(ColorHSLA(std::fmod(Time * 0.8f + Part * 0.6f + (Seed & 15) / 16.0f, 1.0f), 1.0f, 0.55f));
		Color.a = std::clamp(A, 0.0f, 1.0f);
		return Color;
	};

	Graphics()->BlendAdditive();
	const float TailSize = Size * g_Config.m_ClVisualsGlowTailSize / 100.0f;
	for(int i = NumTail - 1; i >= 0; i--)
	{
		const float Part = 1.0f - (i + 1.0f) / (NumTail + 1.0f);
		const float PartSize = TailSize * (0.35f + 0.55f * Part);
		DrawSprite(m_GlowTexture, pTail[i], PartSize, PartSize, 0.0f, false, ColorAt(Part, Light * 0.35f * (0.3f + 0.7f * Part)));
		if(Style == 1 && i % 2 == 1)
			DrawSprite(m_StarTexture, pTail[i], PartSize * 0.6f, PartSize * 0.6f, Time * 3.0f + i, false, ColorAt(Part, Light * 0.8f * Part));
		else if(Style == 2 && i % 3 == 2)
			DrawSprite(m_CircleTexture, pTail[i], PartSize * 0.7f, PartSize * 0.7f, 0.0f, false, ColorAt(Part, Light * 0.3f * Part));
	}

	DrawSprite(m_GlowTexture, Pos, Size * 1.5f * Pulse, Size * 1.5f * Pulse, 0.0f, false, ColorAt(1.0f, Light * 0.75f));
	const float Core = Size * 0.75f * g_Config.m_ClVisualsGlowCore / 100.0f;
	if(Core > 0.0f)
		DrawSprite(m_GlowTexture, Pos, Core, Core, 0.0f, false, ColorAt(1.0f, Light));

	if(Style == 1)
		DrawSprite(m_StarTexture, Pos, Size * 1.6f * Pulse, Size * 1.6f * Pulse, Time * 2.5f + Seed, false, ColorAt(1.0f, Light * 0.9f));
	else if(Style == 2)
	{
		// two rings which grow out of the grenade one after another
		for(int i = 0; i < 2; i++)
		{
			const float Phase = std::fmod(Time * 2.0f + i * 0.5f, 1.0f);
			const float RingSize = Size * (0.4f + 1.4f * Phase);
			DrawSprite(m_CircleTexture, Pos, RingSize, RingSize, 0.0f, false, ColorAt(1.0f - Phase, Light * 0.45f * (1.0f - Phase)));
		}
	}
	else if(Style == 3)
	{
		for(int i = 0; i < 5; i++)
		{
			const float Angle = Time * 7.0f + i * 2.0f * pi / 5.0f + Seed;
			const float Radius = Size * (0.55f + 0.12f * std::sin(Time * 11.0f + i * 2.0f));
			DrawSprite(m_GlowTexture, Pos + direction(Angle) * Radius, Size * 0.3f, Size * 0.3f, 0.0f, false, ColorAt(i / 4.0f, Light));
		}
	}
	Graphics()->BlendNormal();
}

// calls Draw with the part of the world which is seen by a layer with this parallax, 0 stays with the screen
template<typename TDraw>
void CVisuals::DrawBackgroundLayer(vec2 Center, float Zoom, float Parallax, TDraw Draw)
{
	float Width, Height;
	Graphics()->CalcScreenParams(Graphics()->ScreenAspect(), 1.0f + (Zoom - 1.0f) * Parallax, &Width, &Height);
	const vec2 Size(Width, Height);
	const vec2 TopLeft = Center * Parallax - Size / 2.0f;
	Graphics()->MapScreen(CScreenRect(TopLeft, TopLeft + Size));
	CFxPainter Painter(Graphics(), m_GlowTexture, m_StarTexture);
	Draw(Painter, TopLeft, TopLeft + Size);
	Painter.Finish();
}

void CVisuals::RenderSkySalute(vec2 Center, float Zoom)
{
	const CScreenRect Previous = Graphics()->GetScreen();
	const float Time = (float)std::fmod(Client()->LocalTime(), 10000.0);
	const float Amount = g_Config.m_ClFxXmasAmount / 100.0f;
	DrawBackgroundLayer(Center, Zoom, 0.35f, [&](CFxPainter &P, vec2 TopLeft, vec2 BottomRight) { FxShapes::SkySalute(P, TopLeft, BottomRight, Time, Amount); });
	Graphics()->MapScreen(Previous);
}

void CVisuals::CheckOwnTee()
{
	const int LocalId = GameClient()->m_Snap.m_LocalClientId;
	if(LocalId == m_LastOwnId)
		return;
	// you swapped with the dummy: what hangs on the old tee does not fly over to the new one
	m_LastOwnId = LocalId;
	m_vEchoes.clear();
	m_vSparkles.clear();
	if(LocalId >= 0)
		m_LastEchoPos = GameClient()->m_aClients[LocalId].m_RenderPos;
	m_CapeSway = m_CapeLift = m_ScarfSway = 0.0f;
	m_HatInitialized = false;
	m_JumpedInitialized = false;
	m_WasInAir = false;
	m_FallSpeed = 0.0f;
}

void CVisuals::RenderCape(vec2 Position, float TeeSize, float Alpha, vec2 LookDir, vec2 Vel, bool InAir)
{
	CheckOwnTee();
	const int Type = g_Config.m_ClVisualsCape;
	if(Type == FxShapes::CAPE_OFF)
		return;
	const float DeltaTime = std::min(Client()->RenderFrameTime(), 0.05f);

	// the cape streams out behind the movement and flies up when falling
	const float TargetSway = std::clamp(-Vel.x / 11.0f, -1.0f, 1.0f);
	m_CapeSway += (TargetSway - m_CapeSway) * std::min(1.0f, DeltaTime * 3.5f);
	const float TargetLift = InAir ? std::clamp(Vel.y / 16.0f, 0.0f, 1.0f) : 0.0f;
	m_CapeLift += (TargetLift - m_CapeLift) * std::min(1.0f, DeltaTime * 3.0f);

	const float Fly = std::max(std::fabs(m_CapeSway), m_CapeLift);
	m_CapePhase = std::fmod(m_CapePhase + DeltaTime * (1.8f + 2.6f * Fly), 2.0f * pi);
	// the cloth falls to the back of the tee. The mouse moves in jumps, the cloth does not, and aiming
	// straight up or down does not turn it around.
	if(std::fabs(LookDir.x) > 0.2f)
		m_CapeFacing = LookDir.x > 0.0f ? 1.0f : -1.0f;
	m_CapeLook += (m_CapeFacing - m_CapeLook) * std::min(1.0f, DeltaTime * 4.0f);

	// anchored to the position and not to the body, the walking animation would shake it
	const FxShapes::SCape Cape{Type, Position + vec2(0.0f, -4.0f), Position.y + 14.0f, TeeSize, m_CapeLook, m_CapeSway, m_CapeLift, (float)std::fmod(Client()->LocalTime(), 10000.0), Alpha, m_CapePhase};
	CFxPainter Painter(Graphics(), m_GlowTexture, m_StarTexture);
	FxShapes::Cape(Painter, Cape);
	Painter.Finish();
}

void CVisuals::RenderBehindTee()
{
	CheckOwnTee();
	const float DeltaTime = std::min(Client()->RenderFrameTime(), 0.05f);

	// echoes get older (they are drawn by the player renderer before the tee)
	if(!g_Config.m_ClVisualsEcho)
		m_vEchoes.clear();
	// removed in place, the order from old to new has to stay
	size_t NumAlive = 0;
	for(size_t i = 0; i < m_vEchoes.size(); i++)
	{
		m_vEchoes[i].m_Life -= DeltaTime;
		if(m_vEchoes[i].m_Life > 0.0f)
			m_vEchoes[NumAlive++] = m_vEchoes[i];
	}
	m_vEchoes.resize(NumAlive);

	Graphics()->BlendAdditive();

	// sparkle trail and dust puffs, drawn behind the tee
	StepGlows(m_vSparkles, DeltaTime);
	Graphics()->BlendNormal();
}

void CVisuals::UpdateHat(vec2 LookDir, vec2 Vel, float DeltaTime)
{
	if(!m_HatInitialized)
	{
		m_HatInitialized = true;
		m_SmoothVel = Vel;
		m_LastVel = Vel;
		m_HatFlip = m_HatFlipTarget = LookDir.x < 0.0f ? -1.0f : 1.0f;
		m_HatAngle = m_HatAngleSpeed = m_HatBob = m_HatBobSpeed = 0.0f;
	}
	if(DeltaTime <= 0.0f)
		return;

	// the hat turns to the side the tee is looking at (with some hysteresis around the middle)
	if(LookDir.x > 0.2f)
		m_HatFlipTarget = 1.0f;
	else if(LookDir.x < -0.2f)
		m_HatFlipTarget = -1.0f;
	m_HatFlip += (m_HatFlipTarget - m_HatFlip) * (1.0f - std::exp(-DeltaTime * 9.0f));

	// the velocity is filtered so the hat does not shake, the acceleration makes it swing by inertia
	m_SmoothVel += (Vel - m_SmoothVel) * (1.0f - std::exp(-DeltaTime * 14.0f));
	vec2 Accel = (m_SmoothVel - m_LastVel) / DeltaTime;
	m_LastVel = m_SmoothVel;
	Accel.x = std::clamp(Accel.x, -150.0f, 150.0f);
	Accel.y = std::clamp(Accel.y, -150.0f, 150.0f);

	const float TargetAngle = std::clamp(-m_SmoothVel.x * 0.03f, -0.45f, 0.45f) + std::sin(Client()->LocalTime() * 1.6f) * 0.02f;
	const float TargetBob = std::clamp(-m_SmoothVel.y * 0.005f, -0.05f, 0.05f);

	// soft damped springs, integrated in small steps so they stay stable at any frame rate
	const int Steps = std::clamp((int)std::ceil(DeltaTime / (1.0f / 120.0f)), 1, 12);
	const float Step = DeltaTime / Steps;
	for(int i = 0; i < Steps; i++)
	{
		const float AngleAccel = 60.0f * (TargetAngle - m_HatAngle) - 9.0f * m_HatAngleSpeed - Accel.x * 0.03f;
		m_HatAngleSpeed += AngleAccel * Step;
		m_HatAngle += m_HatAngleSpeed * Step;
		const float BobAccel = 80.0f * (TargetBob - m_HatBob) - 10.0f * m_HatBobSpeed - Accel.y * 0.0006f;
		m_HatBobSpeed += BobAccel * Step;
		m_HatBob += m_HatBobSpeed * Step;
	}
	m_HatAngle = std::clamp(m_HatAngle, -0.7f, 0.7f);
	m_HatBob = std::clamp(m_HatBob, -0.08f, 0.08f);
}

void CVisuals::RenderTeeAccessories(vec2 Position, vec2 BodyPos, float TeeSize, float Alpha, vec2 LookDir, vec2 Vel, bool InAir, int Jumped, ColorRGBA TeeColor)
{
	const float Time = Client()->LocalTime();
	const float DeltaTime = std::min(Client()->RenderFrameTime(), 0.05f);
	const vec2 Feet = Position + vec2(0.0f, 14.0f);
	const ColorRGBA RingColor = Lighten(TeeColor, 0.5f);

	m_TeePos = Position;
	m_TeePosTime = Time;
	m_SmoothSpeed += (length(Vel) - m_SmoothSpeed) * std::min(1.0f, DeltaTime * 8.0f);

	if(g_Config.m_ClVisualsMask)
	{
		CFxPainter Painter(Graphics(), m_GlowTexture, m_StarTexture);
		FxShapes::Mask(Painter, g_Config.m_ClVisualsCape, BodyPos, TeeSize, LookDir, (float)std::fmod(Time, 1000.0f), Alpha);
		Painter.Finish();
	}

	// landing: snow flies up from the ground
	if(InAir)
		m_FallSpeed = m_WasInAir ? std::max(m_FallSpeed, Vel.y) : 0.0f;
	else if(m_WasInAir)
	{
		const float Strength = std::clamp(m_FallSpeed / 14.0f, 0.3f, 1.4f);
		if(g_Config.m_ClVisualsSnowLanding && m_FallSpeed > 3.5f)
			SpawnBurst(Feet, vec2(0.0f, -1.0f), 1.3f, (int)(6 + 14 * Strength), 40.0f + 40.0f * Strength, 90.0f + 90.0f * Strength);
		m_FallSpeed = 0.0f;
	}
	m_WasInAir = InAir;

	// jump rings: exactly when the game says that a jump happened, no cooldown
	if(m_JumpedInitialized && g_Config.m_ClVisualsJumpRings && (Jumped & ~m_LastJumped) != 0)
		SpawnRing(Feet, 40.0f, RingColor);
	m_LastJumped = Jumped;
	m_JumpedInitialized = true;

	// sparkle trail
	if(g_Config.m_ClVisualsTrail)
	{
		m_TrailAccumulator += DeltaTime * std::clamp(length(Vel) * 8.0f, 0.0f, 70.0f);
		while(m_TrailAccumulator >= 1.0f)
		{
			m_TrailAccumulator -= 1.0f;
			if(m_vSparkles.size() >= MAX_SPARKLES)
				break;
			CSparkle Sparkle;
			Sparkle.m_Pos = BodyPos + vec2(random_float(-0.25f, 0.25f), random_float(-0.25f, 0.25f)) * TeeSize;
			Sparkle.m_Vel = vec2(random_float(-12.0f, 12.0f), random_float(-22.0f, 4.0f));
			Sparkle.m_MaxLife = random_float(0.5f, 0.9f);
			Sparkle.m_Life = Sparkle.m_MaxLife;
			Sparkle.m_Size = random_float(0.22f, 0.42f) * TeeSize;
			Sparkle.m_Grow = -0.6f;
			Sparkle.m_AlphaScale = 0.8f;
			Sparkle.m_Color = Rainbow(random_float(0.0f, 0.12f));
			m_vSparkles.push_back(Sparkle);
		}
	}
	else
		m_TrailAccumulator = 0.0f;

	// dust puffs while running on the ground
	if(g_Config.m_ClVisualsDust && !InAir && std::abs(Vel.x) > 3.0f)
	{
		m_DustAccumulator += DeltaTime * 28.0f;
		while(m_DustAccumulator >= 1.0f)
		{
			m_DustAccumulator -= 1.0f;
			if(m_vSparkles.size() >= MAX_SPARKLES)
				break;
			CSparkle Puff;
			Puff.m_Pos = Feet + vec2(random_float(-0.2f, 0.2f) * TeeSize, random_float(-2.0f, 2.0f));
			Puff.m_Vel = vec2(-(Vel.x > 0.0f ? 1.0f : -1.0f) * random_float(5.0f, 25.0f), random_float(-18.0f, -4.0f));
			Puff.m_MaxLife = random_float(0.4f, 0.7f);
			Puff.m_Life = Puff.m_MaxLife;
			Puff.m_Size = random_float(0.25f, 0.45f) * TeeSize;
			Puff.m_Grow = 1.0f;
			Puff.m_AlphaScale = 0.35f;
			Puff.m_Color = Lighten(TeeColor, 0.75f);
			m_vSparkles.push_back(Puff);
		}
	}
	else
		m_DustAccumulator = 0.0f;

	// echoes: copies of the tee stay where it was, one every few units of travel
	if(g_Config.m_ClVisualsEcho)
	{
		const float Gap = (float)g_Config.m_ClVisualsEchoGap;
		const float Travelled = distance(Position, m_LastEchoPos);
		if(Travelled > 320.0f)
		{
			// teleported or respawned
			m_vEchoes.clear();
			m_LastEchoPos = Position;
		}
		else if(Travelled >= Gap)
		{
			const vec2 Start = m_LastEchoPos;
			const vec2 Dir = (Position - Start) / Travelled;
			for(float Step = Gap; Step <= Travelled; Step += Gap)
			{
				const int MaxCount = std::min((int)MAX_ECHOES, g_Config.m_ClVisualsEchoCount);
				while((int)m_vEchoes.size() >= MaxCount)
					m_vEchoes.erase(m_vEchoes.begin());
				CEcho Echo;
				Echo.m_Pos = Start + Dir * Step;
				Echo.m_MaxLife = 0.5f;
				Echo.m_Life = Echo.m_MaxLife;
				m_vEchoes.push_back(Echo);
				m_LastEchoPos = Echo.m_Pos;
			}
		}
	}
	else
		m_LastEchoPos = Position;

	if(g_Config.m_ClVisualsScarf)
	{
		m_ScarfSway += (std::clamp(-Vel.x / 11.0f, -1.0f, 1.0f) - m_ScarfSway) * std::min(1.0f, DeltaTime * 3.5f);
		// standing it hangs on the side which the tee is not looking at
		const float Sway = std::fabs(m_ScarfSway) > 0.05f ? m_ScarfSway : (LookDir.x >= 0.0f ? -0.05f : 0.05f);
		CFxPainter Painter(Graphics(), m_GlowTexture, m_StarTexture);
		WinterScene::Scarf(Painter, BodyPos, TeeSize, Sway, (float)std::fmod(Time, 10000.0f), color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClVisualsScarfColor)), Alpha);
		Painter.Finish();
	}

	const bool Hat = g_Config.m_ClVisualsWinterHat;
	if(!Hat)
		m_HatInitialized = false;

	if(Hat)
	{
		UpdateHat(LookDir, Vel, DeltaTime);

		// the other hats are drawn from shapes, they swing and turn like the santa hat
		if(g_Config.m_ClVisualsHatType != WinterScene::HAT_SANTA)
		{
			const float Size = TeeSize * g_Config.m_ClVisualsWinterHatScale / 100.0f;
			const vec2 Head = BodyPos + vec2(0.0f, (-0.24f + m_HatBob) * TeeSize + 0.24f * Size);
			const float Flip = (m_HatFlip < 0.0f ? -1.0f : 1.0f) * std::max(std::abs(m_HatFlip), 0.08f);
			CFxPainter Painter(Graphics(), m_GlowTexture, m_StarTexture);
			WinterScene::Hat(Painter, g_Config.m_ClVisualsHatType, Head, Size, Flip, m_HatAngle, (float)std::fmod(Time, 10000.0f), Alpha);
			Painter.Finish();
			return;
		}

		// rotate the hat around its pivot on the head
		const vec2 Pivot(0.0f, HAT_PIVOT_Y);
		const float HatScale = g_Config.m_ClVisualsWinterHatScale / 100.0f;
		const vec2 Offset(HAT_CENTER_X * m_HatFlip, HAT_CENTER_Y - HAT_PIVOT_Y);
		const float SinAngle = std::sin(m_HatAngle);
		const float CosAngle = std::cos(m_HatAngle);
		const vec2 Rotated(Offset.x * CosAngle - Offset.y * SinAngle, Offset.x * SinAngle + Offset.y * CosAngle);
		const vec2 Center = BodyPos + (Pivot + Rotated * HatScale + vec2(0.0f, m_HatBob)) * TeeSize;
		// while turning around the hat gets thin for a moment, and it squashes a little when bouncing
		const float WidthScale = std::max(std::abs(m_HatFlip), 0.08f);
		const float HeightScale = 1.0f - m_HatBob * 1.2f;
		DrawSprite(m_HatTexture, Center, HAT_WIDTH * WidthScale * TeeSize * HatScale, HAT_WIDTH * HAT_ASPECT * HeightScale * TeeSize * HatScale, m_HatAngle, m_HatFlip < 0.0f, ColorRGBA(1.0f, 1.0f, 1.0f, Alpha));
	}
}

void CVisuals::InitFlakes()
{
	for(CFlake &Flake : m_aFlakes)
	{
		Flake.m_Base = vec2(random_float(0.0f, SNOW_TILE_WIDTH), random_float(0.0f, SNOW_TILE_HEIGHT));
		Flake.m_FallSpeed = random_float(30.0f, 60.0f);
		Flake.m_DriftSpeed = random_float(12.0f, 30.0f); // positive: from left to right
		Flake.m_Size = random_float(1.6f, 4.4f);
		Flake.m_Alpha = random_float(0.30f, 0.70f);
		Flake.m_Angle = random_float(0.0f, 2.0f * pi);
		Flake.m_Spin = random_float(-1.0f, 1.0f);
		Flake.m_SwayPhase = random_float(0.0f, 2.0f * pi);
		Flake.m_SwayFrequency = random_float(0.5f, 1.5f);
		Flake.m_Type = std::min((int)(random_float() * 3.0f), 2);
	}
	for(CFlake &Petal : m_aPetals)
	{
		Petal.m_Base = vec2(random_float(0.0f, PETAL_TILE_WIDTH), random_float(0.0f, PETAL_TILE_HEIGHT));
		Petal.m_FallSpeed = random_float(20.0f, 40.0f);
		Petal.m_DriftSpeed = random_float(10.0f, 35.0f);
		Petal.m_Size = random_float(3.0f, 5.5f);
		Petal.m_Alpha = random_float(0.6f, 0.9f);
		Petal.m_Angle = random_float(0.0f, 2.0f * pi);
		Petal.m_Spin = random_float(-1.5f, 1.5f);
		Petal.m_SwayPhase = random_float(0.0f, 2.0f * pi);
		Petal.m_SwayFrequency = random_float(0.6f, 1.6f);
		Petal.m_Type = 0;
	}
	for(CFlake &Bubble : m_aBubbles)
	{
		Bubble.m_Base = vec2(random_float(0.0f, BUBBLE_TILE_WIDTH), random_float(0.0f, BUBBLE_TILE_HEIGHT));
		Bubble.m_FallSpeed = random_float(15.0f, 35.0f); // rise speed
		Bubble.m_DriftSpeed = 0.0f;
		Bubble.m_Size = random_float(6.0f, 16.0f);
		Bubble.m_Alpha = random_float(0.35f, 0.65f);
		Bubble.m_Angle = 0.0f;
		Bubble.m_Spin = 0.0f;
		Bubble.m_SwayPhase = random_float(0.0f, 2.0f * pi);
		Bubble.m_SwayFrequency = random_float(0.4f, 1.1f);
		Bubble.m_Type = 0;
	}
	for(CFirefly &Firefly : m_aFireflies)
	{
		Firefly.m_Base = vec2(random_float(0.0f, FIREFLY_TILE_WIDTH), random_float(0.0f, FIREFLY_TILE_HEIGHT));
		Firefly.m_Amp = vec2(random_float(25.0f, 70.0f), random_float(20.0f, 55.0f));
		Firefly.m_Freq = vec2(random_float(0.15f, 0.5f), random_float(0.15f, 0.5f));
		Firefly.m_Phase = vec2(random_float(0.0f, 2.0f * pi), random_float(0.0f, 2.0f * pi));
		Firefly.m_Size = random_float(11.0f, 20.0f);
		Firefly.m_TwinkleFreq = random_float(0.8f, 2.0f);
		Firefly.m_TwinklePhase = random_float(0.0f, 2.0f * pi);
		Firefly.m_Type = std::min((int)(random_float() * 3.0f), 2);
		if(Firefly.m_Type == 1)
		{
			// big and slow, warm orange
			Firefly.m_Size *= 1.35f;
			Firefly.m_TwinkleFreq *= 0.5f;
			Firefly.m_Freq *= 0.6f;
		}
		else if(Firefly.m_Type == 2)
		{
			// small, fast and cold blue
			Firefly.m_Size *= 0.7f;
			Firefly.m_TwinkleFreq *= 1.8f;
			Firefly.m_Amp *= 1.5f;
		}
	}
	for(CStar &Star : m_aStars)
	{
		Star.m_Base = vec2(random_float(0.0f, STAR_TILE_WIDTH), random_float(0.0f, STAR_TILE_HEIGHT));
		Star.m_Size = random_float(14.0f, 34.0f);
		Star.m_TwinkleFreq = random_float(0.5f, 1.8f);
		Star.m_TwinklePhase = random_float(0.0f, 2.0f * pi);
		Star.m_Spin = random_float(-0.3f, 0.3f);
		Star.m_Type = std::min((int)(random_float() * 4.0f), 3);
	}
	m_FlakesInitialized = true;
}

void CVisuals::DrawFlake(vec2 Center, float Size, float Angle, int Type) const
{
	if(Size < 2.0f)
	{
		// small flakes are simple dots
		Graphics()->DrawCircle(Center.x, Center.y, Size * 0.6f, 8);
		return;
	}

	const auto DrawBar = [&](vec2 BarCenter, vec2 Dir, float HalfLength, float HalfWidth) {
		const vec2 Perp = vec2(-Dir.y, Dir.x);
		const IGraphics::CFreeformItem Item(
			BarCenter - Dir * HalfLength - Perp * HalfWidth,
			BarCenter + Dir * HalfLength - Perp * HalfWidth,
			BarCenter - Dir * HalfLength + Perp * HalfWidth,
			BarCenter + Dir * HalfLength + Perp * HalfWidth);
		Graphics()->QuadsDrawFreeform(&Item, 1);
	};

	if(Type == 1)
	{
		// thin eight-armed star
		const float Radius = Size * 1.4f;
		for(int Arm = 0; Arm < 4; Arm++)
		{
			const float ArmAngle = Angle + Arm * pi / 4.0f;
			DrawBar(Center, vec2(std::cos(ArmAngle), std::sin(ArmAngle)), Radius, Radius * 0.07f);
		}
		return;
	}

	// six-armed star made of three crossed bars
	const float Radius = Size * 1.3f;
	for(int Arm = 0; Arm < 3; Arm++)
	{
		const float ArmAngle = Angle + Arm * pi / 3.0f;
		DrawBar(Center, vec2(std::cos(ArmAngle), std::sin(ArmAngle)), Radius, Radius * (Type == 2 ? 0.09f : 0.12f));
	}
	if(Type == 2)
	{
		// crystal: every arm has two small side branches
		for(int Arm = 0; Arm < 6; Arm++)
		{
			const float ArmAngle = Angle + Arm * pi / 3.0f;
			const vec2 Dir(std::cos(ArmAngle), std::sin(ArmAngle));
			const vec2 BranchBase = Center + Dir * Radius * 0.6f;
			for(int Side = -1; Side <= 1; Side += 2)
			{
				const float BranchAngle = ArmAngle + Side * pi / 3.0f;
				const vec2 BranchDir(std::cos(BranchAngle), std::sin(BranchAngle));
				DrawBar(BranchBase + BranchDir * Radius * 0.17f, BranchDir, Radius * 0.17f, Radius * 0.07f);
			}
		}
	}
}

bool CVisuals::ShouldShimmer(int ClientId) const
{
	if(!g_Config.m_ClVisualsNameShimmer || ClientId < 0 || ClientId >= MAX_CLIENTS)
		return false;
	const int Mode = g_Config.m_ClVisualsNameMode;
	if(Mode == 0 || ClientId == GameClient()->m_Snap.m_LocalClientId)
		return true;
	if(Mode == 1)
		return false;
	// list of names separated by commas
	const char *pName = GameClient()->m_aClients[ClientId].m_aName;
	const char *pList = g_Config.m_ClVisualsNameList;
	while(*pList)
	{
		while(*pList == ',' || *pList == ' ')
			pList++;
		const char *pEnd = pList;
		while(*pEnd && *pEnd != ',')
			pEnd++;
		const char *pTrim = pEnd;
		while(pTrim > pList && pTrim[-1] == ' ')
			pTrim--;
		const int Length = (int)(pTrim - pList);
		if(Length > 0 && Length == str_length(pName) && str_comp_nocase_num(pName, pList, Length) == 0)
			return true;
		pList = pEnd;
	}
	return false;
}

ColorRGBA CVisuals::NameShimmerColor(int CharIndex) const
{
	// the chosen colors flow through the name from left to right
	const ColorRGBA aColors[3] = {
		color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClVisualsNameColor1)),
		color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClVisualsNameColor2)),
		color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClVisualsNameColor3)),
	};
	const double Phase = CharIndex * 0.1 - Client()->LocalTime() * g_Config.m_ClVisualsNameSpeed * 0.1;
	const float Position = (float)(Phase - std::floor(Phase)) * 3.0f;
	const int Index = std::min((int)Position, 2);
	float Blend = Position - Index;
	Blend = Blend * Blend * (3.0f - 2.0f * Blend);
	const ColorRGBA &From = aColors[Index];
	const ColorRGBA &To = aColors[(Index + 1) % 3];
	return ColorRGBA(From.r + (To.r - From.r) * Blend, From.g + (To.g - From.g) * Blend, From.b + (To.b - From.b) * Blend, 1.0f);
}

// Три эффекта скорости: линии, свечение по краям и шкала. Скорость считается по смещению своей тишки на экране.
void CVisuals::RenderSpeedFx(float DeltaTime, double Time)
{
	const bool Lines = g_Config.m_ClVisualsSpeedLines, Vignette = g_Config.m_ClVisualsSpeedVignette, Meter = g_Config.m_ClVisualsSpeedMeter;
	const auto &Snap = GameClient()->m_Snap;
	if((!Lines && !Vignette && !Meter) || Snap.m_LocalClientId < 0 || !Snap.m_pLocalCharacter || Snap.m_SpecInfo.m_Active || DeltaTime <= 0.0f)
	{
		m_SfxHave = false;
		m_SfxSpeed = 0.0f;
		m_SfxPower = 0.0f;
		return;
	}
	const vec2 Pos = GameClient()->m_aClients[Snap.m_LocalClientId].m_RenderPos;
	if(m_SfxHave)
	{
		const float Dist = distance(Pos, m_SfxPos);
		if(Dist < 600.0f) // большой скачок — телепорт, его пропускаем
			m_SfxSpeed += (Dist / DeltaTime - m_SfxSpeed) * std::min(1.0f, DeltaTime * 10.0f);
	}
	m_SfxPos = Pos;
	m_SfxHave = true;
	const float Target = std::clamp((m_SfxSpeed - 520.0f) / 1800.0f, 0.0f, 1.0f);
	m_SfxPower += (Target - m_SfxPower) * std::min(1.0f, DeltaTime * (Target > m_SfxPower ? 6.0f : 3.0f));
	const float P = m_SfxPower;

	const CScreenRect View = Graphics()->GetScreen();
	const vec2 Size = View.Size();
	const vec2 Center = (View.m_TopLeft + View.m_BottomRight) * 0.5f;
	// the colors of the client: violet, then pink, then gold when very fast
	const ColorRGBA Calm = FxShapes::Rgb(132, 92, 255), Quick = FxShapes::Rgb(255, 84, 190), Hot = FxShapes::Rgb(255, 196, 70);
	const auto Heat = [&](float t) { return t < 0.5f ? FxShapes::MixColor(Calm, Quick, t * 2.0f) : FxShapes::MixColor(Quick, Hot, (t - 0.5f) * 2.0f); };
	const ColorRGBA Tint = Heat(P);
	const float Unit = Size.y / 600.0f;
	CFxPainter Painter(Graphics(), m_GlowTexture, m_StarTexture);

	if(Vignette && P > 0.02f)
	{
		// soft light from the edges: two layers, so it fades out without a visible border
		Painter.Additive(true);
		for(int Layer = 0; Layer < 2; Layer++)
		{
			const float Thick = Size.y * (Layer ? 0.08f : 0.2f) * (0.5f + 0.5f * P);
			const ColorRGBA On = FxShapes::Solid(Tint, (Layer ? 0.3f : 0.24f) * P), Off = FxShapes::Solid(Tint, 0.0f);
			const vec2 A = View.m_TopLeft, B = View.m_BottomRight;
			Painter.Quad(A, vec2(B.x, A.y), A + vec2(Thick, Thick), vec2(B.x - Thick, A.y + Thick), On, On, Off, Off);
			Painter.Quad(vec2(A.x + Thick, B.y - Thick), B - vec2(Thick, Thick), vec2(A.x, B.y), B, Off, Off, On, On);
			Painter.Quad(A, A + vec2(Thick, Thick), vec2(A.x, B.y), vec2(A.x + Thick, B.y - Thick), On, Off, On, Off);
			Painter.Quad(vec2(B.x - Thick, A.y + Thick), vec2(B.x, A.y), B - vec2(Thick, Thick), B, Off, On, Off, On);
		}
		Painter.Additive(false);
	}

	if(Lines && P > 0.04f)
	{
		// streaks of light which fly past, each one with a bright head
		Painter.Additive(true);
		constexpr int COUNT = 34;
		for(int i = 0; i < COUNT; i++)
		{
			const float Seed = std::fmod(i * 0.6180339f, 1.0f);
			const float Rate = 1.2f + 1.4f * std::fmod(Seed * 7.13f, 1.0f);
			const float Phase = (float)std::fmod(Time * Rate + Seed * 5.0f, 1.0);
			const float Angle = std::fmod(i * 0.381966f, 1.0f) * 2.0f * pi;
			const vec2 Radius = vec2(std::cos(Angle) * Size.x, std::sin(Angle) * Size.y) * 0.5f;
			const float R0 = 0.5f + 0.6f * Phase;
			const vec2 Tail = Center + Radius * R0;
			const vec2 Head = Center + Radius * (R0 + 0.06f + 0.17f * P);
			const float Fade = P * std::sin(Phase * pi);
			const ColorRGBA Color = i % 3 == 0 ? Heat(std::min(1.0f, P + 0.3f)) : Tint;
			FxShapes::Line(Painter, Tail, Head, 0.5f, 7.0f * Unit, FxShapes::Solid(Color, 0.0f), FxShapes::Solid(Color, 0.35f * Fade));
			FxShapes::Line(Painter, Tail, Head, 0.2f, 1.8f * Unit, FxShapes::Solid(Color, 0.0f), ColorRGBA(1.0f, 1.0f, 1.0f, 0.75f * Fade));
			Painter.Glow(Head, 18.0f * Unit, FxShapes::Solid(Color, 0.6f * Fade));
		}
		Painter.Additive(false);
	}

	// the meter: an arc over the number, in the violet of the client
	m_SfxPeak = std::max(m_SfxSpeed, m_SfxPeak - 500.0f * DeltaTime);
	constexpr float FULL = 2400.0f; // px/s
	constexpr float FROM = 1.08f * pi, TO = 1.92f * pi;
	const float Speed = m_SfxSpeed / 32.0f;
	const float Fill = std::clamp(m_SfxSpeed / FULL, 0.0f, 1.0f);
	const float Radius = 62.0f * Unit;
	const vec2 Middle(Center.x, View.m_BottomRight.y - 6.0f * Unit);
	if(Meter)
	{
		const auto At = [&](float t, float R) {
			const float Angle = FROM + (TO - FROM) * t;
			return Middle + vec2(std::cos(Angle), std::sin(Angle)) * R;
		};
		// a band along the arc from 0 to End with round ends, its color follows the place
		const auto Band = [&](float End, float Width, const auto &Color) {
			constexpr int PARTS = 40;
			for(int i = 0; i < PARTS; i++)
			{
				const float T0 = End * i / PARTS, T1 = End * (i + 1) / PARTS;
				Painter.Quad(At(T0, Radius + Width / 2.0f), At(T1, Radius + Width / 2.0f), At(T0, Radius - Width / 2.0f), At(T1, Radius - Width / 2.0f), Color(T0), Color(T1), Color(T0), Color(T1));
			}
			Painter.Disc(At(0.0f, Radius), Width / 2.0f, Color(0.0f));
			Painter.Disc(At(End, Radius), Width / 2.0f, Color(End));
		};
		Band(1.0f, 15.0f * Unit, [](float) { return FxShapes::Rgb(96, 52, 148, 0.75f); });
		Band(1.0f, 11.5f * Unit, [](float) { return FxShapes::Rgb(18, 8, 32, 0.95f); });
		for(int i = 1; i < 12; i++)
		{
			const float t = i / 12.0f;
			FxShapes::Line(Painter, At(t, Radius - 3.0f * Unit), At(t, Radius + 3.0f * Unit), 1.0f * Unit, 1.0f * Unit, FxShapes::Rgb(150, 120, 190, 0.45f), FxShapes::Rgb(150, 120, 190, 0.45f));
		}
		if(Fill > 0.005f)
		{
			Band(Fill, 7.0f * Unit, [&](float t) { return Heat(t); });
			const vec2 Tip = At(Fill, Radius);
			Painter.Disc(Tip, 6.0f * Unit, ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f));
			Painter.Disc(Tip, 3.4f * Unit, Heat(Fill));
			Painter.Additive(true);
			Painter.Glow(Tip, 34.0f * Unit, FxShapes::Solid(Heat(Fill), 0.85f));
			Painter.Additive(false);
		}
		// the fastest of the last seconds
		const float Peak = std::clamp(m_SfxPeak / FULL, 0.0f, 1.0f);
		if(Peak > Fill + 0.02f)
			FxShapes::Line(Painter, At(Peak, Radius - 8.0f * Unit), At(Peak, Radius + 8.0f * Unit), 2.2f * Unit, 2.2f * Unit, ColorRGBA(1.0f, 1.0f, 1.0f, 0.8f), ColorRGBA(1.0f, 1.0f, 1.0f, 0.8f));
	}
	Painter.Finish();

	if(Meter)
	{
		char aBuf[16];
		str_format(aBuf, sizeof(aBuf), "%.1f", Speed);
		const float FontSize = 21.0f * Unit, Small = 9.0f * Unit;
		const float TextW = TextRender()->TextWidth(FontSize, aBuf);
		const float UnitW = TextRender()->TextWidth(Small, "бл/с");
		const ColorRGBA Number = FxShapes::MixColor(Heat(Fill), ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f), 0.65f);
		TextRender()->TextOutlineColor(0.12f, 0.04f, 0.22f, 0.9f);
		TextRender()->TextColor(Number.r, Number.g, Number.b, 1.0f);
		TextRender()->Text(Center.x - TextW / 2.0f, Middle.y - 42.0f * Unit, FontSize, aBuf);
		TextRender()->TextColor(0.74f, 0.62f, 0.92f, 0.9f);
		TextRender()->Text(Center.x - UnitW / 2.0f, Middle.y - 17.0f * Unit, Small, "бл/с");
		TextRender()->TextColor(TextRender()->DefaultTextColor());
		TextRender()->TextOutlineColor(TextRender()->DefaultTextOutlineColor());
	}
}

// Линейка блоков: клавиша (команда ruler) ставит начало, затем конец, затем сбрасывает. Выделенные блоки подсвечиваются зелёным.
void CVisuals::OnConsoleInit()
{
	Console()->Register("ruler", "", CFGFLAG_CLIENT, ConRuler, this, "Ruler: 1st call sets the start, 2nd the end, 3rd clears");
}

void CVisuals::ConRuler(IConsole::IResult *pResult, void *pUserData)
{
	CVisuals *pSelf = static_cast<CVisuals *>(pUserData);
	if(!g_Config.m_ClVisualsRuler)
		return;
	const vec2 Target = pSelf->GameClient()->m_Controls.m_aTargetPos[g_Config.m_ClDummy];
	const ivec2 Tile((int)std::floor(Target.x / 32.0f), (int)std::floor(Target.y / 32.0f));
	if(pSelf->m_RulerStage == 0)
	{
		pSelf->m_RulerA = Tile;
		pSelf->m_RulerStage = 1;
	}
	else if(pSelf->m_RulerStage == 1)
	{
		pSelf->m_RulerB = Tile;
		pSelf->m_RulerStage = 2;
	}
	else
		pSelf->m_RulerStage = 0;
}

void CVisuals::RenderRuler()
{
	if(!g_Config.m_ClVisualsRuler)
	{
		m_RulerStage = 0;
		return;
	}
	if(GameClient()->m_Snap.m_LocalClientId < 0)
		return;
	const vec2 Target = GameClient()->m_Controls.m_aTargetPos[g_Config.m_ClDummy];
	const ivec2 Cursor((int)std::floor(Target.x / 32.0f), (int)std::floor(Target.y / 32.0f));
	ivec2 A = m_RulerStage == 0 ? Cursor : m_RulerA;
	ivec2 B = m_RulerStage == 2 ? m_RulerB : Cursor;
	const int X0 = std::min(A.x, B.x), X1 = std::max(A.x, B.x), Y0 = std::min(A.y, B.y), Y1 = std::max(A.y, B.y);
	const int W = X1 - X0 + 1, H = Y1 - Y0 + 1;

	Graphics()->TextureClear();
	Graphics()->QuadsBegin();
	const float Pulse = 0.5f + 0.5f * std::sin((float)Client()->LocalTime() * 3.0f);
	if(W * H <= 3000)
	{
		for(int y = Y0; y <= Y1; y++)
			for(int x = X0; x <= X1; x++)
			{
				const bool Edge = x == A.x && y == A.y;
				const bool EdgeB = x == B.x && y == B.y;
				Graphics()->SetColor(0.15f, 1.0f, 0.35f, (Edge || EdgeB) ? 0.50f + 0.15f * Pulse : 0.22f);
				const IGraphics::CQuadItem Item(x * 32.0f + 1.0f, y * 32.0f + 1.0f, 30.0f, 30.0f);
				Graphics()->QuadsDrawTL(&Item, 1);
			}
	}
	else
	{
		Graphics()->SetColor(0.15f, 1.0f, 0.35f, 0.2f);
		const IGraphics::CQuadItem Item(X0 * 32.0f, Y0 * 32.0f, W * 32.0f, H * 32.0f);
		Graphics()->QuadsDrawTL(&Item, 1);
	}
	// рамка
	Graphics()->SetColor(0.25f, 1.0f, 0.45f, 0.95f);
	const float Th = 1.5f;
	const IGraphics::CQuadItem aEdges[4] = {
		IGraphics::CQuadItem(X0 * 32.0f, Y0 * 32.0f - Th, W * 32.0f, Th * 2.0f),
		IGraphics::CQuadItem(X0 * 32.0f, (Y1 + 1) * 32.0f - Th, W * 32.0f, Th * 2.0f),
		IGraphics::CQuadItem(X0 * 32.0f - Th, Y0 * 32.0f, Th * 2.0f, H * 32.0f),
		IGraphics::CQuadItem((X1 + 1) * 32.0f - Th, Y0 * 32.0f, Th * 2.0f, H * 32.0f)};
	Graphics()->QuadsDrawTL(aEdges, 4);
	Graphics()->QuadsEnd();

	char aBuf[64];
	str_format(aBuf, sizeof(aBuf), "%d x %d блоков", W, H);
	const float Size = 16.0f;
	const float TextW = TextRender()->TextWidth(Size, aBuf, -1, -1.0f);
	TextRender()->TextColor(0.7f, 1.0f, 0.8f, 1.0f);
	TextRender()->TextOutlineColor(0.0f, 0.0f, 0.0f, 0.8f);
	TextRender()->Text((X0 + X1 + 1) * 16.0f - TextW / 2.0f, Y0 * 32.0f - Size - 6.0f, Size, aBuf, -1.0f);
	TextRender()->TextColor(TextRender()->DefaultTextColor());
	TextRender()->TextOutlineColor(TextRender()->DefaultTextOutlineColor());
	Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
}

void CVisuals::OnRender()
{
	const int State = Client()->State();
	if(State != IClient::STATE_ONLINE && State != IClient::STATE_DEMOPLAYBACK)
	{
		m_vBurstFlakes.clear();
		m_vFlashes.clear();
		m_vSparkles.clear();
		m_vRings.clear();
		m_vGlows.clear();
		m_vSouls.clear();
		m_vBlackHoles.clear();
		m_vPixelTees.clear();
		m_vPixelTees.clear();
		m_vMeteors.clear();
		m_vEchoes.clear();
		m_HavePrevTee = false;
		return;
	}

	UpdateAutoSkin(std::min(Client()->RenderFrameTime(), 0.1f));
	RenderSpeedFx(std::min(Client()->RenderFrameTime(), 0.1f), Client()->LocalTime());
	RenderRuler();
	RenderFrost();

	const bool Snow = g_Config.m_ClVisualsSnow;
	const bool Fireflies = g_Config.m_ClVisualsFireflies;
	const bool Petals = g_Config.m_ClVisualsPetals;
	const bool Bubbles = g_Config.m_ClVisualsBubbles;
	if(!Snow && !Fireflies && !Petals && !Bubbles && m_vPixelTees.empty() && m_vBurstFlakes.empty() && m_vFlashes.empty() && m_vRings.empty() && m_vGlows.empty() && m_vSouls.empty())
		return;

	// The game world is still mapped to the screen here, so everything below is drawn in world coordinates.
	// This makes the snow part of the map instead of being attached to the screen.
	const CScreenRect View = Graphics()->GetScreen();
	const float DeltaTime = std::min(Client()->RenderFrameTime(), 0.1f);
	const double Time = Client()->LocalTime();

	if(!m_FlakesInitialized)
		InitFlakes();

	Graphics()->TextureClear();
	Graphics()->QuadsBegin();

	if(Snow)
	{
		// The size grows when zooming out so the flakes stay visible; positions only depend on time,
		// so zooming does not move them.
		const float SizeScale = std::clamp(View.Size().y / 700.0f, 1.0f, 4.0f);
		const float Margin = 24.0f * SizeScale + 40.0f;
		const int NumFlakes = std::clamp(NUM_FLAKES / 2 * g_Config.m_ClSnowAmount / 100, 1, (int)NUM_FLAKES);
		const double Fall = Time * g_Config.m_ClSnowSpeed / 100.0;
		const double Wind = g_Config.m_ClSnowWind / 100.0;
		for(int FlakeIndex = 0; FlakeIndex < NumFlakes; FlakeIndex++)
		{
			const CFlake &Flake = m_aFlakes[FlakeIndex];
			const double X = Flake.m_Base.x + Flake.m_DriftSpeed * Wind * Time + std::sin(Flake.m_SwayPhase + Flake.m_SwayFrequency * Time) * 8.0;
			const double Y = Flake.m_Base.y + Flake.m_FallSpeed * Fall;
			const float PosX = (float)std::fmod(std::fmod(X, SNOW_TILE_WIDTH) + SNOW_TILE_WIDTH, (double)SNOW_TILE_WIDTH);
			const float PosY = (float)std::fmod(std::fmod(Y, SNOW_TILE_HEIGHT) + SNOW_TILE_HEIGHT, (double)SNOW_TILE_HEIGHT);
			const float Angle = Flake.m_Angle + (float)std::fmod(Flake.m_Spin * Time, 2.0 * pi);

			const int MinTileX = (int)std::ceil((View.m_TopLeft.x - Margin - PosX) / SNOW_TILE_WIDTH);
			const int MaxTileX = (int)std::floor((View.m_BottomRight.x + Margin - PosX) / SNOW_TILE_WIDTH);
			const int MinTileY = (int)std::ceil((View.m_TopLeft.y - Margin - PosY) / SNOW_TILE_HEIGHT);
			const int MaxTileY = (int)std::floor((View.m_BottomRight.y + Margin - PosY) / SNOW_TILE_HEIGHT);
			if((MaxTileX - MinTileX + 1) * (MaxTileY - MinTileY + 1) > 400)
				continue;

			for(int TileY = MinTileY; TileY <= MaxTileY; TileY++)
			{
				for(int TileX = MinTileX; TileX <= MaxTileX; TileX++)
				{
					// Every part of the map has its own weather: thicker or thinner snow, bigger or smaller
					// flakes and gusts. It changes smoothly with the place, so no flake jumps at a border.
					const vec2 Pos(PosX + TileX * SNOW_TILE_WIDTH, PosY + TileY * SNOW_TILE_HEIGHT);
					const float Thick = std::sin(Pos.x / 610.0f + 1.7f * std::sin(Pos.y / 830.0f)) * std::sin(Pos.y / 470.0f + FlakeIndex % 3);
					const float Alpha = Flake.m_Alpha * std::clamp(0.8f + Thick * 0.8f, 0.0f, 1.3f);
					if(Alpha <= 0.02f)
						continue;
					const float Big = 1.0f + 0.4f * std::sin(Pos.x / 930.0f - Pos.y / 720.0f);
					const vec2 Gust(std::sin(Pos.y / 260.0f + (float)std::fmod(Time * 0.35, 2.0 * pi)) * 26.0f * std::sin(Pos.x / 1270.0f), 0.0f);
					Graphics()->SetColor(1.0f, 1.0f, 1.0f, std::min(Alpha, 0.9f));
					DrawFlake(Pos + Gust, Flake.m_Size * SizeScale * Big * g_Config.m_ClSnowSize / 100.0f, Angle, Flake.m_Type);
				}
			}
		}
	}

	// calls Draw(position) for every copy of a tiled object that is inside the view
	const auto ForEachTile = [&](float PosX, float PosY, float TileWidth, float TileHeight, float Margin, const auto &Draw) {
		const int MinTileX = (int)std::ceil((View.m_TopLeft.x - Margin - PosX) / TileWidth);
		const int MaxTileX = (int)std::floor((View.m_BottomRight.x + Margin - PosX) / TileWidth);
		const int MinTileY = (int)std::ceil((View.m_TopLeft.y - Margin - PosY) / TileHeight);
		const int MaxTileY = (int)std::floor((View.m_BottomRight.y + Margin - PosY) / TileHeight);
		if((MaxTileX - MinTileX + 1) * (MaxTileY - MinTileY + 1) > 400)
			return;
		for(int TileY = MinTileY; TileY <= MaxTileY; TileY++)
		{
			for(int TileX = MinTileX; TileX <= MaxTileX; TileX++)
				Draw(vec2(PosX + TileX * TileWidth, PosY + TileY * TileHeight));
		}
	};
	const float FieldScale = std::clamp(View.Size().y / 700.0f, 1.0f, 4.0f);

	// blossom petals: pink diamonds that tumble down
	if(Petals)
	{
		for(const CFlake &Petal : m_aPetals)
		{
			const double X = Petal.m_Base.x + Petal.m_DriftSpeed * Time + std::sin(Petal.m_SwayPhase + Petal.m_SwayFrequency * Time) * 30.0;
			const double Y = Petal.m_Base.y + Petal.m_FallSpeed * Time;
			const float PosX = (float)std::fmod(std::fmod(X, PETAL_TILE_WIDTH) + PETAL_TILE_WIDTH, (double)PETAL_TILE_WIDTH);
			const float PosY = (float)std::fmod(std::fmod(Y, PETAL_TILE_HEIGHT) + PETAL_TILE_HEIGHT, (double)PETAL_TILE_HEIGHT);
			const float Angle = Petal.m_Angle + (float)std::fmod(Petal.m_Spin * Time, 2.0 * pi);
			const float Radius = Petal.m_Size * FieldScale;
			const vec2 Dir(std::cos(Angle), std::sin(Angle));
			const vec2 Perp(-Dir.y, Dir.x);
			Graphics()->SetColor(1.0f, 0.62f + 0.15f * std::sin(Petal.m_SwayPhase), 0.78f, Petal.m_Alpha);
			ForEachTile(PosX, PosY, PETAL_TILE_WIDTH, PETAL_TILE_HEIGHT, Radius * 2.0f, [&](vec2 Center) {
				const IGraphics::CFreeformItem Item(Center - Dir * Radius, Center + Perp * Radius * 0.55f, Center - Perp * Radius * 0.55f, Center + Dir * Radius);
				Graphics()->QuadsDrawFreeform(&Item, 1);
			});
		}
	}

	// soap bubbles: thin rings with a highlight that rise slowly
	if(Bubbles)
	{
		constexpr int BUBBLE_SEGMENTS = 16;
		for(const CFlake &Bubble : m_aBubbles)
		{
			const double X = Bubble.m_Base.x + std::sin(Bubble.m_SwayPhase + Bubble.m_SwayFrequency * Time) * 14.0;
			const double Y = Bubble.m_Base.y - Bubble.m_FallSpeed * Time;
			const float PosX = (float)std::fmod(std::fmod(X, BUBBLE_TILE_WIDTH) + BUBBLE_TILE_WIDTH, (double)BUBBLE_TILE_WIDTH);
			const float PosY = (float)std::fmod(std::fmod(Y, BUBBLE_TILE_HEIGHT) + BUBBLE_TILE_HEIGHT, (double)BUBBLE_TILE_HEIGHT);
			const float Radius = Bubble.m_Size * FieldScale;
			const float HalfWidth = std::max(0.7f, Radius * 0.08f);
			ForEachTile(PosX, PosY, BUBBLE_TILE_WIDTH, BUBBLE_TILE_HEIGHT, Radius * 2.0f, [&](vec2 Center) {
				Graphics()->SetColor(0.7f, 0.9f, 1.0f, Bubble.m_Alpha);
				for(int Segment = 0; Segment < BUBBLE_SEGMENTS; Segment++)
				{
					const float A0 = 2.0f * pi * Segment / BUBBLE_SEGMENTS;
					const float A1 = 2.0f * pi * (Segment + 1) / BUBBLE_SEGMENTS;
					const vec2 Dir0(std::cos(A0), std::sin(A0));
					const vec2 Dir1(std::cos(A1), std::sin(A1));
					const IGraphics::CFreeformItem Item(
						Center + Dir0 * (Radius - HalfWidth), Center + Dir1 * (Radius - HalfWidth),
						Center + Dir0 * (Radius + HalfWidth), Center + Dir1 * (Radius + HalfWidth));
					Graphics()->QuadsDrawFreeform(&Item, 1);
				}
				Graphics()->SetColor(1.0f, 1.0f, 1.0f, Bubble.m_Alpha + 0.2f);
				Graphics()->DrawCircle(Center.x - Radius * 0.4f, Center.y - Radius * 0.4f, Radius * 0.14f, 8);
			});
		}
	}

	for(size_t i = 0; i < m_vBurstFlakes.size();)
	{
		CBurstFlake &Flake = m_vBurstFlakes[i];
		Flake.m_Life -= DeltaTime;
		if(Flake.m_Life <= 0.0f)
		{
			Flake = m_vBurstFlakes.back();
			m_vBurstFlakes.pop_back();
			continue;
		}
		Flake.m_Vel.y += 90.0f * DeltaTime;
		Flake.m_Vel *= std::exp(-1.5f * DeltaTime);
		Flake.m_Pos += Flake.m_Vel * DeltaTime;
		Flake.m_Angle += Flake.m_Spin * DeltaTime;

		Graphics()->SetColor(1.0f, 1.0f, 1.0f, std::clamp(Flake.m_Life / Flake.m_MaxLife, 0.0f, 1.0f) * 0.9f);
		DrawFlake(Flake.m_Pos, Flake.m_Size, Flake.m_Angle, Flake.m_Type);
		i++;
	}

	// expanding rings (flat ellipses at the feet)
	if(!m_vRings.empty())
	{
		Graphics()->BlendAdditive();
		constexpr int SEGMENTS = 28;
		for(size_t i = 0; i < m_vRings.size();)
		{
			CRing &Ring = m_vRings[i];
			Ring.m_Life -= DeltaTime;
			if(Ring.m_Life <= 0.0f)
			{
				Ring = m_vRings.back();
				m_vRings.pop_back();
				continue;
			}
			const float Progress = 1.0f - std::clamp(Ring.m_Life / Ring.m_MaxLife, 0.0f, 1.0f);
			const float Radius = Ring.m_MaxRadius * (1.0f - (1.0f - Progress) * (1.0f - Progress));
			const float HalfWidth = Ring.m_Flat ? 1.6f : 2.4f;
			const float Squash = Ring.m_Flat ? 0.35f : 1.0f;
			Graphics()->SetColor(Ring.m_Color.r, Ring.m_Color.g, Ring.m_Color.b, (1.0f - Progress) * 0.85f);
			for(int Segment = 0; Segment < SEGMENTS; Segment++)
			{
				const float A0 = 2.0f * pi * Segment / SEGMENTS;
				const float A1 = 2.0f * pi * (Segment + 1) / SEGMENTS;
				const vec2 Dir0(std::cos(A0), std::sin(A0) * Squash);
				const vec2 Dir1(std::cos(A1), std::sin(A1) * Squash);
				const vec2 In0 = Ring.m_Pos + Dir0 * (Radius - HalfWidth);
				const vec2 In1 = Ring.m_Pos + Dir1 * (Radius - HalfWidth);
				const vec2 Out0 = Ring.m_Pos + Dir0 * (Radius + HalfWidth);
				const vec2 Out1 = Ring.m_Pos + Dir1 * (Radius + HalfWidth);
				const IGraphics::CFreeformItem Item(In0.x, In0.y, In1.x, In1.y, Out0.x, Out0.y, Out1.x, Out1.y);
				Graphics()->QuadsDrawFreeform(&Item, 1);
			}
			i++;
		}
		Graphics()->BlendNormal();
	}

	Graphics()->QuadsEnd();
	Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);

	// glowing flashes
	if(!m_vFlashes.empty())
	{
		Graphics()->BlendAdditive();
		for(size_t i = 0; i < m_vFlashes.size();)
		{
			CFlash &Flash = m_vFlashes[i];
			Flash.m_Life -= DeltaTime;
			if(Flash.m_Life <= 0.0f)
			{
				Flash = m_vFlashes.back();
				m_vFlashes.pop_back();
				continue;
			}
			const float Remaining = std::clamp(Flash.m_Life / Flash.m_MaxLife, 0.0f, 1.0f);
			const float Size = Flash.m_Size * (1.0f + (1.0f - Remaining) * 0.5f);
			DrawSprite(m_GlowTexture, Flash.m_Pos, Size, Size, 0.0f, false, ColorRGBA(1.0f, 1.0f, 1.0f, Remaining * 0.9f));
			i++;
		}
		Graphics()->BlendNormal();
	}

	// ghosts that rise where a tee was killed: one smooth sprite whose hem waves
	for(size_t i = 0; i < m_vSouls.size();)
	{
		CSoul &Soul = m_vSouls[i];
		Soul.m_Life -= DeltaTime;
		if(Soul.m_Life <= 0.0f)
		{
			Soul = m_vSouls.back();
			m_vSouls.pop_back();
			continue;
		}
		Soul.m_Pos.y -= 40.0f * DeltaTime;
		Soul.m_Pos.x += std::sin(Soul.m_Phase + (float)Time * 2.0f) * 14.0f * DeltaTime;
		const float Remaining = std::clamp(Soul.m_Life / Soul.m_MaxLife, 0.0f, 1.0f);
		const float Age = 1.0f - Remaining;
		const float Alpha = std::min(1.0f, Age * 6.0f) * std::min(1.0f, Remaining * 2.2f) * 0.9f;
		const float Scale = 0.75f + 0.35f * std::min(1.0f, Age * 2.5f) + std::sin((float)Time * 3.0f + Soul.m_Phase) * 0.03f;
		DrawWavy(m_SoulTexture, Soul.m_Pos, Soul.m_Size * Scale, Soul.m_Size * Scale, std::sin((float)Time * 2.2f + Soul.m_Phase) * 0.1f, false,
			ColorRGBA(Soul.m_Color.r, Soul.m_Color.g, Soul.m_Color.b, Alpha), 0.1f, 7.0f, (float)Time * 5.0f + Soul.m_Phase);
		i++;
	}

	// tees that turn into big pixels and crumble away
	for(size_t i = 0; i < m_vPixelTees.size();)
	{
		CPixelTee &Tee = m_vPixelTees[i];
		Tee.m_Age += DeltaTime;
		if(Tee.m_Age >= Tee.m_Life)
		{
			Tee = m_vPixelTees.back();
			m_vPixelTees.pop_back();
			continue;
		}
		const float T = Tee.m_Age / Tee.m_Life;
		const auto Hash = [&](int X, int Y, int Salt) {
			unsigned H = Tee.m_Seed ^ (unsigned)(X * 73856093) ^ (unsigned)(Y * 19349663) ^ (unsigned)(Salt * 83492791);
			H ^= H >> 13;
			H *= 0x5bd1e995u;
			H ^= H >> 15;
			return (H & 0xffffu) / 65535.0f;
		};
		// the skin is cut into a grid of small pieces (about 110 for the body, a few for the feet).
		// Every piece shows its own part of the real skin texture and flies away at its own moment.
		constexpr int GRID = 12;
		const float BodySize = Tee.m_Size;
		const vec2 BodyCenter = Tee.m_Pos + vec2(0.0f, -0.06f * BodySize);
		const auto DrawPiece = [&](IGraphics::CTextureHandle Tex, ColorRGBA Color, vec2 Center, float PieceSize, float U0, float V0, float U1, float V1, int X, int Y, int Salt, float Detach, vec2 Local) {
			vec2 Pos = Center;
			float Alpha = 1.0f;
			float Rotation = 0.0f;
			float Size = PieceSize;
			if(T < Detach)
			{
				// the skin starts to tremble and tear before the pieces come off
				const float Shake = std::clamp((T - 0.05f) / 0.4f, 0.0f, 1.0f) * 1.6f;
				Pos += vec2((Hash(X, Y, Salt + 3) - 0.5f) * Shake, (Hash(X, Y, Salt + 4) - 0.5f) * Shake) * std::sin(Tee.m_Age * 45.0f + X * 3.0f + Y);
			}
			else
			{
				const float S = (T - Detach) * Tee.m_Life;
				const vec2 Dir = Local.x == 0.0f && Local.y == 0.0f ? vec2(0.0f, -1.0f) : normalize(Local);
				const float Speed = 40.0f + 150.0f * Hash(X, Y, Salt + 5);
				const vec2 Vel = Dir * Speed + vec2((Hash(X, Y, Salt + 6) - 0.5f) * 60.0f, -40.0f - 80.0f * Hash(X, Y, Salt + 7));
				Pos += Vel * S + vec2(0.0f, 0.5f * 480.0f * S * S);
				Rotation = (Hash(X, Y, Salt + 8) - 0.5f) * 14.0f * S;
				Alpha = std::clamp(1.0f - S / 1.0f, 0.0f, 1.0f);
				Size *= 1.0f - 0.3f * std::clamp(S, 0.0f, 1.0f);
			}
			if(Alpha <= 0.0f)
				return;
			Graphics()->TextureSet(Tex);
			Graphics()->QuadsBegin();
			Graphics()->QuadsSetSubset(U0, V0, U1, V1);
			Graphics()->SetColor(Color.r, Color.g, Color.b, Alpha);
			Graphics()->QuadsSetRotation(Rotation);
			// a tiny overlap hides the seams while the skin is still whole
			const float Draw = T < Detach ? Size * 1.06f : Size;
			IGraphics::CQuadItem Quad(Pos.x, Pos.y, Draw, Draw);
			Graphics()->QuadsDraw(&Quad, 1);
			Graphics()->QuadsSetRotation(0.0f);
			Graphics()->QuadsEnd();
		};
		const float Piece = BodySize / GRID;
		for(int Pass = 0; Pass < 2; Pass++)
		{
			const IGraphics::CTextureHandle Tex = Pass == 0 ? Tee.m_BodyOutlineTex : Tee.m_BodyTex;
			if(!Tex.IsValid())
				continue;
			for(int Y = 0; Y < GRID; Y++)
			{
				for(int X = 0; X < GRID; X++)
				{
					const vec2 Local(((X + 0.5f) / GRID - 0.5f) * BodySize, ((Y + 0.5f) / GRID - 0.5f) * BodySize);
					if(length(Local) > BodySize * 0.5f)
						continue;
					const float Detach = 0.12f + 0.4f * (0.6f * Hash(X, Y, 1) + 0.4f * (Local.y / BodySize + 0.5f));
					const float Shade = Pass == 1 ? 1.0f : 1.0f;
					DrawPiece(Tex, ColorRGBA(Tee.m_Body.r * Shade, Tee.m_Body.g * Shade, Tee.m_Body.b * Shade, 1.0f), BodyCenter + Local, Piece, X / (float)GRID, Y / (float)GRID, (X + 1) / (float)GRID, (Y + 1) / (float)GRID, X, Y, 0, Detach, Local);
				}
			}
		}
		// the two feet: 4x2 pieces each
		for(int Foot = 0; Foot < 2; Foot++)
		{
			for(int Pass = 0; Pass < 2; Pass++)
			{
				const IGraphics::CTextureHandle Tex = Pass == 0 ? Tee.m_FeetOutlineTex : Tee.m_FeetTex;
				if(!Tex.IsValid())
					continue;
				const float FootW = BodySize * 0.5f, FootH = BodySize * 0.25f;
				const vec2 FootCenter = Tee.m_Pos + vec2((Foot ? 1.0f : -1.0f) * 0.1f * BodySize, 0.25f * BodySize);
				for(int Y = 0; Y < 2; Y++)
				{
					for(int X = 0; X < 4; X++)
					{
						const vec2 Local(((X + 0.5f) / 4.0f - 0.5f) * FootW, ((Y + 0.5f) / 2.0f - 0.5f) * FootH);
						DrawPiece(Tex, Tee.m_Feet, FootCenter + Local, FootW / 4.0f, X / 4.0f, Y / 2.0f, (X + 1) / 4.0f, (Y + 1) / 2.0f, 20 + X + Foot * 4, 20 + Y, 40, 0.2f + 0.3f * Hash(X, Y + Foot * 2, 9), Local + vec2(0.0f, FootH));
					}
				}
			}
		}
		Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
		i++;
	}

	// glowing particles of weapon trails, sparks and stars
	if(!m_vGlows.empty())
	{
		Graphics()->BlendAdditive();
		StepGlows(m_vGlows, DeltaTime);
		Graphics()->BlendNormal();
	}

	// fireflies
	if(Fireflies)
	{
		const float SizeScale = std::clamp(View.Size().y / 700.0f, 1.0f, 4.0f);
		const float Margin = 100.0f + 20.0f * SizeScale;
		Graphics()->BlendAdditive();
		Graphics()->TextureSet(m_GlowTexture);
		Graphics()->QuadsBegin();
		for(const CFirefly &Firefly : m_aFireflies)
		{
			const float PosX = Firefly.m_Base.x + std::sin((float)std::fmod(Time * Firefly.m_Freq.x, 2.0 * pi) + Firefly.m_Phase.x) * Firefly.m_Amp.x;
			const float PosY = Firefly.m_Base.y + std::cos((float)std::fmod(Time * Firefly.m_Freq.y, 2.0 * pi) + Firefly.m_Phase.y) * Firefly.m_Amp.y;
			const float Twinkle = 0.5f + 0.5f * std::sin((float)std::fmod(Time * Firefly.m_TwinkleFreq, 2.0 * pi) + Firefly.m_TwinklePhase);
			static const ColorRGBA s_aFireflyColors[3] = {ColorRGBA(0.85f, 1.0f, 0.45f, 1.0f), ColorRGBA(1.0f, 0.68f, 0.3f, 1.0f), ColorRGBA(0.5f, 0.85f, 1.0f, 1.0f)};
			const ColorRGBA FireflyColor = s_aFireflyColors[Firefly.m_Type];
			Graphics()->SetColor(FireflyColor.r, FireflyColor.g, FireflyColor.b, 0.25f + 0.65f * Twinkle);

			const int MinTileX = (int)std::ceil((View.m_TopLeft.x - Margin - PosX) / FIREFLY_TILE_WIDTH);
			const int MaxTileX = (int)std::floor((View.m_BottomRight.x + Margin - PosX) / FIREFLY_TILE_WIDTH);
			const int MinTileY = (int)std::ceil((View.m_TopLeft.y - Margin - PosY) / FIREFLY_TILE_HEIGHT);
			const int MaxTileY = (int)std::floor((View.m_BottomRight.y + Margin - PosY) / FIREFLY_TILE_HEIGHT);
			if((MaxTileX - MinTileX + 1) * (MaxTileY - MinTileY + 1) > 400)
				continue;
			for(int TileY = MinTileY; TileY <= MaxTileY; TileY++)
			{
				for(int TileX = MinTileX; TileX <= MaxTileX; TileX++)
				{
					IGraphics::CQuadItem Item(PosX + TileX * FIREFLY_TILE_WIDTH, PosY + TileY * FIREFLY_TILE_HEIGHT, Firefly.m_Size * SizeScale, Firefly.m_Size * SizeScale);
					Graphics()->QuadsDraw(&Item, 1);
				}
			}
		}
		Graphics()->QuadsEnd();
		Graphics()->BlendNormal();
		Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
	}
}

void CVisuals::RenderFrost()
{
	if(g_Config.m_ClSnowFrost <= 0)
		return;
	const CScreenRect Previous = Graphics()->GetScreen();
	const float Width = 300.0f * Graphics()->ScreenAspect(), Height = 300.0f;
	Graphics()->MapScreen(CScreenRect(vec2(0.0f, 0.0f), vec2(Width, Height)));
	CFxPainter Painter(Graphics(), m_GlowTexture, m_StarTexture);
	const float Strength = g_Config.m_ClSnowFrost / 100.0f;
	const float Depth = 10.0f + 26.0f * Strength;
	const ColorRGBA Edge(0.82f, 0.92f, 1.0f, 0.55f * Strength), None(0.82f, 0.92f, 1.0f, 0.0f);
	Painter.Quad(vec2(0, 0), vec2(Width, 0), vec2(0, Depth), vec2(Width, Depth), Edge, Edge, None, None);
	Painter.Quad(vec2(0, Height - Depth), vec2(Width, Height - Depth), vec2(0, Height), vec2(Width, Height), None, None, Edge, Edge);
	Painter.Quad(vec2(0, 0), vec2(Depth, 0), vec2(0, Height), vec2(Depth, Height), Edge, None, Edge, None);
	Painter.Quad(vec2(Width - Depth, 0), vec2(Width, 0), vec2(Width - Depth, Height), vec2(Width, Height), None, Edge, None, Edge);
	// ice flowers along the edges, always at the same places
	for(int i = 0; i < 26; i++)
	{
		const float Along = FxShapes::Hash(i, 41), Inward = FxShapes::Hash(i, 43) * Depth * 0.8f;
		const vec2 Pos = i % 4 == 0 ? vec2(Along * Width, Inward) : i % 4 == 1 ? vec2(Along * Width, Height - Inward) :
								    i % 4 == 2         ? vec2(Inward, Along * Height) :
											 vec2(Width - Inward, Along * Height);
		FxShapes::Flake(Painter, Pos, 3.0f + 8.0f * FxShapes::Hash(i, 47) * (0.4f + Strength), i * 0.9f, ColorRGBA(1.0f, 1.0f, 1.0f, 0.55f * Strength));
	}
	Painter.Finish();
	Graphics()->MapScreen(Previous);
}

void CVisuals::SpawnBurst(vec2 Pos, vec2 Dir, float Spread, int Num, float MinSpeed, float MaxSpeed)
{
	const float BaseAngle = std::atan2(Dir.y, Dir.x);
	for(int i = 0; i < Num && m_vBurstFlakes.size() < MAX_BURST_FLAKES; i++)
	{
		const float Angle = BaseAngle + random_float(-Spread, Spread);
		CBurstFlake Flake;
		Flake.m_Pos = Pos;
		Flake.m_Vel = vec2(std::cos(Angle), std::sin(Angle)) * random_float(MinSpeed, MaxSpeed);
		Flake.m_MaxLife = random_float(0.7f, 1.4f);
		Flake.m_Life = Flake.m_MaxLife;
		Flake.m_Size = random_float(1.3f, 3.4f);
		Flake.m_Angle = random_float(0.0f, 2.0f * pi);
		Flake.m_Spin = random_float(-4.0f, 4.0f);
		Flake.m_Type = std::min((int)(random_float() * 3.0f), 2);
		m_vBurstFlakes.push_back(Flake);
	}
}

void CVisuals::SpawnRing(vec2 Pos, float MaxRadius, ColorRGBA Color, bool Flat)
{
	if(m_vRings.size() >= MAX_RINGS)
		return;
	CRing Ring;
	Ring.m_Pos = Pos;
	Ring.m_MaxRadius = MaxRadius;
	Ring.m_Color = Color;
	Ring.m_Flat = Flat;
	Ring.m_MaxLife = 0.45f;
	Ring.m_Life = Ring.m_MaxLife;
	m_vRings.push_back(Ring);
}

void CVisuals::SpawnFlash(vec2 Pos, float Size, float Life)
{
	CFlash Flash;
	Flash.m_Pos = Pos;
	Flash.m_Size = Size;
	Flash.m_MaxLife = Life;
	Flash.m_Life = Life;
	m_vFlashes.push_back(Flash);
}

void CVisuals::SaveOriginalSkin()
{
	str_copy(g_Config.m_ClVisualsOrigSkin, g_Config.m_ClPlayerSkin);
	g_Config.m_ClVisualsOrigCustom = g_Config.m_ClPlayerUseCustomColor;
	g_Config.m_ClVisualsOrigBody = (int)g_Config.m_ClPlayerColorBody;
	g_Config.m_ClVisualsOrigFeet = (int)g_Config.m_ClPlayerColorFeet;
	g_Config.m_ClVisualsOrigSaved = 1;
}

void CVisuals::RestoreSkin()
{
	if(g_Config.m_ClVisualsOrigSaved)
	{
		str_copy(g_Config.m_ClPlayerSkin, g_Config.m_ClVisualsOrigSkin);
		g_Config.m_ClPlayerUseCustomColor = g_Config.m_ClVisualsOrigCustom;
		g_Config.m_ClPlayerColorBody = (unsigned)g_Config.m_ClVisualsOrigBody;
		g_Config.m_ClPlayerColorFeet = (unsigned)g_Config.m_ClVisualsOrigFeet;
		g_Config.m_ClVisualsOrigSaved = 0;
		if(Client()->State() == IClient::STATE_ONLINE)
			GameClient()->SendInfo(false);
	}
}

void CVisuals::UpdateAutoSkin(float DeltaTime)
{
	if(!g_Config.m_ClVisualsAutoSkin)
	{
		// switched off: everything is as it was before. The first change comes right after switching on.
		m_AutoSkinTimer = 1000.0f;
		RestoreSkin();
		return;
	}
	if(!g_Config.m_ClVisualsOrigSaved)
		SaveOriginalSkin();
	if(Client()->State() != IClient::STATE_ONLINE)
		return;
	m_AutoSkinTimer += DeltaTime;
	// servers ignore skin changes that come faster than sv_info_change_delay (5 seconds), so never go below 6
	if(m_AutoSkinTimer < (float)std::max(g_Config.m_ClVisualsAutoSkinInterval, 6))
		return;
	m_AutoSkinTimer = 0.0f;

	// the next skin of the list (up to five)
	if(g_Config.m_ClVisualsAutoSkinList)
	{
		const char *apSkins[5] = {g_Config.m_ClVisualsAutoSkin1, g_Config.m_ClVisualsAutoSkin2, g_Config.m_ClVisualsAutoSkin3, g_Config.m_ClVisualsAutoSkin4, g_Config.m_ClVisualsAutoSkin5};
		for(int Try = 0; Try < 5; Try++)
		{
			m_AutoSkinIndex = (m_AutoSkinIndex + 1) % 5;
			if(apSkins[m_AutoSkinIndex][0] != '\0')
			{
				str_copy(g_Config.m_ClPlayerSkin, apSkins[m_AutoSkinIndex]);
				break;
			}
		}
	}

	if(g_Config.m_ClVisualsAutoSkinColors == 1)
	{
		// smooth rainbow: the hue moves a bit further with every step
		m_AutoHue = std::fmod(m_AutoHue + 0.07f, 1.0f);
		g_Config.m_ClPlayerUseCustomColor = 1;
		g_Config.m_ClPlayerColorBody = ColorHSLA(m_AutoHue, 1.0f, 0.5f).Pack(false);
		g_Config.m_ClPlayerColorFeet = ColorHSLA(std::fmod(m_AutoHue + 0.5f, 1.0f), 1.0f, 0.5f).Pack(false);
	}
	else if(g_Config.m_ClVisualsAutoSkinColors == 2)
	{
		// random jumps
		g_Config.m_ClPlayerUseCustomColor = 1;
		g_Config.m_ClPlayerColorBody = ColorHSLA(random_float(), random_float(0.6f, 1.0f), random_float(0.3f, 0.7f)).Pack(false);
		g_Config.m_ClPlayerColorFeet = ColorHSLA(random_float(), random_float(0.6f, 1.0f), random_float(0.3f, 0.7f)).Pack(false);
	}
	GameClient()->SendInfo(false);
}

// color of your tee, hook and weapon for the rainbow mode
ColorRGBA CVisuals::MeColor(float Offset) const
{
	const float Speed = g_Config.m_ClRainbowSpeed * 0.12f;
	const float T = (float)std::fmod(Client()->LocalTime() * Speed + Offset, 1.0);
	if(g_Config.m_ClRainbowStyle == 0)
		return color_cast<ColorRGBA>(ColorHSLA(T, 1.0f, 0.6f));
	const ColorRGBA aColors[3] = {
		color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClRainbowColor1)),
		color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClRainbowColor2)),
		color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClRainbowColor3))};
	const float Position = T * 3.0f;
	const int Index = std::min((int)Position, 2);
	if(g_Config.m_ClRainbowStyle == 2)
		return aColors[Index];
	const float Fraction = Position - Index;
	const float Smooth = Fraction * Fraction * (3.0f - 2.0f * Fraction);
	const ColorRGBA &From = aColors[Index];
	const ColorRGBA &To = aColors[(Index + 1) % 3];
	return ColorRGBA(From.r + (To.r - From.r) * Smooth, From.g + (To.g - From.g) * Smooth, From.b + (To.b - From.b) * Smooth, 1.0f);
}

void CVisuals::OnKill(int Killer, int Victim)
{
	const int Effect = g_Config.m_ClVisualsKillEffect;
	if(Effect == 0 || Client()->State() != IClient::STATE_ONLINE || !in_range(Victim, MAX_CLIENTS - 1))
		return;
	if(g_Config.m_ClVisualsKillOwnOnly && (Killer < 0 || (Killer != GameClient()->m_aLocalIds[0] && Killer != GameClient()->m_aLocalIds[1])))
		return;
	const auto &Info = GameClient()->m_aClients[Victim];
	if(!Info.m_Active)
		return;
	const vec2 Pos = Info.m_RenderPos;

	if(Effect == 1 && m_vPixelTees.size() < 12)
	{
		CPixelTee Tee;
		Tee.m_Pos = Pos;
		Tee.m_Age = 0.0f;
		Tee.m_Life = 2.4f;
		Tee.m_Body = Info.m_RenderInfo.m_CustomColoredSkin ? Info.m_RenderInfo.m_ColorBody : ColorRGBA(0.92f, 0.74f, 0.47f, 1.0f);
		Tee.m_Feet = Info.m_RenderInfo.m_CustomColoredSkin ? Info.m_RenderInfo.m_ColorFeet : ColorRGBA(0.75f, 0.55f, 0.32f, 1.0f);
		Tee.m_Seed = (unsigned)(random_float() * 4294967040.0f);
		// the real skin of the victim is cut into pieces
		const CTeeRenderInfo &Render = Info.m_RenderInfo;
		const CSkin::CSkinTextures &Skin = Render.m_CustomColoredSkin ? Render.m_ColorableRenderSkin : Render.m_OriginalRenderSkin;
		Tee.m_BodyTex = Skin.m_Body;
		Tee.m_BodyOutlineTex = Skin.m_BodyOutline;
		Tee.m_FeetTex = Skin.m_Feet;
		Tee.m_FeetOutlineTex = Skin.m_FeetOutline;
		Tee.m_Body = Render.m_CustomColoredSkin ? Render.m_ColorBody : ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f);
		Tee.m_Feet = Render.m_CustomColoredSkin ? Render.m_ColorFeet : ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f);
		Tee.m_Size = Render.m_Size > 8.0f ? Render.m_Size : 64.0f;
		m_vPixelTees.push_back(Tee);
	}
	else if(Effect == 2 && m_vSouls.size() < MAX_SOULS)
	{
		ColorRGBA Color(1.0f, 1.0f, 1.0f, 1.0f);
		if(Info.m_RenderInfo.m_CustomColoredSkin)
			Color = Lighten(Info.m_RenderInfo.m_ColorBody, 0.6f);
		CSoul Soul;
		Soul.m_Pos = Pos;
		Soul.m_MaxLife = 2.4f;
		Soul.m_Life = Soul.m_MaxLife;
		Soul.m_Size = 56.0f;
		Soul.m_Phase = random_float(0.0f, 2.0f * pi);
		Soul.m_Color = Color;
		m_vSouls.push_back(Soul);
	}
}
