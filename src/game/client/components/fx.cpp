#include "fx.h"

#include <base/math.h>

#include <engine/client.h>
#include <engine/graphics.h>
#include <engine/shared/config.h>
#include <engine/textrender.h>

#include <game/client/gameclient.h>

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
	return Col;
}

ColorRGBA Lighter(ColorRGBA Col, float Amount)
{
	return ColorRGBA(Col.r + (1.0f - Col.r) * Amount, Col.g + (1.0f - Col.g) * Amount, Col.b + (1.0f - Col.b) * Amount, Col.a);
}

} // namespace

// bits 10 to 19 of cl_fx_extra, in the order of the settings page
void CFx::RenderSkinExtras(vec2 P, float Now)
{
	IGraphics *pG = Graphics();
	const auto &Snap = GameClient()->m_Snap;
	const CTeeRenderInfo &Info = GameClient()->m_aClients[Snap.m_LocalClientId].m_RenderInfo;
	const ColorRGBA Main = Visible(Info.m_CustomColoredSkin ? Info.m_ColorBody : Info.m_BloodColor);
	const ColorRGBA Second = Info.m_CustomColoredSkin ? Visible(Info.m_ColorFeet) : Lighter(Main, 0.45f);
	const auto With = [](ColorRGBA Col, float Alpha) { return ColorRGBA(Col.r, Col.g, Col.b, Alpha); };
	const auto Enabled = [](int Index) { return (g_Config.m_ClFxExtra & (1 << (10 + Index))) != 0; };
	pG->TextureClear();
	pG->QuadsBegin();

	// 0: cat ears
	if(Enabled(0))
	{
		for(int Side = -1; Side <= 1; Side += 2)
		{
			const float Twitch = Frac(Now * 0.31f + Side * 0.13f) < 0.04f ? 3.0f : 0.0f;
			const vec2 Tip = P + vec2(Side * (30.0f + Twitch), -49.0f + Twitch);
			DrawTriangle(pG, Tip, P + vec2(Side * 31.0f, -12.0f), P + vec2(Side * 4.0f, -30.0f), With(Main, 1.0f));
			DrawTriangle(pG, mix(Tip, P, 0.14f), P + vec2(Side * 26.0f, -20.0f), P + vec2(Side * 12.0f, -29.0f), With(Lighter(Second, 0.3f), 1.0f));
		}
	}
	// 1: scarf which flies against the movement
	if(Enabled(1))
	{
		const float VelX = Snap.m_pLocalCharacter->m_VelX / 256.0f;
		if(std::fabs(VelX) > 1.0f)
			m_ScarfTarget = VelX > 0.0f ? -1.0f : 1.0f;
		m_ScarfSide += (m_ScarfTarget - m_ScarfSide) * std::min(1.0f, Client()->RenderFrameTime() * 8.0f);
		const float Strength = 0.35f + std::min(1.0f, std::fabs(VelX) / 10.0f) * 0.65f;
		vec2 Prev = P + vec2(0.0f, 14.0f);
		for(int i = 1; i <= 8; i++)
		{
			const float T = i / 8.0f;
			const vec2 Next = P + vec2(m_ScarfSide * (20.0f + 56.0f * T * Strength), 14.0f + 26.0f * T * (1.0f - Strength) + std::sin(Now * 9.0f - i * 0.8f) * 5.0f * T);
			DrawLine(pG, Prev, Next, 15.0f - 7.0f * T, With(i % 2 ? Main : Second, 0.95f));
			Prev = Next;
		}
	}
	// 2: two butterflies
	if(Enabled(2))
	{
		for(int i = 0; i < 2; i++)
		{
			const float A = Now * (0.9f + 0.25f * i) * (i ? -1.0f : 1.0f) + i * 2.4f;
			const vec2 C = P + vec2(std::cos(A) * 62.0f, std::sin(A * 1.7f) * 34.0f - 8.0f);
			const float Open = 0.25f + 0.75f * std::fabs(std::sin(Now * 11.0f + i));
			const ColorRGBA Wing = With(i ? Second : Main, 0.95f);
			for(int Side = -1; Side <= 1; Side += 2)
			{
				DrawTriangle(pG, C, C + vec2(Side * 14.0f * Open, -12.0f), C + vec2(Side * 13.0f * Open, 1.0f), Wing);
				DrawTriangle(pG, C, C + vec2(Side * 9.0f * Open, 2.0f), C + vec2(Side * 7.0f * Open, 11.0f), With(Lighter(Wing, 0.35f), 0.9f));
			}
			DrawLine(pG, C + vec2(0.0f, -6.0f), C + vec2(0.0f, 8.0f), 2.5f, ColorRGBA(0.15f, 0.12f, 0.12f, 1.0f));
		}
	}
	// 3: flames behind the back
	if(Enabled(3))
	{
		for(int i = 0; i < 9; i++)
		{
			const float A = -pi + i * pi / 8.0f;
			const vec2 Dir = direction(A), Side(-Dir.y, Dir.x);
			const float Length = 45.0f + 14.0f * std::fabs(std::sin(Now * 7.0f + i * 2.3f));
			const vec2 Root = P + Dir * 26.0f;
			const vec2 Tip = P + Dir * Length + vec2(std::sin(Now * 5.0f + i) * 4.0f, -8.0f);
			DrawTriangle(pG, Root - Side * 9.0f, Root + Side * 9.0f, Tip, With(Main, 0.6f));
			DrawTriangle(pG, Root - Side * 4.0f, Root + Side * 4.0f, mix(Root, Tip, 0.65f), With(Lighter(Second, 0.4f), 0.85f));
		}
	}
	// 4: crystals which float around
	if(Enabled(4))
	{
		for(int i = 0; i < 6; i++)
		{
			const float A = Now * 0.8f + i * pi / 3.0f;
			const vec2 C = P + vec2(std::cos(A) * 58.0f, std::sin(A) * 22.0f + std::sin(Now * 2.0f + i * 1.3f) * 8.0f);
			const float Size = 8.0f + 2.0f * std::sin(A);
			const ColorRGBA Col = With(i % 2 ? Main : Second, 0.9f);
			DrawTriangle(pG, C + vec2(0.0f, -Size), C + vec2(Size * 0.55f, 0.0f), C + vec2(-Size * 0.55f, 0.0f), Lighter(Col, 0.35f));
			DrawTriangle(pG, C + vec2(0.0f, Size), C + vec2(Size * 0.55f, 0.0f), C + vec2(-Size * 0.55f, 0.0f), Col);
		}
	}
	// 5: constellation
	if(Enabled(5))
	{
		vec2 aStar[8];
		for(int i = 0; i < 8; i++)
		{
			const float A = i * pi / 4.0f + Now * 0.25f;
			const float Radius = 52.0f + 18.0f * Hash(i, 11) + std::sin(Now * 1.5f + i) * 4.0f;
			aStar[i] = P + direction(A) * Radius;
		}
		for(int i = 0; i < 8; i++)
		{
			DrawLine(pG, aStar[i], aStar[(i + 1) % 8], 1.2f, With(Main, 0.45f));
			DrawDisc(pG, aStar[i], 2.5f + 1.5f * std::fabs(std::sin(Now * 2.0f + i * 1.7f)), With(Lighter(Second, 0.6f), 0.95f));
		}
	}
	// 6: waves running outwards
	if(Enabled(6))
	{
		for(int i = 0; i < 3; i++)
		{
			const float Phase = Frac(Now * 0.6f + i / 3.0f);
			DrawRing(pG, P, 32.0f + 42.0f * Phase, 2.5f * (1.0f - Phase) + 0.5f, 0.0f, 2.0f * pi, With(i % 2 ? Second : Main, 0.75f * (1.0f - Phase)));
		}
	}
	// 7: notes which rise
	if(Enabled(7))
	{
		for(int i = 0; i < 5; i++)
		{
			const float Phase = Frac(Now * 0.4f + i / 5.0f);
			const vec2 C = P + vec2((i % 2 ? 1.0f : -1.0f) * (34.0f + 14.0f * Hash(i, 12)) + std::sin(Phase * 8.0f + i) * 7.0f, 14.0f - 76.0f * Phase);
			const ColorRGBA Col = With(Lighter(i % 2 ? Second : Main, 0.2f), std::sin(Phase * pi));
			DrawDisc(pG, C, 5.0f, Col);
			DrawLine(pG, C + vec2(4.0f, 0.0f), C + vec2(4.0f, -17.0f), 2.2f, Col);
			DrawLine(pG, C + vec2(4.0f, -17.0f), C + vec2(11.0f, -11.0f), 3.0f, Col);
		}
	}
	// 8: rotating hexagon shield
	if(Enabled(8))
	{
		for(int i = 0; i < 6; i++)
		{
			const vec2 A = P + direction(Now * 0.7f + i * pi / 3.0f) * 50.0f;
			const vec2 B = P + direction(Now * 0.7f + (i + 1) * pi / 3.0f) * 50.0f;
			const float Glint = 0.35f + 0.5f * std::max(0.0f, std::sin(Now * 3.0f - i * 1.05f));
			DrawTriangle(pG, P, A, B, With(Main, 0.07f));
			DrawLine(pG, A, B, 3.0f, With(Second, Glint));
			DrawDisc(pG, A, 3.0f, With(Lighter(Main, 0.5f), 0.9f));
		}
	}
	// 9: bow on the head
	if(Enabled(9))
	{
		const vec2 C = P + vec2(8.0f, -35.0f + std::sin(Now * 2.0f));
		for(int Side = -1; Side <= 1; Side += 2)
		{
			DrawTriangle(pG, C, C + vec2(Side * 22.0f, -13.0f), C + vec2(Side * 23.0f, 9.0f), With(Main, 1.0f));
			DrawTriangle(pG, C, C + vec2(Side * 16.0f, -6.0f), C + vec2(Side * 16.0f, 3.0f), With(Lighter(Main, 0.3f), 1.0f));
		}
		DrawDisc(pG, C, 6.0f, With(Second, 1.0f));
	}

	pG->QuadsEnd();
}

