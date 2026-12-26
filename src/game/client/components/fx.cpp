#include "fx.h"

#include "fx_painter.h"
#include "fx_shapes.h"

#include <base/math.h>

#include <engine/client.h>
#include <engine/graphics.h>
#include <engine/shared/config.h>
#include <engine/textrender.h>

#include <game/client/gameclient.h>
#include <game/mapitems.h>

#include <algorithm>
#include <cmath>

namespace {

float Hash(int I, int Salt)
{
	unsigned H = (unsigned)(I * 73856093) ^ (unsigned)(Salt * 19349663);
	H ^= H >> 13;
	H *= 0x5bd1e995u;
	H ^= H >> 15;
	return (H & 0xffffu) / 65535.0f;
}

float Frac(float V)
{
	return V - std::floor(V);
}

ColorRGBA Hue(float H, float Alpha = 1.0f)
{
	ColorRGBA C = color_cast<ColorRGBA>(ColorHSLA(Frac(H), 1.0f, 0.5f));
	C.a = Alpha;
	return C;
}

// small drawing helpers that work on an open quad batch
void DrawDisc(IGraphics *pG, vec2 C, float R, ColorRGBA Col)
{
	pG->SetColor(Col.r, Col.g, Col.b, Col.a);
	pG->DrawCircle(C.x, C.y, std::max(0.5f, R), 14);
}

void DrawLine(IGraphics *pG, vec2 A, vec2 B, float Width, ColorRGBA Col)
{
	const vec2 D = B - A;
	const float Len = length(D);
	if(Len < 0.001f)
		return;
	const vec2 N = vec2(-D.y, D.x) / Len * Width * 0.5f;
	pG->SetColor(Col.r, Col.g, Col.b, Col.a);
	const IGraphics::CFreeformItem Item(A.x - N.x, A.y - N.y, A.x + N.x, A.y + N.y, B.x - N.x, B.y - N.y, B.x + N.x, B.y + N.y);
	pG->QuadsDrawFreeform(&Item, 1);
}

void DrawRing(IGraphics *pG, vec2 C, float R, float Thick, float A0, float A1, ColorRGBA Col)
{
	const int Segs = std::max(2, (int)(std::fabs(A1 - A0) / (2.0f * pi) * 48.0f));
	pG->SetColor(Col.r, Col.g, Col.b, Col.a);
	for(int i = 0; i < Segs; i++)
	{
		const float a0 = A0 + (A1 - A0) * i / Segs, a1 = A0 + (A1 - A0) * (i + 1) / Segs;
		const IGraphics::CFreeformItem Item(C.x + std::cos(a0) * (R - Thick), C.y + std::sin(a0) * (R - Thick), C.x + std::cos(a0) * (R + Thick), C.y + std::sin(a0) * (R + Thick),
			C.x + std::cos(a1) * (R - Thick), C.y + std::sin(a1) * (R - Thick), C.x + std::cos(a1) * (R + Thick), C.y + std::sin(a1) * (R + Thick));
		pG->QuadsDrawFreeform(&Item, 1);
	}
}

void DrawTriangle(IGraphics *pG, vec2 A, vec2 B, vec2 C, ColorRGBA Col)
{
	pG->SetColor(Col.r, Col.g, Col.b, Col.a);
	const IGraphics::CFreeformItem Item(A.x, A.y, B.x, B.y, C.x, C.y, C.x, C.y);
	pG->QuadsDrawFreeform(&Item, 1);
}

// brightens very dark skin colors, so the effect can still be seen
ColorRGBA Visible(ColorRGBA Col)
{
	const float Brightest = std::max(Col.r, std::max(Col.g, Col.b));
	if(Brightest < 0.35f)
	{
		const float Add = 0.35f - Brightest;
		Col.r += Add;
		Col.g += Add;
		Col.b += Add;
	}
	Col.a = 1.0f;
	return Col;
}

} // namespace

void CFx::OnReset()
{
	m_vCombos.clear();
	m_vHits.clear();
	m_vLasers.clear();
	m_FireInitialized = false;
	m_HistorySize = 0;
}

void CFx::OnHammerHit(vec2 Pos)
{
	if(!g_Config.m_ClFxHammer)
		return;
	if(m_vHits.size() < 32)
		m_vHits.push_back({Pos, (float)std::fmod(Client()->LocalTime(), 10000.0)});
}

