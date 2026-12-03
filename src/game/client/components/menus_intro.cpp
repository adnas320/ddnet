#include "menus.h"

#include <base/time.h>

#include <engine/graphics.h>
#include <engine/keys.h>
#include <engine/shared/config.h>
#include <engine/textrender.h>

#include <game/client/gameclient.h>
#include <game/client/ui.h>

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <vector>

#include <algorithm>
#include <cmath>
#include <vector>

namespace {

float Hash01(int n)
{
	unsigned x = (unsigned)n * 374761393u + 668265263u;
	x = (x ^ (x >> 13)) * 1274126177u;
	x ^= x >> 16;
	return (float)(x & 0xffff) / 65535.0f;
}

} // namespace

// Тёмный фиолетово-чёрный полупрозрачный градиент с медленным переливом (диагональные волны).
// Frame — общий прямоугольник, по которому считается градиент, чтобы составные панели не имели шва.
void CMenus::DrawSparkiGradientIn(const CUIRect &Frame, const CUIRect &Rect, int Corners, float Rounding)
{
	const float T = (float)(time_get() % (time_freq() * 3600)) / (float)time_freq();
	// основа: тёмный фиолетовый слева снизу -> чёрный справа сверху
	const auto Base = [&](float X, float Y) {
		const float U = Frame.w > 0.0f ? std::clamp((X - Frame.x) / Frame.w, 0.0f, 1.0f) : 0.0f;
		const float V = Frame.h > 0.0f ? std::clamp((Y - Frame.y) / Frame.h, 0.0f, 1.0f) : 0.0f;
		const float K = std::clamp(0.55f * (1.0f - U) * 0.6f + 0.55f * V * 0.7f + 0.1f, 0.0f, 1.0f);
		return ColorRGBA(0.20f * K, 0.05f * K, 0.40f * K, 0.62f);
	};
	Rect.Draw4(Base(Rect.x, Rect.y), Base(Rect.x + Rect.w, Rect.y), Base(Rect.x, Rect.y + Rect.h), Base(Rect.x + Rect.w, Rect.y + Rect.h), Corners, Rounding);

	// перелив: две медленные волны, бегущие по диагонали; рисуются полосами внутри панели
	const auto Sheen = [&](float X, float Y) {
		const float U = Frame.w > 0.0f ? (X - Frame.x) / Frame.w : 0.0f;
		const float V = Frame.h > 0.0f ? (Y - Frame.y) / Frame.h : 0.0f;
		const float W1 = 0.5f + 0.5f * std::sin((U * 1.0f - V * 0.9f) * 5.5f - T * 0.55f);
		const float W2 = 0.5f + 0.5f * std::sin((U * 0.7f + V * 0.8f) * 8.0f + T * 0.4f);
		const float K = std::pow(0.6f * W1 + 0.4f * W2, 1.6f);
		return ColorRGBA(0.34f, 0.10f, 0.70f, 0.38f * K);
	};
	CUIRect Inner = Rect;
	const float Inset = Rounding * 0.35f;
	Inner.Margin(Inset, &Inner);
	if(Inner.w > 4.0f && Inner.h > 4.0f)
	{
		const int Strips = 40;
		const float Sw = Inner.w / Strips;
		for(int i = 0; i < Strips; i++)
		{
			const float X0 = Inner.x + Sw * i, X1 = X0 + Sw + 0.4f;
			CUIRect Strip(X0, Inner.y, X1 - X0, Inner.h);
			Strip.Draw4(Sheen(X0, Inner.y), Sheen(X1, Inner.y), Sheen(X0, Inner.y + Inner.h), Sheen(X1, Inner.y + Inner.h), IGraphics::CORNER_NONE, 0.0f);
		}
	}
}