void CFx::OnReset()
{
	m_vCombos.clear();
	m_vHits.clear();
	m_vLasers.clear();
	m_FireInitialized = false;
}

void CFx::OnHammerHit(vec2 Pos)
{
	if(!g_Config.m_ClFxHammer)
		return;
	if(m_vHits.size() < 32)
		m_vHits.push_back({Pos, (float)std::fmod(Client()->LocalTime(), 10000.0)});
}

void CFx::OnLaser(vec2 From, vec2 To, float Fade)
{
	if(g_Config.m_ClFxLaser && m_vLasers.size() < 64)
		m_vLasers.push_back({From, To, Fade, (int)(From.x * 3.0f + From.y * 7.0f)});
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

// ---------------------------------------------------------------- laser

void CFx::DrawLaserFx(vec2 From, vec2 To, float Fade, float Time, int Style, float Power, ColorRGBA Col, int Seed)
{
	const float P = std::clamp(Power, 0.2f, 2.0f);
	const vec2 Delta = To - From;
	const float Len = length(Delta);
	if(Len < 4.0f || Fade <= 0.0f)
		return;
	const vec2 D = Delta / Len, N(-D.y, D.x);
	const ColorRGBA Glow(Col.r, Col.g, Col.b, 1.0f);

	Graphics()->TextureClear();
	Graphics()->BlendAdditive();
	Graphics()->QuadsBegin();
	if(Style == 0)
	{
		// lightning: a jagged bolt that jumps 30 times a second, with a short branch
		const int Segs = std::clamp((int)(Len / 18.0f), 4, 60);
		const int Step = (int)(Time * 30.0f);
		vec2 Prev = From;
		for(int i = 1; i <= Segs; i++)
		{
			const float Fr = (float)i / Segs;
			const float Taper = std::sin(Fr * pi) * 0.8f + 0.2f;
			const vec2 Pt = i == Segs ? To : From + D * (Len * Fr) + N * ((Hash(Step * 53 + i, Seed) - 0.5f) * 16.0f * P * Taper);
			DrawLine(Graphics(), Prev, Pt, 7.0f * P, ColorRGBA(Glow.r, Glow.g, Glow.b, 0.25f * Fade));
			DrawLine(Graphics(), Prev, Pt, 1.7f * P, ColorRGBA(1.0f, 1.0f, 1.0f, 0.95f * Fade));
			if(i % 7 == 3)
				DrawLine(Graphics(), Pt, Pt + N * ((Hash(Step + i, Seed + 5) - 0.5f) * 40.0f * P) + D * 10.0f, 1.2f * P, ColorRGBA(Glow.r, Glow.g, Glow.b, 0.7f * Fade));
			Prev = Pt;
		}
	}
	else if(Style == 1)
	{
		// pulses run along the beam
		DrawLine(Graphics(), From, To, 5.0f * P, ColorRGBA(Glow.r, Glow.g, Glow.b, 0.18f * Fade));
		const int Count = std::clamp((int)(Len / 80.0f) + 1, 1, 12);
		for(int i = 0; i < Count; i++)
		{
			const float S = Frac(Time * 2.2f + (float)i / Count);
			const vec2 Pt = From + D * (Len * S);
			DrawDisc(Graphics(), Pt, 7.0f * P, ColorRGBA(Glow.r, Glow.g, Glow.b, 0.3f * Fade));
			DrawDisc(Graphics(), Pt, 3.0f * P, ColorRGBA(1.0f, 1.0f, 1.0f, 0.95f * Fade));
		}
	}
	else if(Style == 2)
	{
		// plasma: a wide soft halo and sparks that swim around the beam
		DrawLine(Graphics(), From, To, 16.0f * P * (0.85f + 0.15f * std::sin(Time * 9.0f)), ColorRGBA(Glow.r, Glow.g, Glow.b, 0.12f * Fade));
		DrawLine(Graphics(), From, To, 8.0f * P, ColorRGBA(Glow.r, Glow.g, Glow.b, 0.2f * Fade));
		const int Count = std::clamp((int)(Len / 14.0f), 6, 50);
		for(int i = 0; i < Count; i++)
		{
			const float Along = Frac(Hash(i, Seed) + Time * (0.2f + 0.3f * Hash(i, Seed + 1)));
			const vec2 Pt = From + D * (Len * Along) + N * (std::sin(Time * 7.0f + i * 1.9f) * 11.0f * P);
			DrawDisc(Graphics(), Pt, (1.2f + 1.6f * Hash(i, Seed + 2)) * P, ColorRGBA(1.0f, 1.0f, 1.0f, 0.85f * Fade * (0.5f + 0.5f * std::sin(Time * 12.0f + i))));
		}
	}
	else
	{
		// crystal: diamonds on the beam that breathe
		DrawLine(Graphics(), From, To, 2.0f * P, ColorRGBA(Glow.r, Glow.g, Glow.b, 0.35f * Fade));
		const float Gap = 26.0f;
		const int Count = std::clamp((int)(Len / Gap), 1, 60);
		for(int i = 0; i < Count; i++)
		{
			const vec2 C = From + D * (Gap * (i + 0.5f) + std::fmod(Time * 40.0f, Gap));
			if(distance(From, C) > Len)
				continue;
			const float Br = 0.75f + 0.25f * std::sin(Time * 5.0f + i * 0.9f);
			const vec2 A = C + D * (8.0f * P * Br), B = C - D * (8.0f * P * Br), E = C + N * (4.0f * P * Br), F = C - N * (4.0f * P * Br);
			Graphics()->SetColor(Glow.r, Glow.g, Glow.b, 0.8f * Fade);
			const IGraphics::CFreeformItem Item(A.x, A.y, E.x, E.y, F.x, F.y, B.x, B.y);
			Graphics()->QuadsDrawFreeform(&Item, 1);
			DrawLine(Graphics(), A, B, 1.2f, ColorRGBA(1.0f, 1.0f, 1.0f, 0.8f * Fade));
		}
	}
	// the hit at the end of the beam
	const float Out = 1.0f - Fade;
	DrawDisc(Graphics(), To, (9.0f + 8.0f * Out) * P, ColorRGBA(Glow.r, Glow.g, Glow.b, 0.45f * Fade));
	DrawDisc(Graphics(), To, 4.0f * P, ColorRGBA(1.0f, 1.0f, 1.0f, 0.9f * Fade));
	for(int i = 0; i < 5; i++)
	{
		const float A = Time * 3.0f + i * 2.0f * pi / 5.0f;
		DrawLine(Graphics(), To, To + vec2(std::cos(A), std::sin(A)) * (14.0f + 14.0f * Out) * P, 1.6f * P, ColorRGBA(Glow.r, Glow.g, Glow.b, 0.8f * Fade));
	}
	DrawRing(Graphics(), To, (6.0f + 28.0f * Out) * P, 1.8f * P * Fade + 0.3f, 0.0f, 2.0f * pi, ColorRGBA(Glow.r, Glow.g, Glow.b, 0.7f * Fade));
	Graphics()->QuadsEnd();
	Graphics()->BlendNormal();
}

// ---------------------------------------------------------------- everything that is drawn between hooks and tees

// ten effects around the own tee, one bit of cl_fx_extra each, in the order of the settings page
void CFx::RenderExtras(vec2 P, float Now)
{
	IGraphics *pG = Graphics();
	const auto Enabled = [](int Index) { return (g_Config.m_ClFxExtra & (1 << Index)) != 0; };
	pG->TextureClear();
	pG->QuadsBegin();

	// 0: pulsing aura
	if(Enabled(0))
	{
		const float Pulse = 0.5f + 0.5f * std::sin(Now * 3.0f);
		for(int i = 0; i < 4; i++)
			DrawDisc(pG, P, 36.0f + i * 7.0f + Pulse * 6.0f, Hue(0.75f, 0.07f));
	}
	// 1: three orbs circling the tee
	if(Enabled(1))
	{
		for(int i = 0; i < 3; i++)
		{
			const float A = Now * 2.5f + i * 2.0f * pi / 3.0f;
			const vec2 Pos = P + vec2(std::cos(A) * 52.0f, std::sin(A) * 30.0f);
			DrawDisc(pG, Pos, 10.0f, Hue(0.5f + i * 0.12f, 0.25f));
			DrawDisc(pG, Pos, 5.0f, Hue(0.5f + i * 0.12f, 0.9f));
		}
	}
	// 2: halo above the head
	if(Enabled(2))
	{
		const vec2 C = P + vec2(0.0f, -46.0f + std::sin(Now * 2.0f) * 3.0f);
		for(int i = 0; i < 24; i++)
		{
			const float A0 = i * 2.0f * pi / 24.0f, A1 = (i + 1) * 2.0f * pi / 24.0f;
			DrawLine(pG, C + vec2(std::cos(A0) * 24.0f, std::sin(A0) * 7.0f), C + vec2(std::cos(A1) * 24.0f, std::sin(A1) * 7.0f), 4.0f, ColorRGBA(1.0f, 0.85f, 0.3f, 0.9f));
		}
	}
	// 3: flapping wings
	if(Enabled(3))
	{
		const float Flap = std::sin(Now * 6.0f) * 10.0f;
		for(int Side = -1; Side <= 1; Side += 2)
		{
			const vec2 Root = P + vec2(Side * 24.0f, -4.0f);
			for(int i = 0; i < 5; i++)
			{
				const vec2 Tip = Root + vec2(Side * (50.0f - i * 6.0f), -30.0f + i * 11.0f - Flap * (1.0f - i * 0.18f));
				DrawLine(pG, Root + vec2(0.0f, i * 3.0f), Tip, 7.0f - i * 0.8f, ColorRGBA(0.85f, 0.92f, 1.0f, 0.75f - i * 0.08f));
			}
		}
	}
	// 4: twinkling stars
	if(Enabled(4))
	{
		for(int i = 0; i < 10; i++)
		{
			const float Life = Frac(Now * 0.7f + Hash(i, 1));
			const int Cycle = (int)(Now * 0.7f + Hash(i, 1));
			const vec2 Pos = P + vec2((Hash(Cycle * 31 + i, 2) - 0.5f) * 130.0f, (Hash(Cycle * 31 + i, 3) - 0.5f) * 110.0f);
			const float Size = std::sin(Life * pi) * 8.0f;
			const ColorRGBA Col(1.0f, 0.97f, 0.7f, std::sin(Life * pi));
			DrawLine(pG, Pos - vec2(Size, 0.0f), Pos + vec2(Size, 0.0f), 2.0f, Col);
			DrawLine(pG, Pos - vec2(0.0f, Size), Pos + vec2(0.0f, Size), 2.0f, Col);
		}
	}
	// 5: colored trail behind the tee
	if(Enabled(5))
	{
		if(Now - m_TrailTime > 0.015f || Now < m_TrailTime)
		{
			m_TrailTime = Now;
			// a teleport or respawn starts a new trail
			if(m_TrailSize > 0 && distance(m_aTrail[0], P) > 300.0f)
				m_TrailSize = 0;
			m_TrailSize = std::min(m_TrailSize + 1, TRAIL_LENGTH);
			for(int i = m_TrailSize - 1; i > 0; i--)
				m_aTrail[i] = m_aTrail[i - 1];
			m_aTrail[0] = P;
		}
		for(int i = 1; i < m_TrailSize; i++)
		{
			const float Left = 1.0f - (float)i / TRAIL_LENGTH;
			DrawLine(pG, m_aTrail[i - 1], m_aTrail[i], 26.0f * Left, Hue(Now * 0.3f - i * 0.02f, 0.6f * Left));
		}
	}
	// 6: rotating rainbow ring under the feet
	if(Enabled(6))
	{
		const vec2 C = P + vec2(0.0f, 32.0f);
		for(int i = 0; i < 32; i++)
		{
			const float A0 = i * 2.0f * pi / 32.0f, A1 = (i + 1) * 2.0f * pi / 32.0f;
			DrawLine(pG, C + vec2(std::cos(A0) * 46.0f, std::sin(A0) * 11.0f), C + vec2(std::cos(A1) * 46.0f, std::sin(A1) * 11.0f), 4.0f, Hue(i / 32.0f + Now * 0.5f, 0.85f));
		}
	}
	// 7: electric sparks
	if(Enabled(7))
	{
		const int Step = (int)(Now * 14.0f);
		for(int i = 0; i < 4; i++)
		{
			const float A = Hash(Step + i, 4) * 2.0f * pi;
			vec2 Last = P + direction(A) * 32.0f;
			for(int k = 1; k <= 3; k++)
			{
				const vec2 Next = P + direction(A + (Hash(Step * 7 + i, k) - 0.5f) * 0.6f) * (32.0f + k * 9.0f);
				DrawLine(pG, Last, Next, 2.5f, ColorRGBA(0.6f, 0.85f, 1.0f, 1.0f - k * 0.2f));
				Last = Next;
			}
		}
	}
	// 8: pixels rising around the tee
	if(Enabled(8))
	{
		for(int i = 0; i < 16; i++)
		{
			const float Life = Frac(Now * (0.5f + Hash(i, 5) * 0.5f) + Hash(i, 6));
			const vec2 Pos = P + vec2((Hash(i, 7) - 0.5f) * 90.0f, 36.0f - Life * 100.0f);
			DrawLine(pG, Pos, Pos + vec2(0.0f, 6.0f), 6.0f, ColorRGBA(0.3f, 1.0f, 0.5f, (1.0f - Life) * 0.9f));
		}
	}
	// 9: crown
	if(Enabled(9))
	{
		const vec2 C = P + vec2(0.0f, -36.0f);
		const ColorRGBA Gold(1.0f, 0.78f, 0.15f, 1.0f);
		DrawLine(pG, C + vec2(-20.0f, 0.0f), C + vec2(20.0f, 0.0f), 8.0f, Gold);
		for(int i = -1; i <= 1; i++)
		{
			const vec2 Tip = C + vec2(i * 17.0f, i == 0 ? -24.0f : -18.0f);
			pG->SetColor(Gold.r, Gold.g, Gold.b, Gold.a);
			const IGraphics::CFreeformItem Spike(Tip.x, Tip.y, Tip.x, Tip.y, C.x + i * 13.0f - 8.0f, C.y - 2.0f, C.x + i * 13.0f + 8.0f, C.y - 2.0f);
			pG->QuadsDrawFreeform(&Spike, 1);
			DrawDisc(pG, Tip, 3.5f, ColorRGBA(1.0f, 0.3f, 0.35f, 1.0f));
		}
	}

	pG->QuadsEnd();
}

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
	const bool Any = g_Config.m_ClFxHearts || g_Config.m_ClFxEmbers || g_Config.m_ClFxLightning || g_Config.m_ClFxHookRgb || g_Config.m_ClFxHookPulse || g_Config.m_ClFxHammer || g_Config.m_ClFxLaser || g_Config.m_ClFxExtra;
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

	if(g_Config.m_ClFxExtra && HaveTee)
	{
		RenderExtras(P, Now);
		RenderSkinExtras(P, Now);
	}
	if(!HaveTee || !(g_Config.m_ClFxExtra & (1 << 5)))
		m_TrailSize = 0;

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


	// ---- hook ----
	if(HaveTee && (g_Config.m_ClFxHookRgb || g_Config.m_ClFxHookPulse))
	{
		const CNetObj_Character &Cur = GameClient()->m_aClients[Snap.m_LocalClientId].m_RenderCur;
		if(Cur.m_HookState > 0)
		{
			const vec2 A = P, B(Cur.m_HookX, Cur.m_HookY);
			const float Len = distance(A, B);
			if(Len > 12.0f)
			{
				const vec2 D = (B - A) / Len, Nrm(-D.y, D.x);
				const bool Grabbed = Cur.m_HookState == HOOK_GRABBED;
				const float Fade = std::clamp(Len / 40.0f, 0.0f, 1.0f);
				if(g_Config.m_ClFxHookRgb)
				{
					const int N = std::clamp((int)(Len / 6.0f), 8, 90);
					vec2 Prev[3];
					for(int i = 0; i <= N; i++)
					{
						const float Fr = (float)i / N;
						const float Taper = std::sin(Fr * pi) * 0.7f + 0.3f; // calm at the ends
						const float Wave = std::sin(Fr * Len * 0.045f - Now * 12.0f) * 7.0f * Taper;
						const vec2 Base = A + D * (Len * Fr);
						const vec2 Pt[3] = {Base, Base + Nrm * Wave, Base - Nrm * Wave};
						const float Hh = Fr * 1.2f - Now * 0.9f;
						if(i > 0)
						{
							// glow, two rainbow strands and a bright core
							Line(Prev[0], Pt[0], 16.0f, Hue(Hh, 0.13f * Fade));
							Line(Prev[0], Pt[0], 7.0f, Hue(Hh + 0.1f, 0.35f * Fade));
							Line(Prev[1], Pt[1], 3.2f, Hue(Hh, 0.95f * Fade));
							Line(Prev[2], Pt[2], 3.2f, Hue(Hh + 0.5f, 0.95f * Fade));
							Line(Prev[0], Pt[0], 2.0f, ColorRGBA(1.0f, 1.0f, 1.0f, 0.85f * Fade));
						}
						for(int k = 0; k < 3; k++)
							Prev[k] = Pt[k];
					}
					// the head of the hook
					for(int k = 0; k < 6; k++)
					{
						const float Ak = Now * 4.0f + k * pi / 3.0f;
						Disc(B + vec2(std::cos(Ak), std::sin(Ak)) * 9.0f, 2.6f, Hue(k / 6.0f - Now * 0.9f, 0.9f));
					}
					Disc(B, 9.0f, Hue(-Now * 0.9f, 0.3f));
					Disc(B, 4.0f, ColorRGBA(1.0f, 1.0f, 1.0f, 0.9f));
				}
				if(g_Config.m_ClFxHookPulse)
				{
					// orbs run from the tee to the hook, bursts of rainbow rings at the place that was grabbed
					for(int i = 0; i < 6; i++)
					{
						const float S = Frac(Now * 1.6f + i / 6.0f);
						const vec2 Pt = A + D * (Len * S);
						Disc(Pt, 6.0f, Hue(S - Now * 0.7f, 0.28f * Fade));
						Disc(Pt, 3.0f, ColorRGBA(1.0f, 1.0f, 1.0f, 0.9f * Fade));
					}
					if(Grabbed)
					{
						for(int Ring = 0; Ring < 2; Ring++)
						{
							const float Ph = Frac(Now * 1.4f + Ring * 0.5f);
							Arc(B, 6.0f + 40.0f * Ph, 2.5f * (1.0f - Ph) + 0.4f, 0.0f, 2.0f * pi, Hue(Ph + Now * 0.5f, 0.85f * (1.0f - Ph)));
						}
						for(int i = 0; i < 10; i++)
						{
							const float Ph = Frac(Now * 2.0f + Hash(i, 1));
							const float Ai = 2.0f * pi * Hash(i, 2) + Now;
							Disc(B + vec2(std::cos(Ai), std::sin(Ai)) * (8.0f + 28.0f * Ph), 2.4f * (1.0f - Ph) + 0.4f, Hue(Hash(i, 3) + Now * 0.4f, 1.0f - Ph));
						}
					}
				}
			}
		}
	}

	Graphics()->QuadsEnd();
	Graphics()->BlendNormal();

	// ---- laser effects attached to the real beams ----
	if(g_Config.m_ClFxLaser)
	{
		const ColorRGBA LaserCol = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClFxLaserColor));
		for(const CLaserSeg &S : m_vLasers)
			DrawLaserFx(S.m_From, S.m_To, S.m_Fade, Now, std::clamp(g_Config.m_ClFxLaserStyle, 0, 3), g_Config.m_ClFxLaserPower / 100.0f, LaserCol, S.m_Seed);
	}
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
