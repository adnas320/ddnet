// Effects which show something about the own tee or mark what happens to it: the jumps which are left
// and the time of the freeze, both with several looks, and short flashes for a jump in the air, a hard
// landing, a hook which takes hold and the end of the freeze. Everything lives in fixed arrays.
#include "fx_painter.h"
#include "fx_shapes.h"
#include "visuals.h"

#include <engine/client.h>
#include <engine/graphics.h>
#include <engine/shared/config.h>

#include <generated/protocol.h>

#include <game/client/gameclient.h>
#include <game/collision.h>

#include <algorithm>
#include <cmath>

namespace
{
	enum
	{
		MOMENT_AIR_JUMP = 0,
		MOMENT_LAND,
		MOMENT_HOOK,
		MOMENT_UNFREEZE,
	};

	vec2 Turned(float Angle)
	{
		return vec2(std::cos(Angle), std::sin(Angle));
	}

	// a part of an ellipse as a band
	void Arc(CFxPainter &P, vec2 Center, float Rx, float Ry, float From, float To, float Width, ColorRGBA Color, int Parts)
	{
		for(int i = 0; i < Parts; i++)
		{
			const vec2 D0 = Turned(From + (To - From) * i / Parts), D1 = Turned(From + (To - From) * (i + 1) / Parts);
			const vec2 R0(D0.x * Rx, D0.y * Ry), R1(D1.x * Rx, D1.y * Ry);
			const vec2 W0 = D0 * (Width / 2.0f), W1 = D1 * (Width / 2.0f);
			P.Quad(Center + R0 + W0, Center + R1 + W1, Center + R0 - W0, Center + R1 - W1, Color, Color, Color, Color);
		}
	}

	// one mark of a jump, Size 1 is about 7 units wide
	void JumpMark(CFxPainter &P, int Style, vec2 Pos, float Size, ColorRGBA Color)
	{
		const ColorRGBA Dark(0.05f, 0.03f, 0.1f, 0.75f * Color.a);
		for(int Pass = 0; Pass < 2; Pass++)
		{
			const float S = Size + (Pass == 0 ? 0.35f : 0.0f);
			const ColorRGBA &Tone = Pass == 0 ? Dark : Color;
			if(Style == 1) // diamonds
			{
				const vec2 Top = Pos + vec2(0.0f, -4.6f * S), Bottom = Pos + vec2(0.0f, 4.6f * S);
				P.Quad(Pos + vec2(-3.6f * S, 0.0f), Top, Bottom, Pos + vec2(3.6f * S, 0.0f), Tone, Tone, Tone, Tone);
			}
			else if(Style == 2) // bars
			{
				const vec2 Left = Pos + vec2(-3.4f * Size, 0.0f), Right = Pos + vec2(3.4f * Size, 0.0f);
				const float Width = 3.6f * S;
				FxShapes::Line(P, Left, Right, Width, Width, Tone, Tone);
				P.Disc(Left, Width / 2.0f, Tone);
				P.Disc(Right, Width / 2.0f, Tone);
			}
			else if(Style == 3) // stars
				P.Star(Pos, 13.0f * S, 0.0f, Tone);
			else // dots
				P.Disc(Pos, 3.2f * S, Tone);
		}
		if(Style == 0 && Color.a > 0.5f)
			P.Disc(Pos + vec2(-0.9f, -0.9f) * Size, 1.0f * Size, ColorRGBA(1.0f, 1.0f, 1.0f, 0.85f * Color.a));
	}