// Неоновая обводка: тонкая линия и две «кометы» по замкнутому контуру. Контур задан вершинами (x, y, радиус скругления)
void CMenus::DrawSparkiBorderPath(const std::vector<vec3> &vCorners)
{
	if(vCorners.size() < 3)
		return;
	const float T = (float)(time_get() % (time_freq() * 3600)) / (float)time_freq();

	// собираем ломаную: у каждой вершины с радиусом > 0 точки дуги (квадратичная кривая между точками касания)
	std::vector<vec2> vPts;
	const int Count = (int)vCorners.size();
	for(int i = 0; i < Count; i++)
	{
		const vec3 &Cur = vCorners[i];
		const vec2 V(Cur.x, Cur.y);
		if(Cur.z <= 0.01f)
		{
			vPts.push_back(V);
			continue;
		}
		const vec3 &Pv = vCorners[(i + Count - 1) % Count];
		const vec3 &Nx = vCorners[(i + 1) % Count];
		const vec2 ToPrev = vec2(Pv.x, Pv.y) - V, ToNext = vec2(Nx.x, Nx.y) - V;
		const float R = std::min(Cur.z, std::min(length(ToPrev), length(ToNext)) * 0.5f);
		const vec2 A = V + normalize(ToPrev) * R, B = V + normalize(ToNext) * R;
		const int Seg = 10;
		for(int s = 0; s <= Seg; s++)
		{
			const float U = (float)s / Seg;
			vPts.push_back(A * ((1 - U) * (1 - U)) + V * (2 * (1 - U) * U) + B * (U * U));
		}
	}

	std::vector<float> vCum(vPts.size() + 1, 0.0f);
	for(size_t i = 0; i < vPts.size(); i++)
		vCum[i + 1] = vCum[i] + length(vPts[(i + 1) % vPts.size()] - vPts[i]);
	const float P = vCum.back();
	if(P <= 1.0f)
		return;
	const auto PointAt = [&](float S) {
		S = std::fmod(S, P);
		if(S < 0.0f)
			S += P;
		const size_t Idx = std::min<size_t>(std::upper_bound(vCum.begin(), vCum.end(), S) - vCum.begin() - 1, vPts.size() - 1);
		const float Len = vCum[Idx + 1] - vCum[Idx];
		const float U = Len > 0.0001f ? (S - vCum[Idx]) / Len : 0.0f;
		return vPts[Idx] + (vPts[(Idx + 1) % vPts.size()] - vPts[Idx]) * U;
	};

	const int N = std::max(120, (int)(P / 5.0f));
	const float Lap = 12.0f; // секунд на полный круг — медленно
	const float Head = std::fmod(T / Lap, 1.0f) * P;
	const float TailLen = P * 0.18f;
	IGraphics *pG = Graphics();
	pG->TextureClear();
	pG->BlendAdditive();
	pG->QuadsBegin();
	for(int i = 0; i < N; i++)
	{
		const float S0 = P * i / N, S1 = P * (i + 1) / N;
		const vec2 A = PointAt(S0), B = PointAt(S1);
		float Best = 1e9f;
		for(int c = 0; c < 2; c++)
		{
			float D = std::fmod(Head + c * P * 0.5f - S0, P);
			if(D < 0.0f)
				D += P;
			Best = std::min(Best, D);
		}
		const float Comet = Best < TailLen ? std::pow(1.0f - Best / TailLen, 1.6f) : 0.0f;
		vec2 Dv = B - A;
		const float L = length(Dv);
		if(L < 0.0001f)
			continue;
		const vec2 Nv = vec2(-Dv.y, Dv.x) / L;
		const auto Line = [&](float Th, float Alpha) {
			pG->SetColor(0.62f, 0.38f, 1.0f, Alpha);
			const IGraphics::CFreeformItem It(A + Nv * Th, B + Nv * Th, A - Nv * Th, B - Nv * Th);
			pG->QuadsDrawFreeform(&It, 1);
		};
		Line(0.35f, 0.25f);
		if(Comet > 0.0f)
		{
			Line(2.2f, 0.07f * Comet); // свечение
			Line(1.2f, 0.18f * Comet);
			pG->SetColor(0.9f, 0.8f, 1.0f, 0.95f * Comet);
			const IGraphics::CFreeformItem It(A + Nv * 0.55f, B + Nv * 0.55f, A - Nv * 0.55f, B - Nv * 0.55f);
			pG->QuadsDrawFreeform(&It, 1);
		}
	}
	pG->QuadsEnd();
	pG->BlendNormal();
}

