// Effects which show something about the own tee or mark what happened to it: the shadow on the floor,
// footprints, the reach of the hook, the jumps which are left, the time of the freeze and confetti at
// the finish. Everything lives in fixed arrays.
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
	// an ellipse which fades from the middle to the edge
	void Ellipse(CFxPainter &P, vec2 Center, float Rx, float Ry, ColorRGBA Middle, ColorRGBA Edge)
	{
		constexpr int PARTS = 16;
		vec2 Last = Center + vec2(Rx, 0.0f);
		for(int i = 1; i <= PARTS; i++)
		{
			const float A = 2.0f * pi * i / PARTS;
			const vec2 Next = Center + vec2(std::cos(A) * Rx, std::sin(A) * Ry);
			P.Quad(Center, Center, Last, Next, Middle, Middle, Edge, Edge);
			Last = Next;
		}
	}

	// a part of a circle as a thin band
	void Arc(CFxPainter &P, vec2 Center, float Radius, float From, float To, float Width, ColorRGBA Color, int Parts)
	{
		for(int i = 0; i < Parts; i++)
		{
			const float A0 = From + (To - From) * i / Parts, A1 = From + (To - From) * (i + 1) / Parts;
			const vec2 D0(std::cos(A0), std::sin(A0)), D1(std::cos(A1), std::sin(A1));
			P.Quad(Center + D0 * (Radius + Width / 2.0f), Center + D1 * (Radius + Width / 2.0f), Center + D0 * (Radius - Width / 2.0f), Center + D1 * (Radius - Width / 2.0f), Color, Color, Color, Color);
		}
	}
}

void CVisuals::OnMessage(int Msg, void *pRawMsg)
{
	if(Msg != NETMSGTYPE_SV_RACEFINISH || !g_Config.m_ClFxConfetti)
		return;
	const CNetMsg_Sv_RaceFinish *pMsg = static_cast<CNetMsg_Sv_RaceFinish *>(pRawMsg);
	if(pMsg->m_ClientId != GameClient()->m_Snap.m_LocalClientId)
		return;
	const vec2 From = GameClient()->m_aClients[pMsg->m_ClientId].m_RenderPos;
	for(int i = 0; i < (int)m_aConfetti.size(); i++)
	{
		CConfetti &Piece = m_aConfetti[i];
		const float Angle = -pi / 2.0f + (FxShapes::Hash(i, 1) - 0.5f) * 2.4f;
		const float Speed = 220.0f + 420.0f * FxShapes::Hash(i, 2);
		Piece.m_Pos = From;
		Piece.m_Vel = vec2(std::cos(Angle), std::sin(Angle)) * Speed;
		Piece.m_Life = 2.5f + 1.5f * FxShapes::Hash(i, 3);
		Piece.m_Hue = FxShapes::Hash(i, 4);
	}
}

void CVisuals::ResetExtras()
{
	for(CFootstep &Step : m_aFootsteps)
		Step.m_Time = -100.0;
	for(CConfetti &Piece : m_aConfetti)
		Piece.m_Life = 0.0f;
}

void CVisuals::RenderExtrasBehind(vec2 Position, float Alpha, bool InAir)
{
	if(!g_Config.m_ClFxShadow && !g_Config.m_ClFxFootprints && !g_Config.m_ClFxHookRange)
		return;
	const double Now = Client()->LocalTime();
	ColorRGBA Color = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClFxExtraColor));
	CFxPainter Painter(Graphics(), m_GlowTexture, m_StarTexture);

	if(g_Config.m_ClFxShadow)
	{
		vec2 Hit, Before;
		const vec2 Feet = Position + vec2(0.0f, 14.0f);
		if(Collision()->IntersectLine(Feet, Feet + vec2(0.0f, 480.0f), &Hit, &Before))
		{
			const float Height = std::max(0.0f, Before.y - Feet.y);
			const float Near = 1.0f - std::min(1.0f, Height / 480.0f);
			const vec2 Floor(Position.x, std::max(Before.y, Feet.y));
			Ellipse(Painter, Floor, 12.0f + 14.0f * Near, 3.0f + 3.0f * Near, ColorRGBA(0.0f, 0.0f, 0.0f, 0.55f * Near * Alpha), ColorRGBA(0.0f, 0.0f, 0.0f, 0.0f));
		}
	}

	if(g_Config.m_ClFxFootprints)
	{
		const float Moved = distance(Position, m_LastFootstepPos);
		// after a teleport the steps start anew
		if(Moved > 200.0f)
			m_LastFootstepPos = Position;
		else if(!InAir && Moved >= 22.0f)
		{
			m_NextFootstep = (m_NextFootstep + 1) % (int)m_aFootsteps.size();
			m_aFootsteps[m_NextFootstep] = {Position + vec2(m_NextFootstep & 1 ? 5.0f : -5.0f, 14.0f), Now};
			m_LastFootstepPos = Position;
		}
		for(const CFootstep &Step : m_aFootsteps)
		{
			const float Left = 1.0f - (float)(Now - Step.m_Time) / 4.0f;
			if(Left <= 0.0f || Left > 1.0f)
				continue;
			Ellipse(Painter, Step.m_Pos, 7.0f, 3.2f, ColorRGBA(Color.r, Color.g, Color.b, 0.9f * Left * Alpha), ColorRGBA(Color.r, Color.g, Color.b, 0.35f * Left * Alpha));
		}
	}

	if(g_Config.m_ClFxHookRange)
	{
		const float Radius = GameClient()->m_aTuning[g_Config.m_ClDummy].m_HookLength;
		constexpr int DASHES = 40;
		const float Turn = (float)std::fmod(Now * 0.1, 2.0 * pi);
		for(int i = 0; i < DASHES; i++)
		{
			const float From = Turn + 2.0f * pi * i / DASHES;
			Arc(Painter, Position, Radius, From, From + pi / DASHES, 2.0f, ColorRGBA(Color.r, Color.g, Color.b, 0.22f * Alpha), 2);
		}
		// bright where a tee can be reached
		const int LocalId = GameClient()->m_Snap.m_LocalClientId;
		for(int i = 0; i < MAX_CLIENTS; i++)
		{
			if(i == LocalId || !GameClient()->m_Snap.m_aCharacters[i].m_Active)
				continue;
			const vec2 Delta = GameClient()->m_aClients[i].m_RenderPos - Position;
			if(length(Delta) > Radius + 14.0f || length(Delta) < 1.0f)
				continue;
			const float A = std::atan2(Delta.y, Delta.x);
			Arc(Painter, Position, Radius, A - 0.14f, A + 0.14f, 6.0f, ColorRGBA(Color.r, Color.g, Color.b, 0.85f * Alpha), 8);
		}
	}
	Painter.Finish();
}