	// sparks where a hook holds: T runs from 0 to 1, Seed changes the pattern
	void HookSparks(CFxPainter &P, int Style, vec2 Pos, float T, float Size, ColorRGBA Color, int Seed, float Alpha)
	{
		const float Out = 1.0f - (1.0f - T) * (1.0f - T);
		const float Fade = (1.0f - T) * Alpha;
		const ColorRGBA Light = FxShapes::MixColor(Color, ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f), 0.7f);
		const ColorRGBA Main = FxShapes::Solid(Color, Fade), Bright = FxShapes::Solid(Light, Fade);
		P.Additive(Style != 4);
		P.Glow(Pos, 52.0f * Size * (1.0f - T * 0.6f), Main);
		if(Style == 1) // lightning
		{
			for(int i = 0; i < 5; i++)
			{
				const float Angle = 2.0f * pi * (i + FxShapes::Hash(i, Seed)) / 5.0f;
				vec2 Last = Pos;
				for(int k = 1; k <= 4; k++)
				{
					const float Zig = (FxShapes::Hash(i * 7 + k, Seed + (int)(T * 8.0f)) - 0.5f) * 16.0f;
					const vec2 Next = Pos + Turned(Angle) * (9.0f * k * Size * (0.5f + 0.5f * Out)) + Turned(Angle + pi / 2.0f) * Zig * Size;
					FxShapes::Line(P, Last, Next, 6.0f * Size * (1.0f - T), 4.0f * Size * (1.0f - T), FxShapes::Solid(Color, 0.4f * Fade), FxShapes::Solid(Color, 0.4f * Fade));
					FxShapes::Line(P, Last, Next, 2.0f * Size * (1.0f - T), 1.2f * Size * (1.0f - T), Bright, Bright);
					Last = Next;
				}
			}
		}
		else if(Style == 2) // fire: sparks fly off and fall
		{
			for(int i = 0; i < 16; i++)
			{
				const float Angle = 2.0f * pi * FxShapes::Hash(i, Seed);
				const float Speed = (22.0f + 40.0f * FxShapes::Hash(i, Seed + 1)) * Size;
				const vec2 Head = Pos + Turned(Angle) * Speed * Out + vec2(0.0f, 46.0f * Size * T * T);
				const vec2 Tail = Head - (Turned(Angle) * Speed * 0.22f * (1.0f - T) + vec2(0.0f, 9.0f * Size * T));
				FxShapes::Line(P, Tail, Head, 0.3f, 3.2f * Size * (1.0f - T), FxShapes::Solid(Color, 0.0f), Bright);
			}
		}
		else if(Style == 3) // ice crystals
		{
			for(int i = 0; i < 9; i++)
			{
				const float Angle = 2.0f * pi * (i + FxShapes::Hash(i, Seed) * 0.6f) / 9.0f;
				const vec2 Dir = Turned(Angle);
				const vec2 At = Pos + Dir * (6.0f + 30.0f * Out) * Size;
				const vec2 Long = Dir * (7.0f + 5.0f * FxShapes::Hash(i, Seed + 2)) * Size * (1.0f - T * 0.5f);
				const vec2 Wide = vec2(-Long.y, Long.x) * 0.3f;
				P.Quad(At - Long, At + Wide, At - Wide, At + Long, Main, Bright, Main, Main);
			}
			FxShapes::Flake(P, Pos, 13.0f * Size * (1.0f - T), T * 3.0f, Bright);
		}
		else if(Style == 4) // hearts
		{
			for(int i = 0; i < 6; i++)
			{
				const float Angle = 2.0f * pi * (i + FxShapes::Hash(i, Seed) * 0.5f) / 6.0f;
				const vec2 At = Pos + Turned(Angle) * 30.0f * Out * Size - vec2(0.0f, 16.0f * T * Size);
				const float R = 4.2f * Size * (1.0f - T * 0.6f);
				P.Disc(At + vec2(-R * 0.8f, 0.0f), R, Main);
				P.Disc(At + vec2(R * 0.8f, 0.0f), R, Main);
				P.Quad(At + vec2(-R * 1.72f, R * 0.35f), At + vec2(R * 1.72f, R * 0.35f), At + vec2(0.0f, R * 2.1f), At + vec2(0.0f, R * 2.1f), Main, Main, Main, Main);
				P.Disc(At + vec2(-R * 0.9f, -R * 0.3f), R * 0.3f, Bright);
			}
		}
		else // stars
		{
			P.Star(Pos, 38.0f * Size * (1.0f - T), T * 2.0f + Seed, Bright);
			for(int i = 0; i < 8; i++)
			{
				const vec2 Dir = Turned(2.0f * pi * (i + FxShapes::Hash(i, Seed) * 0.6f) / 8.0f);
				const float Far = (6.0f + 32.0f * Out * (0.6f + 0.4f * FxShapes::Hash(i, Seed + 3))) * Size;
				FxShapes::Line(P, Pos + Dir * Far * 0.55f, Pos + Dir * Far, 0.4f, 2.8f * Size, FxShapes::Solid(Color, 0.0f), Bright);
				P.Star(Pos + Dir * Far, 9.0f * Size * (1.0f - T), T * 4.0f, Bright);
			}
		}
		P.Additive(false);
	}
}

