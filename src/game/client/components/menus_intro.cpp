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

	// перелив: четыре угла панели медленно меняют цвет между тёмным фиолетовым и чёрным.
	// Один цельный четырёхугольник, поэтому никаких полос и швов
	const auto Wave = [&](float Phase, float Speed) { return 0.5f + 0.5f * std::sin(T * Speed + Phase); };
	const auto Corner = [&](float U, float V, float Phase, float Speed) {
		const float K = std::pow(Wave(Phase + (U * 1.3f - V * 1.1f) * 2.4f, Speed), 1.5f);
		return ColorRGBA(0.30f * K, 0.08f * K, 0.62f * K, 0.34f * K);
	};
	Rect.Draw4(Corner(0, 0, 0.0f, 0.45f), Corner(1, 0, 1.7f, 0.38f), Corner(0, 1, 3.4f, 0.5f), Corner(1, 1, 5.0f, 0.42f), Corners, Rounding);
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
// Фон главного меню «Scanner» (перенос React Bits «Scanner»): тонкие линии-волны, по которым
// пробегает светящийся скан; курсор раздвигает линии вокруг себя и подсвечивает их, клик пускает
// кольцо света, при первом показе линии «включаются» сканом. Шейдер из оригинала посчитан на CPU
// и нарисован линиями; плотность, волна, хвост, цвета и скан-линии CRT взяты из оригинала.
// ---------------------------------------------------------------------------------------------
namespace {

float ScSmoother(float x)
{
	x = std::clamp(x, 0.0f, 1.0f);
	return x * x * x * (x * (x * 6.0f - 15.0f) + 10.0f);
}

float ScSmoothstep(float a, float b, float x)
{
	const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
	return t * t * (3.0f - 2.0f * t);
}

float ScSignal(float x, float y, float t)
{
	float w = std::sin(x * 1.3f + t * 0.7f);
	w += std::sin(y * 1.7f - t * 0.52f) * 0.8f;
	w += std::sin((x + y) * 0.9f + t * 0.91f) * 0.6f;
	w += std::sin((x - y) * 1.53f - t * 0.63f) * 0.42f;
	return w * 0.35f;
}

float ScHash(float a, float b)
{
	const float v = std::sin(a * 127.1f + b * 311.7f) * 43758.5453f;
	return v - std::floor(v);
}

} // namespace