void CVisuals::RenderExtrasFront(vec2 Position, float Alpha)
{
	const int LocalId = GameClient()->m_Snap.m_LocalClientId;
	if(LocalId < 0)
		return;
	const float DeltaTime = std::min(Client()->RenderFrameTime(), 0.05f);
	const auto &Character = GameClient()->m_Snap.m_aCharacters[LocalId];
	const CCharacterCore &Core = GameClient()->m_aClients[LocalId].m_Predicted;
	CFxPainter Painter(Graphics(), m_GlowTexture, m_StarTexture);

	if(g_Config.m_ClFxJumps && Character.m_HasExtendedDisplayInfo)
	{
		const CNetObj_Character &Player = GameClient()->m_aClients[LocalId].m_RenderCur;
		const bool Grounded = Collision()->IsOnGround(vec2(Player.m_X, Player.m_Y), CCharacterCore::PhysicalSize());
		const int Total = std::clamp(absolute(Core.m_Jumps), 0, 10);
		int Used = Core.m_JumpedTotal + !Grounded;
		if(Core.m_Jumps == 1)
			Used = (Player.m_Jumped & 2) ? 1 : 0;
		else if(Core.m_Jumps == -1)
			Used = !Grounded;
		const int Left = Core.m_EndlessJump ? std::max(1, Total - Used) : std::clamp(Total - Used, 0, Total);
		for(int i = 0; i < Total; i++)
		{
			const vec2 Pos = Position + vec2((i - (Total - 1) / 2.0f) * 10.0f, 27.0f);
			Painter.Disc(Pos, 4.2f, ColorRGBA(0.0f, 0.0f, 0.0f, 0.6f * Alpha));
			Painter.Disc(Pos, 3.0f, i < Left ? ColorRGBA(0.55f, 0.9f, 1.0f, Alpha) : ColorRGBA(0.35f, 0.35f, 0.4f, 0.8f * Alpha));
		}
	}

	if(g_Config.m_ClFxFreezeRing && Core.m_FreezeEnd != 0)
	{
		// how much of the freeze is left, a full ring in deep freeze
		float Left = 1.0f;
		ColorRGBA Color(0.6f, 0.35f, 1.0f, 0.9f * Alpha);
		if(Core.m_FreezeEnd > 0)
		{
			const float Total = (float)std::max(1, Core.m_FreezeEnd - Core.m_FreezeStart);
			Left = std::clamp((Core.m_FreezeEnd - Client()->PredGameTick(g_Config.m_ClDummy)) / Total, 0.0f, 1.0f);
			Color = ColorRGBA(0.55f, 0.85f, 1.0f, 0.9f * Alpha);
		}
		Arc(Painter, Position, 34.0f, 0.0f, 2.0f * pi, 6.0f, ColorRGBA(0.0f, 0.0f, 0.0f, 0.45f * Alpha), 32);
		if(Left > 0.0f)
			Arc(Painter, Position, 34.0f, -pi / 2.0f, -pi / 2.0f + 2.0f * pi * Left, 4.0f, Color, 32);
	}

	if(g_Config.m_ClFxConfetti)
	{
		for(CConfetti &Piece : m_aConfetti)
		{
			if(Piece.m_Life <= 0.0f)
				continue;
			Piece.m_Life -= DeltaTime;
			// thrown up, then sinking slowly like paper
			Piece.m_Vel.y += 520.0f * DeltaTime;
			Piece.m_Vel.x -= Piece.m_Vel.x * std::min(1.0f, 1.8f * DeltaTime);
			Piece.m_Vel.y = std::min(Piece.m_Vel.y, 90.0f);
			Piece.m_Pos += Piece.m_Vel * DeltaTime;
			const float Spin = Piece.m_Life * 9.0f + Piece.m_Hue * 20.0f;
			const vec2 Along = vec2(std::cos(Spin * 0.5f), std::sin(Spin * 0.5f)) * 5.0f;
			const vec2 Across = vec2(-Along.y, Along.x) * (0.6f * std::sin(Spin));
			ColorRGBA Color = color_cast<ColorRGBA>(ColorHSLA(Piece.m_Hue, 0.95f, 0.6f));
			Color.a = std::min(1.0f, Piece.m_Life) * Alpha;
			Painter.Quad(Piece.m_Pos - Along - Across, Piece.m_Pos + Along - Across, Piece.m_Pos - Along + Across, Piece.m_Pos + Along + Across, Color, Color, Color, Color);
		}
	}
	Painter.Finish();
}