void CFx::OnLaser(vec2 From, vec2 To, float Fade, int Type, ColorRGBA Outer, ColorRGBA Inner)
{
	const bool Enabled = Type == LASERTYPE_SHOTGUN ? g_Config.m_ClFxShotgun != 0 : g_Config.m_ClFxLaser != 0;
	if(!Enabled || m_vLasers.size() >= 64)
		return;
	if(g_Config.m_ClFxLaserColorMode == 1)
	{
		Outer = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClFxLaserColor));
		Inner = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClFxLaserColor));
	}
	m_vLasers.push_back({From, To, Fade, (int)(From.x * 3.0f + From.y * 7.0f), Visible(Outer), Visible(Inner)});
}

// ---------------------------------------------------------------- hammer combo

void CFx::DrawCombo(vec2 Pos, int Count, float SinceHit, float Remaining, float SinceMilestone, int Style, float Power, ColorRGBA Col)
{
	const float P = std::clamp(Power, 0.2f, 2.0f);
	const float Pop = 1.0f + 0.55f * std::exp(-SinceHit * 11.0f); // every hit makes the number jump
	const float Alpha = std::clamp(Remaining * 4.0f, 0.0f, 1.0f);
	const float Size = 22.0f * P * Pop;
	char aText[16];
	str_format(aText, sizeof(aText), "x%d", Count);
	const bool Milestone = SinceMilestone >= 0.0f && SinceMilestone < 1.3f;

	// shapes first, the text comes afterwards
	Graphics()->TextureClear();
	Graphics()->BlendAdditive();
	Graphics()->QuadsBegin();
	if(Style == 1)
	{
		// a badge with a ring that runs out in one second: that is the time left for the next hit
		const float R = 17.0f * P * (0.9f + 0.1f * Pop);
		Graphics()->BlendNormal();
		DrawDisc(Graphics(), Pos, R, ColorRGBA(0.05f, 0.05f, 0.08f, 0.65f * Alpha));
		DrawRing(Graphics(), Pos, R, 1.6f * P, -pi / 2.0f, -pi / 2.0f + 2.0f * pi * std::clamp(Remaining, 0.0f, 1.0f), ColorRGBA(Col.r, Col.g, Col.b, Alpha));
	}
	else if(Style == 2)
	{
		// sparks fly off with every hit
		const float Out = 1.0f - std::exp(-SinceHit * 7.0f);
		for(int i = 0; i < 12; i++)
		{
			const float A = 2.0f * pi * i / 12.0f + Count * 0.7f;
			const vec2 D(std::cos(A), std::sin(A));
			const float R0 = 14.0f * P + 28.0f * P * Out * (0.7f + 0.3f * Hash(i, Count));
			DrawLine(Graphics(), Pos + D * R0, Pos + D * (R0 + 7.0f * P * (1.0f - Out)), 2.0f * P, ColorRGBA(Col.r, Col.g, Col.b, (1.0f - Out) * 0.9f * Alpha));
		}
	}
	else if(Style == 3)
	{
		// neon: a soft glow and a bar below that shows the time left
		for(int i = 3; i >= 1; i--)
			DrawDisc(Graphics(), Pos, (9.0f + 8.0f * i) * P * Pop, ColorRGBA(Col.r, Col.g, Col.b, 0.07f * Alpha));
		DrawLine(Graphics(), Pos + vec2(-24.0f * P, 19.0f * P), Pos + vec2(-24.0f * P + 48.0f * P * std::clamp(Remaining, 0.0f, 1.0f), 19.0f * P), 3.0f * P, ColorRGBA(Col.r, Col.g, Col.b, 0.9f * Alpha));
	}
	if(Milestone)
	{
		// 100 hits: three rings fly out
		for(int i = 0; i < 3; i++)
		{
			const float T = std::clamp((SinceMilestone - i * 0.12f) / 0.9f, 0.0f, 1.0f);
			if(T <= 0.0f || T >= 1.0f)
				continue;
			DrawRing(Graphics(), Pos, 14.0f + 70.0f * T, 3.0f * (1.0f - T) + 0.5f, 0.0f, 2.0f * pi, ColorRGBA(1.0f, 0.9f, 0.4f, 0.8f * (1.0f - T)));
		}
	}
	Graphics()->QuadsEnd();
	Graphics()->BlendNormal();

	// the number
	const float W = TextRender()->TextWidth(Size, aText);
	const ColorRGBA Text = Style == 3 ? ColorRGBA(std::min(1.0f, Col.r + 0.4f), std::min(1.0f, Col.g + 0.4f), std::min(1.0f, Col.b + 0.4f), 1.0f) : Col;
	TextRender()->TextColor(0.0f, 0.0f, 0.0f, 0.6f * Alpha);
	TextRender()->Text(Pos.x - W / 2.0f + 1.5f, Pos.y - Size * 0.55f + 1.5f, Size, aText);
	TextRender()->TextColor(Text.r, Text.g, Text.b, Alpha);
	TextRender()->Text(Pos.x - W / 2.0f, Pos.y - Size * 0.55f, Size, aText);
	if(Milestone)
	{
		const float S2 = 30.0f * P * (1.0f + 0.4f * std::exp(-SinceMilestone * 6.0f));
		const float W2 = TextRender()->TextWidth(S2, "100!");
		TextRender()->TextColor(1.0f, 0.9f, 0.4f, std::clamp(1.3f - SinceMilestone, 0.0f, 1.0f));
		TextRender()->Text(Pos.x - W2 / 2.0f, Pos.y - 46.0f * P - S2 * 0.5f, S2, "100!");
	}
	TextRender()->TextColor(TextRender()->DefaultTextColor());
}