void CVisuals::ResetExtras()
{
	for(CMoment &Moment : m_aMoments)
		Moment.m_Time = -100.0;
	m_ExtraHave = false;
}

void CVisuals::AddMoment(int Type, vec2 Pos)
{
	m_NextMoment = (m_NextMoment + 1) % (int)m_aMoments.size();
	m_aMoments[m_NextMoment] = {Type, Pos, Client()->LocalTime()};
}

void CVisuals::RenderExtrasFront(vec2 Position, float Alpha)
{
	const int LocalId = GameClient()->m_Snap.m_LocalClientId;
	if(LocalId < 0)
		return;
	const double Now = Client()->LocalTime();
	const auto &Character = GameClient()->m_Snap.m_aCharacters[LocalId];
	const CCharacterCore &Core = GameClient()->m_aClients[LocalId].m_Predicted;
	const CNetObj_Character &Player = GameClient()->m_aClients[LocalId].m_RenderCur;
	const bool Grounded = Collision()->IsOnGround(vec2(Player.m_X, Player.m_Y), CCharacterCore::PhysicalSize());
	const bool AirJumped = !Grounded && (Player.m_Jumped & 2) != 0;
	const bool Frozen = Core.m_FreezeEnd != 0;
	const bool Hooked = Core.m_HookState == HOOK_GRABBED;
	const float FallSpeed = Player.m_VelY / 256.0f;

	// what happened since the last frame, a teleport or another tee starts anew
	if(m_ExtraHave && m_ExtraClientId == LocalId && distance(Position, m_ExtraPos) < 300.0f)
	{
		if(AirJumped && !m_ExtraAirJumped && g_Config.m_ClFxAirBurst)
			AddMoment(MOMENT_AIR_JUMP, Position + vec2(0.0f, 14.0f));
		if(Grounded && m_ExtraFallSpeed > 9.0f && g_Config.m_ClFxLandWave)
			AddMoment(MOMENT_LAND, Position + vec2(0.0f, 14.0f));
		if(Hooked && !m_ExtraHooked && g_Config.m_ClFxHookSparks)
			AddMoment(MOMENT_HOOK, Core.m_HookPos);
		if(!Frozen && m_ExtraFrozen && g_Config.m_ClFxIceBreak)
			AddMoment(MOMENT_UNFREEZE, Position);
		m_ExtraFallSpeed = Grounded ? 0.0f : std::max(m_ExtraFallSpeed, FallSpeed);
	}
	else
		m_ExtraFallSpeed = 0.0f;
	m_ExtraHave = true;
	m_ExtraClientId = LocalId;
	m_ExtraPos = Position;
	m_ExtraAirJumped = AirJumped;
	m_ExtraFrozen = Frozen;
	m_ExtraHooked = Hooked;

	CFxPainter Painter(Graphics(), m_GlowTexture, m_StarTexture);

	if(g_Config.m_ClFxJumps && Character.m_HasExtendedDisplayInfo)
	{
		const int Total = std::clamp(absolute(Core.m_Jumps), 0, 10);
		int Used = Core.m_JumpedTotal + !Grounded;
		if(Core.m_Jumps == 1)
			Used = (Player.m_Jumped & 2) ? 1 : 0;
		else if(Core.m_Jumps == -1)
			Used = !Grounded;
		const int Left = Core.m_EndlessJump ? std::max(1, Total - Used) : std::clamp(Total - Used, 0, Total);
		const float Size = g_Config.m_ClFxJumpsSize / 100.0f;
		const float Gap = (g_Config.m_ClFxJumpsStyle == 2 ? 13.0f : 10.0f) * Size;
		ColorRGBA On = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClFxJumpsColor));
		On.a = Alpha;
		for(int i = 0; i < Total; i++)
		{
			const float Offset = (i - (Total - 1) / 2.0f) * Gap;
			// under the tee, over it or in a column at its side
			vec2 Pos = Position + vec2(Offset, 26.0f + 3.0f * Size);
			if(g_Config.m_ClFxJumpsPlace == 1)
				Pos = Position + vec2(Offset, -34.0f - 4.0f * Size);
			else if(g_Config.m_ClFxJumpsPlace == 2)
				Pos = Position + vec2(-32.0f - 4.0f * Size, -Offset);
			JumpMark(Painter, g_Config.m_ClFxJumpsStyle, Pos, Size, i < Left ? On : ColorRGBA(0.32f, 0.3f, 0.4f, 0.75f * Alpha));
		}
	}

	if(g_Config.m_ClFxFreezeRing && Frozen)
	{
		// how much of the freeze is left, all of it in deep freeze
		float Left = 1.0f;
		ColorRGBA Color(0.66f, 0.36f, 1.0f, 0.95f * Alpha);
		if(Core.m_FreezeEnd > 0)
		{
			const float Total = (float)std::max(1, Core.m_FreezeEnd - Core.m_FreezeStart);
			Left = std::clamp((Core.m_FreezeEnd - Client()->PredGameTick(g_Config.m_ClDummy)) / Total, 0.0f, 1.0f);
			Color = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClFxRingColor));
			Color.a = 0.95f * Alpha;
		}
		const float Size = g_Config.m_ClFxRingSize / 100.0f;
		const float Radius = 34.0f * Size;
		const ColorRGBA Back(0.05f, 0.03f, 0.12f, 0.55f * Alpha);
		const ColorRGBA Light = FxShapes::MixColor(Color, ColorRGBA(1.0f, 1.0f, 1.0f, Color.a), 0.6f);
		const float Start = -pi / 2.0f, Sweep = 2.0f * pi * Left;
		const int Style = g_Config.m_ClFxRingStyle;
		if(Style == 1)
		{
			// pieces of ice which go out one after the other
			constexpr int PIECES = 12;
			for(int i = 0; i < PIECES; i++)
			{
				const float From = Start + 2.0f * pi * i / PIECES + 0.05f, To = Start + 2.0f * pi * (i + 1) / PIECES - 0.05f;
				const float Lit = std::clamp(Left * PIECES - i, 0.0f, 1.0f);
				Arc(Painter, Position, Radius, Radius, From, To, 7.0f * Size, Back, 3);
				if(Lit > 0.0f)
					Arc(Painter, Position, Radius, Radius, From, From + (To - From) * Lit, 4.6f * Size, Color, 3);
			}
		}
		else if(Style == 2)
		{
			// a bar above the head
			const vec2 From = Position + vec2(-24.0f * Size, -40.0f), To = Position + vec2(24.0f * Size, -40.0f);
			const float Width = 7.0f * Size;
			FxShapes::Line(Painter, From, To, Width + 3.0f, Width + 3.0f, Back, Back);
			Painter.Disc(From, (Width + 3.0f) / 2.0f, Back);
			Painter.Disc(To, (Width + 3.0f) / 2.0f, Back);
			const vec2 End = mix(From, To, Left);
			FxShapes::Line(Painter, From, End, Width, Width, Color, Light);
			Painter.Disc(From, Width / 2.0f, Color);
			Painter.Disc(End, Width / 2.0f, Light);
		}
		else
		{
			if(Style == 3)
			{
				// neon: a soft light around the thin line
				Painter.Additive(true);
				Arc(Painter, Position, Radius, Radius, Start, Start + Sweep, 11.0f * Size, FxShapes::Solid(Color, 0.22f * Alpha), 40);
				Painter.Additive(false);
			}
			else
				Arc(Painter, Position, Radius, Radius, 0.0f, 2.0f * pi, 6.5f * Size, Back, 40);
			if(Left > 0.0f)
			{
				Arc(Painter, Position, Radius, Radius, Start, Start + Sweep, (Style == 3 ? 2.6f : 4.4f) * Size, Color, 40);
				const vec2 Tip = Position + Turned(Start + Sweep) * Radius;
				Painter.Disc(Tip, 3.4f * Size, Light);
				Painter.Additive(true);
				Painter.Glow(Tip, 20.0f * Size, FxShapes::Solid(Color, 0.8f * Alpha));
				Painter.Additive(false);
			}
		}
	}

	const ColorRGBA New = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClFxNewColor));
	const ColorRGBA NewLight = FxShapes::MixColor(New, ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f), 0.65f);
	const ColorRGBA HookColor = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClFxHookSparksColor));
	const float HookSize = g_Config.m_ClFxHookSparksSize / 100.0f;
	if(g_Config.m_ClFxHookSparks && g_Config.m_ClFxHookSparksHold && Hooked)
	{
		// small bursts one after the other as long as the hook holds
		for(int i = 0; i < 2; i++)
		{
			const double Beat = Now / 0.34 + i * 0.5;
			HookSparks(Painter, g_Config.m_ClFxHookSparksStyle, Core.m_HookPos, (float)(Beat - std::floor(Beat)), HookSize * 0.62f, HookColor, (int)std::fmod(std::floor(Beat), 997.0) + i * 31, Alpha);
		}
	}
	for(const CMoment &Moment : m_aMoments)
	{
		const float Age = (float)(Now - Moment.m_Time);
		const float Length = Moment.m_Type == MOMENT_UNFREEZE ? 0.6f : 0.4f;
		if(Age < 0.0f || Age >= Length)
			continue;
		const float T = Age / Length;
		const float Out = 1.0f - (1.0f - T) * (1.0f - T);
		const float Fade = (1.0f - T) * Alpha;
		if(Moment.m_Type == MOMENT_AIR_JUMP)
		{
			// two small wings open below the feet
			for(int Side = -1; Side <= 1; Side += 2)
			{
				for(int i = 0; i < 4; i++)
				{
					const float Angle = -0.15f + i * 0.24f + Out * 0.5f;
					const vec2 Dir(std::cos(Angle) * Side, std::sin(Angle));
					const vec2 From = Moment.m_Pos + Dir * (8.0f + 8.0f * Out);
					const vec2 To = From + Dir * (26.0f - i * 4.0f) * (0.4f + 0.6f * Out);
					FxShapes::Line(Painter, From, To, 5.5f * (1.0f - T), 0.5f, FxShapes::Solid(NewLight, Fade), FxShapes::Solid(New, Fade));
				}
			}
			Arc(Painter, Moment.m_Pos + vec2(0.0f, 4.0f * Out), 10.0f + 20.0f * Out, 3.0f + 6.0f * Out, 0.0f, 2.0f * pi, 3.0f * (1.0f - T), FxShapes::Solid(NewLight, Fade), 24);
		}
		else if(Moment.m_Type == MOMENT_LAND)
		{
			// a wave runs along the floor and dust jumps up
			Arc(Painter, Moment.m_Pos, 14.0f + 54.0f * Out, 3.0f + 8.0f * Out, pi, 2.0f * pi, 5.0f * (1.0f - T) + 0.5f, FxShapes::Solid(NewLight, Fade), 24);
			for(int i = 0; i < 10; i++)
			{
				const float Side = i & 1 ? 1.0f : -1.0f;
				const float Far = (12.0f + 46.0f * FxShapes::Hash(i, 1)) * Out * Side;
				const float High = std::sin(T * pi) * (6.0f + 18.0f * FxShapes::Hash(i, 2));
				Painter.Disc(Moment.m_Pos + vec2(Far, -High), 3.6f * (1.0f - T), FxShapes::Solid(New, Fade));
			}
		}
		else if(Moment.m_Type == MOMENT_HOOK)
			HookSparks(Painter, g_Config.m_ClFxHookSparksStyle, Moment.m_Pos, T, HookSize, HookColor, (int)(Moment.m_Time * 10.0), Alpha);
		else
		{
			// the ice around the tee bursts into shards which fall down
			const ColorRGBA Ice(0.66f, 0.9f, 1.0f, std::min(1.0f, 2.0f * (1.0f - T)) * Alpha);
			const ColorRGBA White(1.0f, 1.0f, 1.0f, Ice.a);
			for(int i = 0; i < 14; i++)
			{
				const float Angle = 2.0f * pi * (i + FxShapes::Hash(i, 5) * 0.7f) / 14.0f;
				const float Far = 24.0f + 46.0f * Out * (0.5f + 0.5f * FxShapes::Hash(i, 6));
				const vec2 Pos = Moment.m_Pos + Turned(Angle) * Far + vec2(0.0f, 60.0f * T * T);
				const float Spin = Angle + T * 6.0f * (i & 1 ? 1.0f : -1.0f);
				const vec2 Long = Turned(Spin) * (4.0f + 5.0f * FxShapes::Hash(i, 7));
				const vec2 Wide = vec2(-Long.y, Long.x) * 0.45f;
				Painter.Quad(Pos - Long, Pos + Wide, Pos - Wide, Pos + Long, Ice, White, Ice, Ice);
			}
			Painter.Additive(true);
			Painter.Glow(Moment.m_Pos, 90.0f * (0.5f + Out), FxShapes::Solid(Ice, 0.7f * Fade));
			Painter.Additive(false);
		}
	}
	Painter.Finish();
}