void CMenus::RenderScanner(const CUIRect &Area)
{
	struct SPing
	{
		vec2 m_Uv;
		float m_Age = -1.0f;
	};
	static SPing s_aPings[6];
	static int s_PingIndex = 0;
	static float s_Wave = 0.0f, s_Sweep = -0.39f, s_Intro = 0.0f, s_Presence = 0.0f, s_Clock = 0.0f;
	static vec2 s_Mouse(0.0f, 0.0f);
	static int64_t s_Last = 0;

	const float Scale = 1.5f, Frequency = 2.0f, Ripple = 0.22f, Density = 11.0f;
	const float SweepWidth = 1.6f, Trail = 0.5f, Glow = 0.6f, Spread = 0.7f;
	const float MouseRadius = 0.5f, MouseStrength = 0.7f;
	const ColorRGBA Color1(0.34f, 0.16f, 1.0f, 1.0f), Color2(1.0f, 0.62f, 0.99f, 1.0f), Color3(1.0f, 1.0f, 1.0f, 1.0f);

	const int64_t Now = time_get();
	const float Dt = s_Last == 0 ? 1.0f / 60.0f : std::clamp((float)(Now - s_Last) / (float)time_freq(), 0.0f, 0.05f);
	s_Last = Now;
	s_Clock += Dt;
	s_Wave += Dt * 0.5f;
	s_Sweep += Dt * 0.25f;
	s_Intro = std::min(1.0f, s_Intro + Dt / 2.0f);

	const float W = Area.w, H = Area.h;
	const float Aspect = W / H;
	const auto ToUv = [&](vec2 P) { return vec2(((P.x - Area.x) * 2.0f - W) / H, (H - (P.y - Area.y) * 2.0f) / H); };
	const auto FromUv = [&](float Ux, float Uy) { return vec2(Area.x + (Ux * H + W) * 0.5f, Area.y + (H - Uy * H) * 0.5f); };

	// курсор и клики
	const vec2 MousePos = Ui()->MousePos();
	const bool Inside = Area.Inside(MousePos);
	const vec2 Target = ToUv(MousePos);
	s_Mouse += (Target - s_Mouse) * (1.0f - std::exp(-Dt / 0.09f));
	s_Presence += ((Inside ? 1.0f : 0.0f) - s_Presence) * (1.0f - std::exp(-Dt / 0.3f));
	if(Inside && Ui()->MouseButtonClicked(0))
	{
		s_aPings[s_PingIndex].m_Uv = Target;
		s_aPings[s_PingIndex].m_Age = 0.0f;
		s_PingIndex = (s_PingIndex + 1) % 6;
	}
	for(SPing &Ping : s_aPings)
	{
		if(Ping.m_Age < 0.0f)
			continue;
		Ping.m_Age += Dt;
		if(Ping.m_Age > 4.0f)
			Ping.m_Age = -1.0f;
	}

	const float PxToUnit = H / (float)std::max(1, Graphics()->ScreenHeight());

	// тёмная фиолетовая подложка: линии светятся на ней, как в оригинале
	Area.Draw4(ColorRGBA(0.01f, 0.005f, 0.03f, 1.0f), ColorRGBA(0.0f, 0.0f, 0.015f, 1.0f), ColorRGBA(0.03f, 0.01f, 0.08f, 1.0f), ColorRGBA(0.01f, 0.005f, 0.04f, 1.0f), IGraphics::CORNER_NONE, 0.0f);

	const vec2 Mp = s_Mouse / Scale;
	const float Radius = std::max(MouseRadius / Scale, 0.01f);
	const float MouseAxis = Mp.y + ScSignal(Mp.x * Frequency, Mp.y * Frequency, s_Wave) * Ripple;
	const float Tail = 11.0f + (1.8f - 11.0f) * std::clamp(Trail, 0.0f, 1.0f);
	const float IntroFront = (-1.6f + 3.2f * ScSmoother(s_Intro)) / Scale;
	const float IntroLeft = 1.0f - s_Intro;

	const int Samples = 80;
	const int KMin = (int)std::floor((-1.0f / Scale - 0.45f) * Density);
	const int KMax = (int)std::ceil((1.0f / Scale + 0.45f) * Density);

	Graphics()->TextureClear();
	Graphics()->BlendAdditive();
	Graphics()->QuadsBegin();
	for(int K = KMin; K <= KMax; K++)
	{
		const float C0 = K / Density;
		const float Thread = 0.62f + 0.38f * ScHash((float)K, 3.7f);
		// оригинал: u = fract(sweep - coord / sweepWidth); хвост за сканом и яркая «голова»
		const float U = (s_Sweep - C0 / SweepWidth) - std::floor(s_Sweep - C0 / SweepWidth);
		float Lead = ScSmoothstep(0.84f, 1.0f, U);
		Lead *= Lead;
		const float SweepV = std::max(std::exp(-U * Tail), Lead);
		const float Head = std::max(std::exp(-U * 26.0f), Lead * Lead * Lead);
		const float Reveal = 1.0f - ScSmoothstep(IntroFront - 0.05f, IntroFront + 0.3f, C0);
		const float IntroHead = IntroLeft > 0.0001f ? std::exp(-std::abs(C0 - IntroFront) * 14.0f) * IntroLeft : 0.0f;
		const float RevealF = s_Intro >= 0.9999f ? 1.0f : Reveal;

		vec2 Prev(0.0f, 0.0f);
		float PrevLit = 0.0f, PrevHot = 0.0f;
		for(int S = 0; S <= Samples; S++)
		{
			const float Ux = -Aspect + 2.0f * Aspect * S / Samples;
			const float Px = Ux / Scale;
			// линия — это место, где coord == C0; ищем y итерациями
			float Py = C0;
			float Lens = 0.0f, PingLight = 0.0f, PingShift = 0.0f;
			for(int Iter = 0; Iter < 3; Iter++)
			{
				const float Sig = ScSignal(Px * Frequency, Py * Frequency, s_Wave);
				const float Dx = Px - Mp.x, Dy = Py - Mp.y;
				Lens = std::exp(-(Dx * Dx + Dy * Dy) / (Radius * Radius)) * s_Presence;
				const float L = std::clamp(Lens * MouseStrength * 0.55f, 0.0f, 0.85f);
				PingLight = 0.0f;
				PingShift = 0.0f;
				for(const SPing &Ping : s_aPings)
				{
					if(Ping.m_Age < 0.0f)
						continue;
					const float D = length(vec2(Ux, Py * Scale) - Ping.m_Uv);
					const float R = Ping.m_Age * 1.1f;
					const float Wd = 0.12f + Ping.m_Age * 0.1f;
					const float Band = std::exp(-((D - R) * (D - R)) / (Wd * Wd));
					const float Fade = std::exp(-Ping.m_Age * 0.9f) * ScSmoothstep(0.0f, 0.12f, Ping.m_Age);
					PingShift += Band * Fade * 0.018f / Scale;
					PingLight += Band * Fade;
				}
				const float Coord = (C0 - MouseAxis * L - PingShift * (1.0f - L)) / (1.0f - L);
				Py = Coord - Sig * Ripple;
			}
			const vec2 P = FromUv(Ux, Py * Scale);
			const float Lit = std::clamp(SweepV * 0.86f + Lens * MouseStrength * 0.7f + PingLight * 0.9f + IntroHead, 0.0f, 1.6f);
			const float Hot = std::clamp(Head + IntroHead + PingLight * 0.35f, 0.0f, 1.0f);
			if(S > 0)
			{
				const float ALit = (Lit + PrevLit) * 0.5f, AHot = (Hot + PrevHot) * 0.5f;
				const float Base = 0.11f * RevealF;
				const float Level = (Base + ALit * (1.0f - Base)) * Thread;
				const float Mid = (Ux - Aspect / Samples) / Aspect;
				const float Vx = ScSmoother((1.0f - std::abs(Mid)) / 0.6f);
				const float Vy = ScSmoother((1.0f - std::abs((Py + 0.0f) * Scale)) / 0.6f);
				const float Vignette = 1.0f + (Vx * Vy - 1.0f) * 0.3f;
				const float Alpha = std::clamp(Level * Vignette, 0.0f, 1.0f);
				if(Alpha > 0.004f)
				{
					const float T = ScSmoothstep(0.05f, 0.75f, ALit);
					ColorRGBA Tone(Color1.r + (Color2.r - Color1.r) * T, Color1.g + (Color2.g - Color1.g) * T, Color1.b + (Color2.b - Color1.b) * T, 1.0f);
					Tone.r += (Color3.r - Tone.r) * AHot;
					Tone.g += (Color3.g - Tone.g) * AHot;
					Tone.b += (Color3.b - Tone.b) * AHot;
					const float WidthPx = 1.2f * (1.0f + ALit * 1.4f + AHot * 0.9f);
					const float Half = std::max(WidthPx, 1.0f) * 0.5f * PxToUnit;
					// цветная кайма по краям яркой линии (colorSpread)
					if(ALit > 0.2f)
					{
						const float Fringe = Half * (1.0f + Spread * 0.9f * std::min(ALit, 1.0f));
						Graphics()->SetColor(Color2.r, 0.35f, Color1.b, Alpha * 0.22f);
						const IGraphics::CFreeformItem Fr(vec2(Prev.x, Prev.y - Fringe), vec2(P.x, P.y - Fringe), vec2(Prev.x, Prev.y + Fringe), vec2(P.x, P.y + Fringe));
						Graphics()->QuadsDrawFreeform(&Fr, 1);
					}
					Graphics()->SetColor(Tone.r, Tone.g, Tone.b, Alpha);
					const IGraphics::CFreeformItem Item(vec2(Prev.x, Prev.y - Half), vec2(P.x, P.y - Half), vec2(Prev.x, Prev.y + Half), vec2(P.x, P.y + Half));
					Graphics()->QuadsDrawFreeform(&Item, 1);
					// мягкое свечение вокруг подсвеченных линий
					if(ALit > 0.12f)
					{
						const float GlowHalf = Half * (3.0f + Glow * 7.0f);
						Graphics()->SetColor(Tone.r, Tone.g, Tone.b, Alpha * Glow * ALit * 0.16f);
						const IGraphics::CFreeformItem Gl(vec2(Prev.x, Prev.y - GlowHalf), vec2(P.x, P.y - GlowHalf), vec2(Prev.x, Prev.y + GlowHalf), vec2(P.x, P.y + GlowHalf));
						Graphics()->QuadsDrawFreeform(&Gl, 1);
					}
				}
			}
			Prev = P;
			PrevLit = Lit;
			PrevHot = Hot;
		}
	}
	Graphics()->QuadsEnd();
	Graphics()->BlendNormal();

	// скан-линии как у старого монитора (scanlineIntensity 0.5)
	Graphics()->TextureClear();
	Graphics()->QuadsBegin();
	Graphics()->SetColor(0.0f, 0.0f, 0.0f, 0.14f);
	const float Step = 3.0f * PxToUnit;
	for(float Y = Area.y; Y < Area.y + Area.h; Y += Step)
	{
		const IGraphics::CQuadItem Line(Area.x, Y, Area.w, 1.3f * PxToUnit);
		Graphics()->QuadsDrawTL(&Line, 1);
	}
	Graphics()->QuadsEnd();
}