// ---------------------------------------------------------------- laser and shotgun

void CFx::DrawLaserFx(vec2 From, vec2 To, float Fade, float Time, int Style, float Power, ColorRGBA Outer, ColorRGBA Inner, int Seed)
{
	CFxPainter Painter(Graphics(), GameClient()->m_Visuals.GlowTexture(), GameClient()->m_Visuals.StarTexture());
	FxShapes::Laser(Painter, From, To, Fade, Time, Style, std::clamp(Power, 0.2f, 2.0f), Outer, Inner, Seed);
	Painter.Finish();
}

// ---------------------------------------------------------------- effects behind and around the own tee

enum
{
	BACK_WINGS = 0,
	BACK_COMET,
	BACK_PORTAL,
	BACK_STARDUST,
	BACK_RIBBONS,
};

enum
{
	XMAS_VORTEX = 0,
	XMAS_GARLAND,
	XMAS_FROST,
	XMAS_TRAIL,
	XMAS_SALUTE,
};

void CFx::AddHistory(vec2 Pos, float Now)
{
	if(m_HistorySize > 0)
	{
		const float Since = Now - m_aHistoryTime[m_HistoryHead];
		// teleported, respawned or the time wrapped around
		if(distance(m_aHistory[m_HistoryHead], Pos) > 320.0f || Since < 0.0f || Since > 2.0f)
			m_HistorySize = 0;
		else if(Since < 0.018f)
			return;
	}
	m_HistoryHead = (m_HistoryHead + 1) % HISTORY_LENGTH;
	m_aHistory[m_HistoryHead] = Pos;
	m_aHistoryTime[m_HistoryHead] = Now;
	m_aHistoryId[m_HistoryHead] = m_HistoryNextId++;
	m_HistorySize = std::min(m_HistorySize + 1, (int)HISTORY_LENGTH);
}

void CFx::BackColors(float Now, ColorRGBA &Color, ColorRGBA &Color2) const
{
	if(g_Config.m_ClFxBackColorMode == 2)
	{
		Color = Hue(Now * 0.12f);
		Color2 = Hue(Now * 0.12f + 0.3f);
		return;
	}
	if(g_Config.m_ClFxBackColorMode == 1)
	{
		Color = Visible(color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClFxBackColor)));
		Color2 = FxShapes::MixColor(Color, ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f), 0.45f);
		return;
	}
	const int LocalId = GameClient()->m_Snap.m_LocalClientId;
	const CTeeRenderInfo &Info = GameClient()->m_aClients[LocalId].m_RenderInfo;
	Color = Visible(Info.m_CustomColoredSkin ? Info.m_ColorBody : Info.m_BloodColor);
	Color2 = Info.m_CustomColoredSkin ? Visible(Info.m_ColorFeet) : FxShapes::MixColor(Color, ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f), 0.45f);
}