// Прямоугольник: скругления только там, где они есть у панели (Corners — как у CUIRect::Draw)
void CMenus::DrawSparkiBorder(const CUIRect &Rect, int Corners, float Rounding)
{
	const float X0 = Rect.x, Y0 = Rect.y, X1 = Rect.x + Rect.w, Y1 = Rect.y + Rect.h;
	const auto Rad = [&](int Flag) { return (Corners & Flag) ? Rounding : 0.0f; };
	DrawSparkiBorderPath({vec3(X0, Y0, Rad(IGraphics::CORNER_TL)), vec3(X1, Y0, Rad(IGraphics::CORNER_TR)), vec3(X1, Y1, Rad(IGraphics::CORNER_BR)), vec3(X0, Y1, Rad(IGraphics::CORNER_BL))});
}

// Настройки: панель + верхний блок правой колонки, контур идёт по общей форме
void CMenus::DrawSparkiBorderSettings(const CUIRect &Main, const CUIRect &Top, float Rounding)
{
	const float X0 = Main.x, Y0 = Main.y, X1 = Main.x + Main.w, Y1 = Main.y + Main.h;
	const float XR = Top.x + Top.w, YT = Top.y + Top.h;
	DrawSparkiBorderPath({vec3(X0, Y0, 0.0f), vec3(XR, Y0, 0.0f), vec3(XR, YT, Rounding), vec3(X1, YT, 0.0f), vec3(X1, Y1, Rounding), vec3(X0, Y1, Rounding)});
}

// Фиолетовый «галактический» фон меню: тёмный градиент, медленные туманности и мерцающие звёзды
void CMenus::RenderPurpleBackground()
{
	Ui()->MapScreen();
	const CUIRect Screen = *Ui()->Screen();
	const float T = (float)(time_get() % (time_freq() * 3600)) / (float)time_freq();
	IGraphics *pG = Graphics();
	pG->TextureClear();

	Screen.Draw4(ColorRGBA(0.16f, 0.05f, 0.30f, 1.0f), ColorRGBA(0.03f, 0.01f, 0.08f, 1.0f), ColorRGBA(0.07f, 0.02f, 0.16f, 1.0f), ColorRGBA(0.02f, 0.0f, 0.05f, 1.0f), IGraphics::CORNER_NONE, 0.0f);

	pG->BlendAdditive();
	pG->QuadsBegin();
	// туманности: большие мягкие пятна из колец, плавно дрейфуют
	for(int i = 0; i < 6; i++)
	{
		const float Px = Screen.w * (0.12f + 0.76f * Hash01(i * 7 + 1)) + std::sin(T * 0.05f + i * 1.7f) * 40.0f;
		const float Py = Screen.h * (0.12f + 0.76f * Hash01(i * 7 + 2)) + std::cos(T * 0.04f + i * 2.3f) * 30.0f;
		const float Base = Screen.h * (0.22f + 0.18f * Hash01(i * 7 + 3));
		const bool Pink = Hash01(i * 7 + 4) > 0.6f;
		for(int Ring = 0; Ring < 10; Ring++)
		{
			const float K = (float)Ring / 10.0f;
			pG->SetColor(Pink ? 0.55f : 0.30f, Pink ? 0.12f : 0.10f, Pink ? 0.60f : 0.75f, 0.012f);
			pG->DrawCircle(Px, Py, Base * (1.0f - K * 0.8f), 40);
		}
	}
	// звёзды
	for(int i = 0; i < 160; i++)
	{
		const float Px = Screen.w * Hash01(i * 5 + 11), Py = Screen.h * Hash01(i * 5 + 12);
		const float Size = 0.6f + 1.6f * Hash01(i * 5 + 13) * Hash01(i * 5 + 13);
		const float Tw = 0.5f + 0.5f * std::sin(T * (0.6f + 1.6f * Hash01(i * 5 + 14)) + Hash01(i * 5 + 15) * 6.28f);
		const float A = 0.15f + 0.75f * Tw * (0.4f + 0.6f * Hash01(i * 5 + 16));
		pG->SetColor(0.85f, 0.78f, 1.0f, A);
		pG->DrawCircle(Px, Py, Size, 8);
		if(Size > 1.7f)
		{
			pG->SetColor(0.7f, 0.5f, 1.0f, A * 0.18f);
			pG->DrawCircle(Px, Py, Size * 3.2f, 12);
		}
	}
	pG->QuadsEnd();
	pG->BlendNormal();
}