// ---------------------------------------------------------------------------------------------
// Название «Galaxy Client». Буквы нарисованы собственными векторными штрихами (а не шрифтом), поэтому
// чёткие при любом размере. Играет ОДИН раз за запуск: штрихи букв по очереди «прорисовываются»
// светло-фиолетовым контуром, затем толстеют и заполняются тёмным фиолетовым, который переливается
// чёрным; вокруг мягко пульсирует свечение.
// ---------------------------------------------------------------------------------------------
namespace {

struct SGlyph
{
	float m_Width;
	std::vector<std::vector<vec2>> m_vStrokes; // точки в долях: x 0..m_Width, y 0..1 (вниз)
};

std::vector<vec2> GlyphArc(float Cx, float Cy, float Rx, float Ry, float FromDeg, float ToDeg)
{
	std::vector<vec2> vPoints;
	const int Steps = 18;
	for(int i = 0; i <= Steps; i++)
	{
		const float A = (FromDeg + (ToDeg - FromDeg) * i / Steps) * pi / 180.0f;
		vPoints.emplace_back(Cx + Rx * std::cos(A), Cy + Ry * std::sin(A));
	}
	return vPoints;
}

SGlyph MakeGlyph(char Ch)
{
	SGlyph G;
	G.m_Width = 0.7f;
	switch(Ch)
	{
	case 'G':
	{
		std::vector<vec2> vArc = GlyphArc(0.37f, 0.5f, 0.33f, 0.5f, -40.0f, -330.0f);
		vArc.emplace_back(0.70f, 0.52f);
		vArc.emplace_back(0.42f, 0.52f);
		G.m_vStrokes.push_back(vArc);
		break;
	}
	case 'A':
		G.m_vStrokes.push_back({vec2(0.0f, 1.0f), vec2(0.35f, 0.0f), vec2(0.7f, 1.0f)});
		G.m_vStrokes.push_back({vec2(0.14f, 0.68f), vec2(0.56f, 0.68f)});
		break;
	case 'L':
		G.m_vStrokes.push_back({vec2(0.04f, 0.0f), vec2(0.04f, 1.0f), vec2(0.64f, 1.0f)});
		break;
	case 'X':
		G.m_vStrokes.push_back({vec2(0.0f, 0.0f), vec2(0.7f, 1.0f)});
		G.m_vStrokes.push_back({vec2(0.7f, 0.0f), vec2(0.0f, 1.0f)});
		break;
	case 'Y':
		G.m_vStrokes.push_back({vec2(0.0f, 0.0f), vec2(0.35f, 0.52f), vec2(0.7f, 0.0f)});
		G.m_vStrokes.push_back({vec2(0.35f, 0.52f), vec2(0.35f, 1.0f)});
		break;
	case 'C':
		G.m_vStrokes.push_back(GlyphArc(0.40f, 0.5f, 0.33f, 0.5f, -45.0f, -315.0f));
		break;
	case 'I':
		G.m_Width = 0.0f;
		G.m_vStrokes.push_back({vec2(0.0f, 0.0f), vec2(0.0f, 1.0f)});
		break;
	case 'E':
		G.m_vStrokes.push_back({vec2(0.64f, 0.0f), vec2(0.04f, 0.0f), vec2(0.04f, 1.0f), vec2(0.64f, 1.0f)});
		G.m_vStrokes.push_back({vec2(0.04f, 0.5f), vec2(0.5f, 0.5f)});
		break;
	case 'N':
		G.m_vStrokes.push_back({vec2(0.04f, 1.0f), vec2(0.04f, 0.0f), vec2(0.66f, 1.0f), vec2(0.66f, 0.0f)});
		break;
	case 'T':
		G.m_vStrokes.push_back({vec2(0.0f, 0.0f), vec2(0.7f, 0.0f)});
		G.m_vStrokes.push_back({vec2(0.35f, 0.0f), vec2(0.35f, 1.0f)});
		break;
	default: // пробел
		G.m_Width = 0.35f;
		break;
	}
	return G;
}

float PolyLength(const std::vector<vec2> &vPoints)
{
	float L = 0.0f;
	for(size_t i = 1; i < vPoints.size(); i++)
		L += length(vPoints[i] - vPoints[i - 1]);
	return L;
}

// рисует ломаную от начала на долю Frac длины; круглые стыки и концы. Вызывать внутри QuadsBegin.
void DrawPoly(IGraphics *pG, const std::vector<vec2> &vPoints, float Frac, float Width)
{
	if(vPoints.size() < 2 || Frac <= 0.0f)
		return;
	const float Limit = PolyLength(vPoints) * std::min(Frac, 1.0f);
	const float Half = Width * 0.5f;
	float Acc = 0.0f;
	pG->DrawCircle(vPoints[0].x, vPoints[0].y, Half, 12);
	for(size_t i = 1; i < vPoints.size(); i++)
	{
		const vec2 A = vPoints[i - 1], B = vPoints[i];
		const float SegLen = length(B - A);
		if(SegLen < 0.0001f)
			continue;
		if(Acc >= Limit)
			break;
		const float T = std::min(1.0f, (Limit - Acc) / SegLen);
		const vec2 End = A + (B - A) * T;
		const vec2 N = vec2(-(B.y - A.y), B.x - A.x) / SegLen * Half;
		const IGraphics::CFreeformItem Item(A + N, End + N, A - N, End - N);
		pG->QuadsDrawFreeform(&Item, 1);
		pG->DrawCircle(End.x, End.y, Half, 12);
		Acc += SegLen;
	}
}

} // namespace