void CFx::RenderBack(vec2 P, float Now)
{
	const int Back = g_Config.m_ClFxBack;
	const int Xmas = g_Config.m_ClFxXmas;
	const float Size = g_Config.m_ClFxBackSize / 100.0f;
	const float Amount = g_Config.m_ClFxXmasAmount / 100.0f;
	const vec2 Vel = GameClient()->m_PredictedChar.m_Vel;

	// the newest first
	vec2 aPoints[HISTORY_LENGTH];
	float aAges[HISTORY_LENGTH];
	int aIds[HISTORY_LENGTH];
	for(int i = 0; i < m_HistorySize; i++)
	{
		const int Index = (m_HistoryHead - i + HISTORY_LENGTH) % HISTORY_LENGTH;
		aPoints[i] = i == 0 ? P : m_aHistory[Index];
		aAges[i] = Now - m_aHistoryTime[Index];
		aIds[i] = m_aHistoryId[Index];
	}

	ColorRGBA Color, Color2;
	BackColors(Now, Color, Color2);
	CFxPainter Painter(Graphics(), GameClient()->m_Visuals.GlowTexture(), GameClient()->m_Visuals.StarTexture());
	if(Back & (1 << BACK_PORTAL))
		FxShapes::Portal(Painter, P, Now, Color, Color2, Size);
	if(Back & (1 << BACK_COMET))
	{
		// only the last part of the way, so it stays a tail
		int Num = 0;
		while(Num < m_HistorySize && aAges[Num] < 0.45f)
			Num++;
		FxShapes::Comet(Painter, aPoints, Num, Now, Color, Color2, Size);
	}
	if(Back & (1 << BACK_WINGS))
		FxShapes::Wings(Painter, P, Now, Color, Size, Vel);
	if(Back & (1 << BACK_STARDUST))
		FxShapes::Stardust(Painter, P, Now, Color, Color2, Size, Vel);
	if(Back & (1 << BACK_RIBBONS))
		FxShapes::Ribbons(Painter, P, Now, Color, Color2, Size, false);
	if(Xmas & (1 << XMAS_FROST))
		FxShapes::FrostAura(Painter, P, Now, Amount);
	if(Xmas & (1 << XMAS_TRAIL))
		FxShapes::SnowTrail(Painter, aPoints, aAges, aIds, m_HistorySize, Amount);
	if(Xmas & (1 << XMAS_SALUTE))
		FxShapes::Salute(Painter, P, Now);
	if(Xmas & (1 << XMAS_VORTEX))
		FxShapes::SnowVortex(Painter, P, Now, Amount, false);
	Painter.Finish();
}

void CFx::RenderFront(vec2 P, vec2 Vel)
{
	const bool Ribbons = (g_Config.m_ClFxBack & (1 << BACK_RIBBONS)) != 0;
	const bool Vortex = (g_Config.m_ClFxXmas & (1 << XMAS_VORTEX)) != 0;
	const bool Garland = (g_Config.m_ClFxXmas & (1 << XMAS_GARLAND)) != 0;
	if(!Ribbons && !Vortex && !Garland)
		return;
	const float Now = (float)std::fmod(Client()->LocalTime(), 10000.0);
	CFxPainter Painter(Graphics(), GameClient()->m_Visuals.GlowTexture(), GameClient()->m_Visuals.StarTexture());
	if(Ribbons)
	{
		ColorRGBA Color, Color2;
		BackColors(Now, Color, Color2);
		FxShapes::Ribbons(Painter, P, Now, Color, Color2, g_Config.m_ClFxBackSize / 100.0f, true);
	}
	if(Vortex)
		FxShapes::SnowVortex(Painter, P, Now, g_Config.m_ClFxXmasAmount / 100.0f, true);
	if(Garland)
		FxShapes::Garland(Painter, P, Now, std::clamp(-Vel.x * 0.5f, -10.0f, 10.0f));
	Painter.Finish();
}

// ---------------------------------------------------------------- everything that is drawn between hooks and tees