void CMenus::DrawSparkiGradient(const CUIRect &Rect, int Corners, float Rounding)
{
	DrawSparkiGradientIn(Rect, Rect, Corners, Rounding);
}

// ---------------------------------------------------------------------------------------------
// Частицы на фоне главного меню (перенос React Bits «Particles»): облако точек в 3D медленно
// вращается и покачивается, курсор отталкивает частицы, клик пускает волну света.
// ---------------------------------------------------------------------------------------------
void CMenus::RenderParticles(const CUIRect &Area)
{
	struct SParticle
	{
		vec3 m_Pos;
		float m_aRandom[4];
		ColorRGBA m_Color;
	};
	struct SBurst
	{
		vec2 m_Pos;
		float m_Age;
	};
	static std::vector<SParticle> s_vParticles;
	static std::vector<SBurst> s_vBursts;
	static double s_Clock = 0.0, s_Spin = 0.0, s_Reveal = 0.0;
	static vec2 s_Pointer(0.0f, 0.0f);
	static float s_Active = 0.0f;
	static int64_t s_Last = 0;

	const int Count = 220;
	const float Spread = 10.0f;
	const float Depth = 10.0f;
	const float Camera = 20.0f;
	const float Focal = 1.0f / std::tan(7.5f * pi / 180.0f);
	const float BurstSeconds = 1.5f;
	const float BurstSpeed = 300.0f;
	const float BurstWidth = 27.0f;
	const float HoverRadius = 100.0f;

	if(s_vParticles.empty())
	{
		uint32_t State = 0x9e3779b9u;
		const auto Next = [&State]() {
			State ^= State << 13;
			State ^= State >> 17;
			State ^= State << 5;
			return (State & 0xFFFFFF) / (float)0x1000000;
		};
		const ColorRGBA aPalette[4] = {ColorRGBA(0.86f, 0.76f, 1.0f, 1.0f), ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f), ColorRGBA(0.66f, 0.46f, 1.0f, 1.0f), ColorRGBA(0.92f, 0.62f, 1.0f, 1.0f)};
		for(int i = 0; i < Count; i++)
		{
			float x, y, z, Len;
			do
			{
				x = Next() * 2.0f - 1.0f;
				y = Next() * 2.0f - 1.0f;
				z = Next() * 2.0f - 1.0f;
				Len = x * x + y * y + z * z;
			} while(Len > 1.0f || Len == 0.0f);
			const float R = std::cbrt(Next());
			SParticle P;
			P.m_Pos = vec3(x * R, y * R, z * R);
			for(float &Value : P.m_aRandom)
				Value = Next();
			P.m_Color = aPalette[(int)(Next() * 4.0f) % 4];
			s_vParticles.push_back(P);
		}
	}

	const int64_t Now = time_get();
	const float Dt = s_Last == 0 ? 1.0f / 60.0f : std::clamp((float)(Now - s_Last) / (float)time_freq(), 0.0005f, 0.05f);
	s_Last = Now;
	const float Pace = Dt * 0.12f;
	s_Clock += Pace;
	s_Spin += Pace * 0.6f;
	s_Reveal = std::min(1.0, s_Reveal + Dt / 1.8f);

	// курсор и клики
	const vec2 Mouse = Ui()->MousePos();
	const bool Inside = Area.Inside(Mouse);
	if(s_Active < 0.001f && Inside)
		s_Pointer = Mouse;
	s_Pointer += (Mouse - s_Pointer) * (1.0f - std::exp(-Dt / 0.06f));
	s_Active += ((Inside ? 1.0f : 0.0f) - s_Active) * (1.0f - std::exp(-Dt / 0.2f));
	if(Inside && Ui()->MouseButtonClicked(0))
	{
		s_vBursts.push_back({Mouse, 0.0f});
		if(s_vBursts.size() > 4)
			s_vBursts.erase(s_vBursts.begin());
	}
	for(SBurst &Burst : s_vBursts)
		Burst.m_Age += Dt;
	s_vBursts.erase(std::remove_if(s_vBursts.begin(), s_vBursts.end(), [&](const SBurst &B) { return B.m_Age >= BurstSeconds; }), s_vBursts.end());

	// вращение всего облака
	const float Elapsed = (float)s_Clock * 1000.0f;
	const float RX = std::sin(Elapsed * 0.0002f) * 0.1f, RY = std::cos(Elapsed * 0.0005f) * 0.15f, RZ = (float)s_Spin;
	const float sx = std::sin(RX), cx = std::cos(RX), sy = std::sin(RY), cy = std::cos(RY), sz = std::sin(RZ), cz = std::cos(RZ);
	const float M[9] = {
		cy * cz + sy * sx * sz, cx * sz, -sy * cz + cy * sx * sz,
		-cy * sz + sy * sx * cz, cx * cz, sy * sz + cy * sx * cz,
		sy * cx, -sx, cy * cx};

	const float Aspect = Area.w / Area.h;
	const float Reveal = (float)s_Reveal;
	const float RevealEase = 1.0f - std::pow(1.0f - Reveal, 3.0f);
	const float Time = (float)s_Clock;

	Graphics()->TextureClear();
	Graphics()->BlendAdditive();
	Graphics()->QuadsBegin();
	for(const SParticle &P : s_vParticles)
	{
		const float *R = P.m_aRandom;
		const vec3 Pos = P.m_Pos * Spread;
		const vec3 PosD(Pos.x, Pos.y, Pos.z * Depth);
		const vec3 Wobble(std::sin(Time * R[2] + 6.28f * R[3]) * (0.1f + 1.4f * R[0]), std::sin(Time * R[1] + 6.28f * R[0]) * (0.1f + 1.4f * R[3]), std::sin(Time * R[3] + 6.28f * R[1]) * (0.1f + 1.4f * R[2]));
		const vec3 World(
			M[0] * PosD.x + M[3] * PosD.y + M[6] * PosD.z + Wobble.x,
			M[1] * PosD.x + M[4] * PosD.y + M[7] * PosD.z + Wobble.y,
			M[2] * PosD.x + M[5] * PosD.y + M[8] * PosD.z + Wobble.z - (1.0f - RevealEase) * 70.0f);
		const float Ahead = Camera - World.z;
		if(Ahead < 0.1f || Ahead > 100.0f)
			continue;
		const float Dist = std::sqrt(World.x * World.x + World.y * World.y + Ahead * Ahead);
		float X = Area.x + ((World.x * Focal / Aspect / Ahead) * 0.5f + 0.5f) * Area.w;
		float Y = Area.y + ((-World.y * Focal / Ahead) * 0.5f + 0.5f) * Area.h;

		// курсор отталкивает частицы
		if(s_Active > 0.001f)
		{
			const vec2 Delta(X - s_Pointer.x, Y - s_Pointer.y);
			const float Reach = length(Delta);
			const float Falloff = std::exp(-(Delta.x * Delta.x + Delta.y * Delta.y) / (HoverRadius * HoverRadius)) * s_Active;
			if(Reach > 0.001f)
			{
				X += Delta.x / Reach * HoverRadius * 0.5f * Falloff;
				Y += Delta.y / Reach * HoverRadius * 0.5f * Falloff;
			}
		}
		// волны от кликов
		float Flash = 0.0f;
		for(const SBurst &Burst : s_vBursts)
		{
			const float Progress = Burst.m_Age / BurstSeconds;
			const vec2 Delta(X - Burst.m_Pos.x, Y - Burst.m_Pos.y);
			const float Reach = length(Delta);
			if(Reach < 0.001f)
				continue;
			const float Wave = std::exp(-std::pow((Reach - Progress * BurstSpeed) / BurstWidth, 2.0f));
			const float Fade = (1.0f - Progress) * (1.0f - Progress);
			const float Ramp = std::clamp(Reach / 18.0f, 0.0f, 1.0f);
			X += Delta.x / Reach * Wave * Fade * 33.0f * Ramp;
			Y += Delta.y / Reach * Wave * Fade * 33.0f * Ramp;
			Flash += Wave * Fade;
		}

		const float Diameter = 120.0f * (1.0f + 1.0f * (R[0] - 0.5f)) / Dist * (1.0f + std::min(Flash, 1.0f) * 0.6f);
		const float Radius = std::max(Diameter, 0.8f) * 0.5f;
		const float Twinkle = 1.0f - 0.3f * 0.6f * (0.5f + 0.5f * std::sin(Time * (6.0f + R[1] * 14.0f) + R[3] * 40.0f));
		const float Far = std::clamp((100.0f - Ahead) / 10.0f, 0.0f, 1.0f);
		const float Edge = std::clamp((Ahead - 1.0f) / 3.0f, 0.0f, 1.0f);
		const float Rev = std::clamp(Reveal * 1.6f - R[2] * 0.6f, 0.0f, 1.0f);
		const float Alpha = std::min(1.0f, Twinkle * (1.0f + Flash * 1.4f)) * Far * Edge * Rev * Rev * 0.9f;
		if(Alpha < 0.01f)
			continue;
		Graphics()->SetColor(P.m_Color.r, P.m_Color.g, P.m_Color.b, Alpha);
		Graphics()->DrawCircle(X, Y, Radius, 10);
		Graphics()->SetColor(P.m_Color.r, P.m_Color.g, P.m_Color.b, Alpha * 0.14f);
		Graphics()->DrawCircle(X, Y, Radius * 2.6f + 1.5f, 14);
	}
	Graphics()->QuadsEnd();
	Graphics()->BlendNormal();
}