void CMenus::RenderGalaxyTitle(const CUIRect &Area)
{
	static int64_t s_Start = 0;
	const int64_t Now = time_get();
	if(s_Start == 0)
		s_Start = Now;
	const float T = (float)(Now - s_Start) / (float)time_freq();
	const float Clock = (float)(Now % (time_freq() * 3600)) / (float)time_freq();

	const char *pText = "GALAXY CLIENT";
	const int Len = (int)str_length(pText);
	const float Spacing = 0.3f;

	// раскладка в долях
	std::vector<SGlyph> vGlyphs;
	std::vector<float> vX;
	float TotalW = 0.0f;
	for(int i = 0; i < Len; i++)
	{
		vGlyphs.push_back(MakeGlyph(pText[i]));
		vX.push_back(TotalW);
		TotalW += vGlyphs.back().m_Width + Spacing;
	}
	TotalW -= Spacing;
	const float Unit = std::min(Area.w / TotalW, Area.h * 0.62f);
	const float X0 = Area.x + (Area.w - TotalW * Unit) / 2.0f;
	const float Y0 = Area.y + (Area.h - Unit) / 2.0f;

	const auto EaseOut2 = [](float t) {
		t = std::clamp(t, 0.0f, 1.0f);
		return 1.0f - (1.0f - t) * (1.0f - t);
	};

	const float DrawDuration = 0.9f, Stagger = 0.11f;
	const float FillStart = DrawDuration + Len * Stagger + 0.15f;
	const float Thin = Unit * 0.055f;
	const float Thick = Unit * 0.20f;
	const float Outline = Unit * 0.05f;
	const ColorRGBA Stroke(0.655f, 0.545f, 0.98f, 1.0f); // #A78BFA

	const float Grow = EaseOut2((T - FillStart) / 0.7f); // штрих утолщается до итоговой толщины
	const float Pulse = 0.5f + 0.5f * std::sin(Clock * 1.6f);

	// точки каждой буквы в экранных координатах
	const auto Screen = [&](int Index, const std::vector<vec2> &vStroke) {
		std::vector<vec2> vOut;
		vOut.reserve(vStroke.size());
		for(const vec2 &P : vStroke)
			vOut.emplace_back(X0 + (vX[Index] + P.x) * Unit, Y0 + P.y * Unit);
		return vOut;
	};

	Graphics()->TextureClear();

	// свечение (аддитивно): широкие бледные линии под буквами
	Graphics()->BlendAdditive();
	Graphics()->QuadsBegin();
	for(int i = 0; i < Len; i++)
	{
		const float P = EaseOut2((T - i * Stagger) / DrawDuration);
		if(P <= 0.0f)
			continue;
		const float GlowA = (0.05f + 0.05f * Pulse * Grow) * std::min(1.0f, P + Grow);
		for(const auto &vStroke : vGlyphs[i].m_vStrokes)
		{
			const std::vector<vec2> vPts = Screen(i, vStroke);
			Graphics()->SetColor(Stroke.r, Stroke.g, Stroke.b, GlowA);
			DrawPoly(Graphics(), vPts, P, Thin + (Thick - Thin) * Grow + Unit * 0.28f);
			Graphics()->SetColor(Stroke.r, Stroke.g, Stroke.b, GlowA * 1.4f);
			DrawPoly(Graphics(), vPts, P, Thin + (Thick - Thin) * Grow + Unit * 0.13f);
		}
	}
	Graphics()->QuadsEnd();
	Graphics()->BlendNormal();

	// контур (светло-фиолетовая линия) и заливка внутри (тёмный фиолетовый, переливающийся чёрным)
	Graphics()->QuadsBegin();
	for(int i = 0; i < Len; i++)
	{
		const float P = EaseOut2((T - i * Stagger) / DrawDuration);
		if(P <= 0.0f)
			continue;
		const float Width = Thin + (Thick - Thin) * Grow;
		for(const auto &vStroke : vGlyphs[i].m_vStrokes)
		{
			const std::vector<vec2> vPts = Screen(i, vStroke);
			Graphics()->SetColor(Stroke.r, Stroke.g, Stroke.b, 1.0f);
			DrawPoly(Graphics(), vPts, P, Width);
		}
	}
	Graphics()->QuadsEnd();

	if(Grow > 0.01f)
	{
		Graphics()->QuadsBegin();
		for(int i = 0; i < Len; i++)
		{
			const float Shimmer = std::clamp(0.5f + 0.5f * std::sin(Clock * 1.3f - i * 0.55f) * std::sin(Clock * 0.6f + i * 0.2f + 1.0f), 0.0f, 1.0f);
			const float Fade = EaseOut2((T - FillStart - i * 0.04f) / 0.5f);
			if(Fade <= 0.0f)
				continue;
			// 0 -> почти чёрный, 1 -> тёмный насыщенный фиолетовый
			Graphics()->SetColor(0.04f + 0.28f * Shimmer, 0.01f + 0.08f * Shimmer, 0.08f + 0.46f * Shimmer, Fade);
			for(const auto &vStroke : vGlyphs[i].m_vStrokes)
				DrawPoly(Graphics(), Screen(i, vStroke), 1.0f, std::max(0.0f, (Thin + (Thick - Thin) * Grow) - 2.0f * Outline * Grow));
		}
		Graphics()->QuadsEnd();
	}
}