void CFx::RenderEffects()
{
	const int State = Client()->State();
	if(State != IClient::STATE_ONLINE && State != IClient::STATE_DEMOPLAYBACK)
	{
		m_vCombos.clear();
		m_vHits.clear();
		m_vLasers.clear();
		return;
	}
	const bool Any = g_Config.m_ClFxHearts || g_Config.m_ClFxEmbers || g_Config.m_ClFxLightning || g_Config.m_ClFxHammer || g_Config.m_ClFxLaser || g_Config.m_ClFxShotgun || g_Config.m_ClFxBack || g_Config.m_ClFxXmas;
	if(!Any)
	{
		m_vCombos.clear();
		m_vHits.clear();
		m_vLasers.clear();
		return;
	}

	// the world is still mapped to the screen here, everything is drawn in world coordinates
	const CScreenRect View = Graphics()->GetScreen();
	const float L = View.m_TopLeft.x, T0 = View.m_TopLeft.y;
	const float W = View.m_BottomRight.x - View.m_TopLeft.x;
	const float H = View.m_BottomRight.y - View.m_TopLeft.y;
	const float Now = (float)std::fmod(Client()->LocalTime(), 10000.0);
	const float Scale = std::clamp(H / 700.0f, 1.0f, 3.0f);

	const auto &Snap = GameClient()->m_Snap;
	const bool HaveTee = Snap.m_pLocalCharacter && !Snap.m_SpecInfo.m_Active && Snap.m_LocalClientId >= 0 && Snap.m_LocalClientId < MAX_CLIENTS;
	const vec2 P = HaveTee ? GameClient()->m_aClients[Snap.m_LocalClientId].m_RenderPos : vec2(0.0f, 0.0f);

	if(HaveTee && (g_Config.m_ClFxBack || g_Config.m_ClFxXmas))
	{
		AddHistory(P, Now);
		RenderBack(P, Now);
	}
	else
		m_HistorySize = 0;

	// ---- hammer combo: a hit of my hammer on another tee ----
	if(g_Config.m_ClFxHammer && HaveTee)
	{
		const int Fire = GameClient()->m_Controls.m_aInputData[g_Config.m_ClDummy].m_Fire;
		if(Snap.m_pLocalCharacter->m_Weapon == WEAPON_HAMMER && (Fire & 1))
			m_LastSwing = Now; // pressed or held
		else if(m_FireInitialized && Fire != m_LastFire && Snap.m_pLocalCharacter->m_Weapon == WEAPON_HAMMER)
			m_LastSwing = Now;
		m_LastFire = Fire;
		m_FireInitialized = true;
		for(const CHit &Hit : m_vHits)
		{
			if(Now - m_LastSwing > 0.6f)
				continue; // someone else's hit
			int Victim = -1;
			float Best = 80.0f;
			for(int i = 0; i < MAX_CLIENTS; i++)
			{
				if(i == Snap.m_LocalClientId || !Snap.m_aCharacters[i].m_Active)
					continue;
				const float Dist = distance(GameClient()->m_aClients[i].m_RenderPos, Hit.m_Pos);
				if(Dist < Best)
				{
					Best = Dist;
					Victim = i;
				}
			}
			if(Victim < 0)
				continue;
			CCombo *pCombo = nullptr;
			for(CCombo &C : m_vCombos)
				if(C.m_ClientId == Victim)
					pCombo = &C;
			if(pCombo == nullptr)
			{
				m_vCombos.push_back({Victim, 0, -100.0f, -1.0f, -100.0f});
				pCombo = &m_vCombos.back();
			}
			if(Hit.m_Time - pCombo->m_LastHitTime < 0.05f)
				continue; // the same hit arrived twice (predicted and from the server)
			pCombo->m_LastHitTime = Hit.m_Time;
			pCombo->m_Last = Now;
			pCombo->m_Count++;
			if(pCombo->m_Count % 100 == 0)
				pCombo->m_Milestone = Now;
		}
	}
	m_vHits.clear();
	// the combo is lost after one second without a hit
	m_vCombos.erase(std::remove_if(m_vCombos.begin(), m_vCombos.end(), [&](const CCombo &C) {
		return Now - C.m_Last > 1.0f && (C.m_Milestone < 0.0f || Now - C.m_Milestone > 1.3f);
	}),
		m_vCombos.end());

	// ---- helpers for the old effects (kept: hearts, embers, storm, hook) ----
	// ---- drawing helpers ----
	const auto Disc = [&](vec2 C, float R, ColorRGBA Col) {
		Graphics()->SetColor(Col.r, Col.g, Col.b, Col.a);
		Graphics()->DrawCircle(C.x, C.y, R, 14);
	};
	const auto Line = [&](vec2 A, vec2 B, float Width, ColorRGBA Col) {
		const vec2 D = B - A;
		const float Len = length(D);
		if(Len < 0.001f)
			return;
		const vec2 N = vec2(-D.y, D.x) / Len * Width * 0.5f;
		Graphics()->SetColor(Col.r, Col.g, Col.b, Col.a);
		const IGraphics::CFreeformItem Item(A.x - N.x, A.y - N.y, A.x + N.x, A.y + N.y, B.x - N.x, B.y - N.y, B.x + N.x, B.y + N.y);
		Graphics()->QuadsDrawFreeform(&Item, 1);
	};
	const auto Rect = [&](float X0, float Y0, float X1, float Y1, ColorRGBA C) {
		Graphics()->SetColor(C.r, C.g, C.b, C.a);
		const IGraphics::CFreeformItem Item(X0, Y0, X1, Y0, X0, Y1, X1, Y1);
		Graphics()->QuadsDrawFreeform(&Item, 1);
	};
	[[maybe_unused]] const auto Arc = [&](vec2 C, float R, float Thick, float A0, float A1, ColorRGBA Col) {
		const int Segs = std::max(2, (int)(std::fabs(A1 - A0) / (2.0f * pi) * 48.0f));
		Graphics()->SetColor(Col.r, Col.g, Col.b, Col.a);
		for(int i = 0; i < Segs; i++)
		{
			const float a0 = A0 + (A1 - A0) * i / Segs, a1 = A0 + (A1 - A0) * (i + 1) / Segs;
			const IGraphics::CFreeformItem Item(C.x + std::cos(a0) * (R - Thick), C.y + std::sin(a0) * (R - Thick), C.x + std::cos(a0) * (R + Thick), C.y + std::sin(a0) * (R + Thick),
				C.x + std::cos(a1) * (R - Thick), C.y + std::sin(a1) * (R - Thick), C.x + std::cos(a1) * (R + Thick), C.y + std::sin(a1) * (R + Thick));
			Graphics()->QuadsDrawFreeform(&Item, 1);
		}
	};
	[[maybe_unused]] const auto Tri = [&](vec2 A, vec2 B, vec2 C, ColorRGBA CA, ColorRGBA CB, ColorRGBA CC) {
		Graphics()->SetColor4(CA, CB, CC, CC);
		const IGraphics::CFreeformItem Item(A.x, A.y, B.x, B.y, C.x, C.y, C.x, C.y);
		Graphics()->QuadsDrawFreeform(&Item, 1);
	};
	const auto Heart = [&](vec2 C, float Size, ColorRGBA Col) {
		Graphics()->SetColor(Col.r, Col.g, Col.b, Col.a);
		const int N = 20;
		for(int i = 0; i < N; i++)
		{
			const float t0 = 2.0f * pi * i / N, t1 = 2.0f * pi * (i + 1) / N;
			const auto Pt = [&](float t) {
				const float s = std::sin(t);
				return C + vec2(16.0f * s * s * s, -(13.0f * std::cos(t) - 5.0f * std::cos(2 * t) - 2.0f * std::cos(3 * t) - std::cos(4 * t))) * (Size / 17.0f);
			};
			const vec2 A = Pt(t0), B = Pt(t1);
			const IGraphics::CFreeformItem Item(C.x, C.y, A.x, A.y, B.x, B.y, B.x, B.y);
			Graphics()->QuadsDrawFreeform(&Item, 1);
		}
	};
	[[maybe_unused]] const auto Star = [&](vec2 C, float R, float Angle, int Rays, float Width, ColorRGBA Col) {
		for(int i = 0; i < Rays; i++)
		{
			const float A = Angle + 2.0f * pi * i / Rays;
			Line(C - vec2(std::cos(A), std::sin(A)) * R * 0.15f, C + vec2(std::cos(A), std::sin(A)) * R, Width, Col);
		}
	};


	Graphics()->TextureClear();

	// ================= pass 1: normal blending =================
	Graphics()->BlendNormal();
	Graphics()->QuadsBegin();
	if(HaveTee && g_Config.m_ClFxHearts)
	{
		for(int i = 0; i < 5; i++)
		{
			const float Ph = Frac(Now * 0.45f + i / 5.0f);
			const vec2 C = P + vec2(std::sin(Ph * 6.0f + i * 1.7f) * 16.0f + (Hash(i, 1) - 0.5f) * 24.0f, -30.0f - 80.0f * Ph);
			Heart(C, 6.0f + 4.0f * Hash(i, 2), ColorRGBA(1.0f, 0.3f + 0.2f * Hash(i, 3), 0.5f, std::sin(Ph * pi) * 0.9f));
		}
	}
	Graphics()->QuadsEnd();

	// ================= pass 2: glowing things, additive =================
	Graphics()->BlendAdditive();
	Graphics()->QuadsBegin();

	if(g_Config.m_ClFxEmbers)
	{
		for(int i = 0; i < 60; i++)
		{
			const float Ph = Frac(Hash(i, 1) + Now * (0.05f + 0.06f * Hash(i, 2)));
			const float X = L + W * Hash(i, 3) + std::sin(Now * 1.2f + i) * W * 0.02f;
			const float Y = T0 + H * (1.05f - 1.1f * Ph);
			Disc(vec2(X, Y), (1.2f + 1.6f * Hash(i, 4)) * Scale, ColorRGBA(1.0f, 0.45f + 0.3f * Hash(i, 5), 0.1f, std::sin(Ph * pi) * 0.8f));
		}
	}
	if(g_Config.m_ClFxLightning)
	{
		const float Slot = 7.0f;
		const int SlotIndex = (int)std::floor(Now / Slot);
		const float Local = Now - SlotIndex * Slot - (1.0f + Hash(SlotIndex, 9) * 4.5f);
		if(Local > 0.0f && Local < 0.5f)
		{
			const float Pulse = std::max(std::max(0.0f, 1.0f - Local * 6.0f), std::max(0.0f, 0.7f - std::fabs(Local - 0.22f) * 6.0f));
			Rect(L, T0, L + W, T0 + H, ColorRGBA(0.6f, 0.7f, 1.0f, 0.22f * Pulse));
			vec2 Cur(L + W * (0.15f + 0.7f * Hash(SlotIndex, 1)), T0);
			for(int k = 0; k < 9; k++)
			{
				const vec2 Next = Cur + vec2((Hash(SlotIndex * 13 + k, 2) - 0.5f) * W * 0.12f, H * 0.11f);
				Line(Cur, Next, 5.0f * Scale, ColorRGBA(0.5f, 0.6f, 1.0f, 0.35f * Pulse));
				Line(Cur, Next, 1.8f * Scale, ColorRGBA(1.0f, 1.0f, 1.0f, 0.9f * Pulse));
				Cur = Next;
			}
		}
	}


	Graphics()->QuadsEnd();
	Graphics()->BlendNormal();

	// ---- laser and shotgun effects attached to the real beams ----
	for(const CLaserSeg &S : m_vLasers)
		DrawLaserFx(S.m_From, S.m_To, S.m_Fade, Now, std::clamp(g_Config.m_ClFxLaserStyle, 0, FxShapes::NUM_LASER_STYLES - 1), g_Config.m_ClFxLaserPower / 100.0f, S.m_Outer, S.m_Inner, S.m_Seed);
	m_vLasers.clear();

	// ---- combo numbers under the tee that was hit ----
	if(g_Config.m_ClFxHammer)
	{
		const ColorRGBA ComboCol = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClFxHammerColor));
		for(const CCombo &C : m_vCombos)
		{
			if(!Snap.m_aCharacters[C.m_ClientId].m_Active)
				continue;
			const vec2 Pos = GameClient()->m_aClients[C.m_ClientId].m_RenderPos + vec2(0.0f, 56.0f);
			DrawCombo(Pos, C.m_Count, Now - C.m_Last, std::clamp(1.0f - (Now - C.m_Last), 0.0f, 1.0f), C.m_Milestone < 0.0f ? -1.0f : Now - C.m_Milestone, std::clamp(g_Config.m_ClFxHammerStyle, 0, 3), g_Config.m_ClFxHammerPower / 100.0f, ComboCol);
		}
	}
}