// ---------------------------------------------------------------------------------------------
// Название «Galaxy Client» (перенос React Bits «StrokeText»): буквы рисуются по очереди слева направо,
// затем заливка проходит волной, под буквами поднимается тень. При наведении мыши рисуется заново.
// ---------------------------------------------------------------------------------------------
void CMenus::RenderGalaxyTitle(const CUIRect &Area)
{
	static int64_t s_Start = 0;
	static bool s_WasHover = false;
	const int64_t Now = time_get();
	if(s_Start == 0)
		s_Start = Now;
	float T = (float)(Now - s_Start) / (float)time_freq();

	const bool Hover = Area.Inside(Ui()->MousePos());
	const float DrawDuration = 1.6f, FillDelay = 0.2f, Stagger = 0.05f;
	const float FillDuration = std::max(0.4f, DrawDuration * 0.5f);
	const float Total = DrawDuration + FillDelay + FillDuration + 14 * Stagger;
	if(Hover && !s_WasHover && T > Total)
		s_Start = Now, T = 0.0f; // hoverRedraw
	s_WasHover = Hover;

	const char *pText = "Galaxy Client";
	const int Len = (int)str_length(pText);
	const float FontSize = std::min(Area.h * 0.72f, Area.w / 6.2f);
	TextRender()->SetPreferredFont("fonts/RussoOne-Regular.ttf");
	const float TextW = TextRender()->TextWidth(FontSize, pText, -1, -1.0f);
	const float X0 = Area.x + (Area.w - TextW) / 2.0f;
	const float Y0 = Area.y + (Area.h - FontSize) / 2.0f;

	const auto EaseOut2 = [](float t) {
		t = std::clamp(t, 0.0f, 1.0f);
		return 1.0f - (1.0f - t) * (1.0f - t);
	};
	const auto EaseInOut2 = [](float t) {
		t = std::clamp(t, 0.0f, 1.0f);
		return t < 0.5f ? 2.0f * t * t : 1.0f - std::pow(-2.0f * t + 2.0f, 2.0f) / 2.0f;
	};

	const float FillT = (T - (DrawDuration + FillDelay)) / FillDuration;
	const float Wipe = EaseInOut2(FillT);
	const float Lift = FontSize * 0.06f * EaseOut2((T - (DrawDuration + FillDelay + FillDuration * 0.3f)) / (FillDuration * 1.4f));

	const ColorRGBA Stroke(0.655f, 0.545f, 0.98f, 1.0f); // #A78BFA
	const ColorRGBA Fill(0.96f, 0.93f, 1.0f, 1.0f);

	// мягкое свечение под всем названием
	TextRender()->TextOutlineColor(0.0f, 0.0f, 0.0f, 0.0f);
	const float GlowAlpha = 0.10f * EaseOut2(T / 1.2f);
	TextRender()->TextColor(Stroke.r, Stroke.g, Stroke.b, GlowAlpha);
	for(int Dx = -1; Dx <= 1; Dx += 2)
		for(int Dy = -1; Dy <= 1; Dy += 2)
			TextRender()->Text(X0 + Dx * 2.2f, Y0 + Dy * 2.2f, FontSize, pText, -1.0f);

	// тень, поднимающаяся при заливке
	if(Lift > 0.01f)
	{
		CUIRect Clip(X0 - 4.0f, Y0 - 6.0f, (TextW + 8.0f) * Wipe, FontSize * 1.5f);
		Ui()->ClipEnable(&Clip);
		TextRender()->TextColor(Stroke.r, Stroke.g, Stroke.b, 0.5f);
		TextRender()->Text(X0 + Lift, Y0 + Lift, FontSize, pText, -1.0f);
		Ui()->ClipDisable();
	}

	// «рисование»: у каждой буквы свой момент старта, контур проходит буквой слева направо
	TextRender()->TextOutlineColor(Stroke.r, Stroke.g, Stroke.b, 0.9f);
	TextRender()->TextColor(Stroke.r, Stroke.g, Stroke.b, 1.0f);
	for(int i = 0; i < Len; i++)
	{
		if(pText[i] == ' ')
			continue;
		const float Cx = X0 + TextRender()->TextWidth(FontSize, pText, i, -1.0f);
		const float Cw = TextRender()->TextWidth(FontSize, pText + i, 1, -1.0f);
		const float P = EaseOut2((T - i * Stagger) / DrawDuration);
		if(P <= 0.0f)
			continue;
		CUIRect Clip(Cx - 3.0f, Y0 - 6.0f, (Cw + 6.0f) * P, FontSize * 1.5f);
		Ui()->ClipEnable(&Clip);
		TextRender()->Text(X0, Y0, FontSize, pText, -1.0f);
		Ui()->ClipDisable();
	}

	// заливка проходит волной слева направо; контур остаётся фиолетовым
	if(Wipe > 0.0f)
	{
		CUIRect Clip(X0 - 4.0f, Y0 - 6.0f, (TextW + 8.0f) * Wipe, FontSize * 1.5f);
		Ui()->ClipEnable(&Clip);
		TextRender()->TextColor(Fill);
		TextRender()->Text(X0, Y0, FontSize, pText, -1.0f);
		Ui()->ClipDisable();
	}

	TextRender()->TextColor(TextRender()->DefaultTextColor());
	TextRender()->TextOutlineColor(TextRender()->DefaultTextOutlineColor());
	TextRender()->SetPreferredFont("");
}