// ---------------------------------------------------------------------------------------------
// Ползунок громкости (перенос React Bits «WakeSlider»). Дорожка из столбиков; пружинная «голова»
// догоняет значение, а скорость её движения поднимает по столбикам волну: чем быстрее тянешь,
// тем волна выше, позади шире, чем впереди. Добавлено: градиент заполнения, свечение гребня,
// подсветка дорожки при наведении, плашка со значением над ползунком при перетаскивании.
// ---------------------------------------------------------------------------------------------
void CMenus::DoWakeSlider(int *pValue, const CUIRect &Rect, const char *pLabel)
{
	struct SWake
	{
		float m_Head = -1.0f; // позиция головы, % дорожки
		float m_HeadVel = 0.0f;
		float m_Speed = 0.0f; // сглаженная скорость, %/с
		float m_SpeedVel = 0.0f;
		float m_Hover = 0.0f;
		float m_Drag = 0.0f;
		float m_Mute = 0.0f; // 0..1, звук выключен полностью
		float m_MuteTime = 0.0f;
	};
	static std::unordered_map<const void *, SWake> s_Wakes;
	SWake &Wake = s_Wakes[pValue];

	const int Min = 0, Max = 100;
	const int Bars = 32;
	const float Gap = 2.0f;
	const float Rest = 0.2f;
	const float Sensitivity = 1.0f, Reach = 6.0f, Skew = 0.6f, Glide = 0.3f, Smoothing = 100.0f;
	const float FullSpeed = 320.0f;

	CUIRect Row = Rect, Label, Track, ValueRect;
	Row.VSplitLeft(Row.w * 0.36f, &Label, &Row);
	Row.VSplitRight(40.0f, &Track, &ValueRect);
	Track.VMargin(6.0f, &Track);
	Ui()->DoLabel(&Label, pLabel, 11.0f, TEXTALIGN_ML);

	// ввод: клик и перетаскивание по дорожке
	const void *pId = pValue;
	CUIRect HitRect = Track;
	HitRect.VMargin(-4.0f, &HitRect);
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
	if(Ui()->MouseHovered(&HitRect))
		Ui()->SetHotItem(pId);
	if(Dragging)
	{
		const float Ratio = std::clamp((Ui()->MouseX() - Track.x) / Track.w, 0.0f, 1.0f);
		*pValue = CUi::ms_LogarithmicScrollbarScale.ToAbsolute(Ratio, Min, Max);
	}
	const bool Active = Ui()->CheckActiveItem(pId);
	const bool Hot = Ui()->HotItem() == pId;

	const float Target = CUi::ms_LogarithmicScrollbarScale.ToRelative(*pValue, Min, Max) * 100.0f;
	if(Wake.m_Head < 0.0f)
		Wake.m_Head = Target;

	// пружины: голова за значением, скорость за скоростью головы
	const float Dt = std::min(Client()->RenderFrameTime(), 0.05f);
	const float W0 = 9.23f / Glide;
	Wake.m_HeadVel += (W0 * W0 * (Target - Wake.m_Head) - 2.0f * W0 * Wake.m_HeadVel) * Dt;
	Wake.m_Head += Wake.m_HeadVel * Dt;
	const float Wv = 2000.0f / Smoothing;
	Wake.m_SpeedVel += (Wv * Wv * (Wake.m_HeadVel - Wake.m_Speed) - 2.5f * Wv * Wake.m_SpeedVel) * Dt;
	Wake.m_Speed += Wake.m_SpeedVel * Dt;
	Wake.m_Hover += ((Hot || Active ? 1.0f : 0.0f) - Wake.m_Hover) * std::min(1.0f, Dt * 12.0f);
	Wake.m_Mute += ((*pValue == 0 ? 1.0f : 0.0f) - Wake.m_Mute) * std::min(1.0f, Dt * 9.0f);
	Wake.m_MuteTime = *pValue == 0 ? Wake.m_MuteTime + Dt : 0.0f;
	Wake.m_Drag += ((Active ? 1.0f : 0.0f) - Wake.m_Drag) * std::min(1.0f, Dt * 14.0f);

	const float H = std::clamp(Wake.m_Head, 0.0f, 100.0f) / 100.0f * (Bars - 1);
	const float Amp0 = std::clamp(std::abs(Wake.m_Speed) * Sensitivity / FullSpeed, 0.0f, 1.0f);
	const float Amp = Amp0 * Amp0 * (3.0f - 2.0f * Amp0);
	const float Dir = Wake.m_Speed < 0.0f ? -1.0f : 1.0f;
	const float R = 1.5f + (Reach - 1.5f) * Amp;
	const float Behind = R * (1.0f + Skew), Ahead = R * (1.0f - 0.5f * Skew);
	const int Lit = (int)std::round(H);

	// подложка дорожки, чуть светлее при наведении
	CUIRect Plate = Track;
	Plate.Margin(-4.0f, &Plate);
	Plate.Draw(ColorRGBA(0.20f, 0.08f, 0.40f, 0.10f + 0.16f * Wake.m_Hover), IGraphics::CORNER_NONE, 0.0f);

	const float BarW = (Track.w - Gap * (Bars - 1)) / Bars;
	struct SBar
	{
		CUIRect m_Rect;
		float m_Lift;
		bool m_On;
		ColorRGBA m_Color;
	};
	std::vector<SBar> vBars;
	vBars.reserve(Bars);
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
		const float BarH = Track.h * (Rest + Lift * (1.0f - Rest)) * (1.0f - 0.35f * Wake.m_Mute);
		SBar Bar;
		Bar.m_Rect = CUIRect(Track.x + i * (BarW + Gap), Track.y + (Track.h - BarH) / 2.0f, BarW, BarH);
		Bar.m_Lift = Lift;
		Bar.m_On = i <= Lit;
		if(Bar.m_On)
		{
			// градиент вдоль дорожки: глубокий фиолетовый -> светлая сирень, гребень волны розовеет и светлеет
			const float G = (float)i / (Bars - 1);
			Bar.m_Color = ColorRGBA(0.50f + 0.36f * G, 0.28f + 0.46f * G, 0.95f + 0.05f * G, 0.92f + 0.08f * Wake.m_Hover);
			Bar.m_Color.r += (1.0f - Bar.m_Color.r) * Lift * 0.7f;
			Bar.m_Color.g += (0.85f - Bar.m_Color.g) * Lift * 0.6f;
			Bar.m_Color.b += (1.0f - Bar.m_Color.b) * Lift * 0.4f;
			if(i == Lit)
			{
				Bar.m_Color.r += (1.0f - Bar.m_Color.r) * 0.5f * Wake.m_Hover;
				Bar.m_Color.g += (1.0f - Bar.m_Color.g) * 0.5f * Wake.m_Hover;
				Bar.m_Color.b += (1.0f - Bar.m_Color.b) * 0.5f * Wake.m_Hover;
			}
		}
		else
			Bar.m_Color = ColorRGBA(0.24f + 0.32f * Wake.m_Mute, 0.13f - 0.02f * Wake.m_Mute, 0.42f - 0.24f * Wake.m_Mute, 0.55f + 0.2f * Wake.m_Hover);
		vBars.push_back(Bar);
	}
	for(const SBar &Bar : vBars)
		Bar.m_Rect.Draw(Bar.m_Color, IGraphics::CORNER_NONE, 0.0f);

	// свечение гребня волны (аддитивно)
	if(Amp > 0.02f || Wake.m_Drag > 0.02f)
	{
		Graphics()->TextureClear();
		Graphics()->BlendAdditive();
		Graphics()->QuadsBegin();
		for(const SBar &Bar : vBars)
		{
			const float GlowA = (Bar.m_On ? Bar.m_Lift * 0.30f : Bar.m_Lift * 0.10f) + (Bar.m_On && &Bar == &vBars[Lit] ? 0.25f * Wake.m_Drag : 0.0f);
			if(GlowA < 0.01f)
				continue;
			Graphics()->SetColor(0.75f, 0.45f, 1.0f, GlowA);
			const IGraphics::CQuadItem Item(Bar.m_Rect.x - 2.0f, Bar.m_Rect.y - 3.0f, Bar.m_Rect.w + 4.0f, Bar.m_Rect.h + 6.0f);
			Graphics()->QuadsDrawTL(&Item, 1);
		}
		Graphics()->QuadsEnd();
		Graphics()->BlendNormal();
	}

	// плашка со значением над ползунком, пока его тянешь
	if(Wake.m_Drag > 0.02f)
	{
		const float HeadX = Track.x + Wake.m_Head / 100.0f * Track.w;
		CUIRect Bubble(HeadX - 17.0f, Track.y - 17.0f - 3.0f * (1.0f - Wake.m_Drag), 34.0f, 15.0f);
		Bubble.x = std::clamp(Bubble.x, Track.x - 6.0f, Track.x + Track.w - 28.0f);
		Bubble.Draw(ColorRGBA(0.40f, 0.18f, 0.80f, 0.95f * Wake.m_Drag), IGraphics::CORNER_NONE, 0.0f);
		char aBubble[16];
		str_format(aBubble, sizeof(aBubble), "%d%%", *pValue);
		TextRender()->TextColor(1.0f, 1.0f, 1.0f, Wake.m_Drag);
		Ui()->DoLabel(&Bubble, aBubble, 10.0f, TEXTALIGN_MC);
		TextRender()->TextColor(TextRender()->DefaultTextColor());
	}

	// звук выключен полностью: красная линия «зачёркивает» дорожку, поверх появляется надпись
	if(Wake.m_Mute > 0.02f)
	{
		const float Draw = std::clamp(Wake.m_MuteTime / 0.45f, 0.0f, 1.0f);
		const float Eased = 1.0f - (1.0f - Draw) * (1.0f - Draw);
		const float Pulse = 0.5f + 0.5f * std::sin(Wake.m_MuteTime * 3.2f);
		const vec2 A(Track.x - 2.0f, Track.y + Track.h + 1.0f), B(Track.x + (Track.w + 4.0f) * Eased, Track.y + Track.h + 1.0f - (Track.h + 2.0f) * Eased);
		const vec2 D = B - A;
		const float L = length(D);
		if(L > 1.0f)
		{
			const vec2 N = vec2(-D.y, D.x) / L;
			Graphics()->TextureClear();
			Graphics()->BlendAdditive();
			Graphics()->QuadsBegin();
			for(int Layer = 0; Layer < 2; Layer++)
			{
				const float Half = Layer == 0 ? 4.5f : 1.4f;
				Graphics()->SetColor(1.0f, Layer == 0 ? 0.15f : 0.35f, 0.25f, (Layer == 0 ? 0.16f : 0.9f) * Wake.m_Mute * (0.8f + 0.2f * Pulse));
				const IGraphics::CFreeformItem Item(A + N * Half, B + N * Half, A - N * Half, B - N * Half);
				Graphics()->QuadsDrawFreeform(&Item, 1);
			}
			Graphics()->QuadsEnd();
			Graphics()->BlendNormal();
		}
		CUIRect Tag(Track.x + Track.w * 0.5f - 52.0f, Track.y + Track.h * 0.5f - 7.0f, 104.0f, 14.0f);
		Tag.Draw(ColorRGBA(0.12f, 0.02f, 0.05f, 0.85f * Wake.m_Mute * Eased), IGraphics::CORNER_NONE, 0.0f);
		TextRender()->TextColor(1.0f, 0.45f + 0.15f * Pulse, 0.5f, Wake.m_Mute * Eased);
		Ui()->DoLabel(&Tag, "ЗВУК ВЫКЛЮЧЕН", 9.5f, TEXTALIGN_MC);
		TextRender()->TextColor(TextRender()->DefaultTextColor());
	}

	char aValue[16];
	if(*pValue == 0)
		str_copy(aValue, "Выкл");
	else
		str_format(aValue, sizeof(aValue), "%d%%", *pValue);
	TextRender()->TextColor(0.85f + 0.15f * Wake.m_Hover + 0.15f * Wake.m_Mute, (0.78f + 0.2f * Wake.m_Hover) * (1.0f - 0.55f * Wake.m_Mute), (1.0f - 0.5f * Wake.m_Mute), 0.9f);
	Ui()->DoLabel(&ValueRect, aValue, 11.0f, TEXTALIGN_MR);
	TextRender()->TextColor(TextRender()->DefaultTextColor());
}