// ---------------------------------------------------------------------------------------------
// Ползунок громкости (перенос React Bits «WakeSlider»): столбики, при движении ползунка по ним
// пробегает волна — чем быстрее двигаешь, тем она выше, позади ползунка шире, чем впереди.
// ---------------------------------------------------------------------------------------------
void CMenus::DoWakeSlider(int *pValue, const CUIRect &Rect, const char *pLabel)
{
	struct SWake
	{
		float m_Head = -1.0f; // позиция головы (0..1), пружина за значением
		float m_HeadVel = 0.0f;
		float m_Speed = 0.0f; // сглаженная скорость, %/с
		float m_SpeedVel = 0.0f;
		float m_LastAmp = 0.0f;
	};
	static std::unordered_map<const void *, SWake> s_Wakes;
	SWake &Wake = s_Wakes[pValue];

	const int Min = 0, Max = 100;
	const int Bars = 28;
	const float Gap = 2.0f;
	const float Rest = 0.22f;
	const float Sensitivity = 1.0f, Reach = 6.0f, Skew = 0.6f, Glide = 0.3f, Smoothing = 100.0f;
	const float FullSpeed = 320.0f;

	CUIRect Row = Rect, Label, Track, ValueRect;
	Row.VSplitLeft(Row.w * 0.38f, &Label, &Row);
	Row.VSplitRight(40.0f, &Track, &ValueRect);
	Track.VMargin(4.0f, &Track);
	Ui()->DoLabel(&Label, pLabel, 11.0f, TEXTALIGN_ML);

	// ввод: тянем мышью по дорожке
	const void *pId = pValue;
	bool Dragging = false;
	if(Ui()->CheckActiveItem(pId))
	{
		if(!Ui()->MouseButton(0))
			Ui()->SetActiveItem(nullptr);
		else
			Dragging = true;
	}
	else if(Ui()->HotItem() == pId && Ui()->MouseButtonClicked(0))
	{
		Ui()->SetActiveItem(pId);
		Dragging = true;
	}
	if(Ui()->MouseHovered(&Track))
		Ui()->SetHotItem(pId);
	if(Dragging)
	{
		const float Ratio = std::clamp((Ui()->MouseX() - Track.x) / Track.w, 0.0f, 1.0f);
		*pValue = CUi::ms_LogarithmicScrollbarScale.ToAbsolute(Ratio, Min, Max);
	}

	const float Target = CUi::ms_LogarithmicScrollbarScale.ToRelative(*pValue, Min, Max) * 100.0f; // в процентах дорожки
	if(Wake.m_Head < 0.0f)
		Wake.m_Head = Target;

	// две пружины: голова за значением и скорость за скоростью головы
	const float Dt = std::min(Client()->RenderFrameTime(), 0.05f);
	const float W0 = 9.23f / Glide;
	const float Acc = W0 * W0 * (Target - Wake.m_Head) - 2.0f * W0 * Wake.m_HeadVel;
	Wake.m_HeadVel += Acc * Dt;
	Wake.m_Head += Wake.m_HeadVel * Dt;
	const float Wv = 2000.0f / Smoothing;
	const float SAcc = Wv * Wv * (Wake.m_HeadVel - Wake.m_Speed) - 2.5f * Wv * Wake.m_SpeedVel;
	Wake.m_SpeedVel += SAcc * Dt;
	Wake.m_Speed += Wake.m_SpeedVel * Dt;

	const float H = Wake.m_Head / 100.0f * (Bars - 1);
	const float Amp0 = std::clamp(std::abs(Wake.m_Speed) * Sensitivity / FullSpeed, 0.0f, 1.0f);
	const float Amp = Amp0 * Amp0 * (3.0f - 2.0f * Amp0);
	const float Dir = Wake.m_Speed < 0.0f ? -1.0f : 1.0f;
	const float R = 1.5f + (Reach - 1.5f) * Amp;
	const float Behind = R * (1.0f + Skew), Ahead = R * (1.0f - 0.5f * Skew);
	const int Lit = (int)std::round(H);

	const float BarW = (Track.w - Gap * (Bars - 1)) / Bars;
	const bool Active = Ui()->CheckActiveItem(pId);
	for(int i = 0; i < Bars; i++)
	{
		const float D = i - H;
		const float Rr = D * Dir < 0.0f ? Behind : Ahead;
		float Lift = 0.0f;
		if(std::abs(D) < Rr)
		{
			const float Cs = std::cos(pi * D / (2.0f * Rr));
			Lift = Amp * Cs * Cs;
		}
		const float Scale = Rest + Lift * (1.0f - Rest);
		const float BarH = Track.h * Scale;
		CUIRect Bar(Track.x + i * (BarW + Gap), Track.y + (Track.h - BarH) / 2.0f, BarW, BarH);
		ColorRGBA Color = i <= Lit ? ColorRGBA(0.80f, 0.66f, 1.0f, Active ? 1.0f : 0.92f) : ColorRGBA(0.20f, 0.11f, 0.36f, 0.85f);
		if(i <= Lit)
		{
			// гребень волны чуть светлее
			Color.r += (1.0f - Color.r) * Lift * 0.8f;
			Color.g += (1.0f - Color.g) * Lift * 0.8f;
			Color.b += (1.0f - Color.b) * Lift * 0.3f;
		}
		else if(Ui()->HotItem() == pId)
			Color.a = 1.0f;
		Bar.Draw(Color, IGraphics::CORNER_ALL, BarW * 0.5f);
	}

	char aValue[16];
	str_format(aValue, sizeof(aValue), "%d%%", *pValue);
	TextRender()->TextColor(0.85f, 0.78f, 1.0f, 0.85f);
	Ui()->DoLabel(&ValueRect, aValue, 11.0f, TEXTALIGN_MR);
	TextRender()->TextColor(TextRender()->DefaultTextColor());
}
