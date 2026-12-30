#ifndef GAME_CLIENT_COMPONENTS_FX_SHAPES_H
#define GAME_CLIENT_COMPONENTS_FX_SHAPES_H

#include <base/color.h>
#include <base/math.h>
#include <base/vmath.h>

#include <algorithm>
#include <cmath>

// The looks of the effects behind and around the tee, of the winter effects, of the laser effects and of
// the capes. Everything is drawn through a painter, which has to provide:
//   void Additive(bool Enable);
//   void Glow(vec2 Center, float Size, ColorRGBA Color);
//   void Star(vec2 Center, float Size, float Angle, ColorRGBA Color);
//   void Disc(vec2 Center, float Radius, ColorRGBA Color);
//   void Quad(vec2 TopLeft, vec2 TopRight, vec2 BottomLeft, vec2 BottomRight, ColorRGBA C0, ColorRGBA C1, ColorRGBA C2, ColorRGBA C3);
// Positions are world units, a tee is 64 units big. Nothing here allocates memory.
namespace FxShapes
{
	inline float Hash(int I, int Salt)
	{
		unsigned H = (unsigned)I * 73856093u ^ (unsigned)Salt * 19349663u;
		H ^= H >> 13;
		H *= 0x5bd1e995u;
		H ^= H >> 15;
		return (H & 0xffffu) / 65535.0f;
	}

	inline float Frac(float V) { return V - std::floor(V); }

	inline ColorRGBA Alpha(ColorRGBA C, float A) { return ColorRGBA(C.r, C.g, C.b, C.a * A); }
	inline ColorRGBA Solid(ColorRGBA C, float A) { return ColorRGBA(C.r, C.g, C.b, A); }

	inline ColorRGBA MixColor(ColorRGBA A, ColorRGBA B, float T)
	{
		return ColorRGBA(A.r + (B.r - A.r) * T, A.g + (B.g - A.g) * T, A.b + (B.b - A.b) * T, A.a + (B.a - A.a) * T);
	}

	inline ColorRGBA Rgb(int R, int G, int B, float A = 1.0f) { return ColorRGBA(R / 255.0f, G / 255.0f, B / 255.0f, A); }

	inline vec2 Dir(float Angle) { return vec2(std::cos(Angle), std::sin(Angle)); }

	template<typename TPainter>
	void Line(TPainter &P, vec2 A, vec2 B, float WidthA, float WidthB, ColorRGBA ColorA, ColorRGBA ColorB)
	{
		const vec2 D = B - A;
		const float Len = length(D);
		if(Len < 0.001f)
			return;
		const vec2 N = vec2(-D.y, D.x) / Len * 0.5f;
		P.Quad(A - N * WidthA, A + N * WidthA, B - N * WidthB, B + N * WidthB, ColorA, ColorA, ColorB, ColorB);
	}

	template<typename TPainter>
	void Flake(TPainter &P, vec2 C, float R, float Angle, ColorRGBA Color)
	{
		const float Width = std::max(0.7f, R * 0.17f);
		for(int i = 0; i < 6; i++)
		{
			const float A = Angle + i * pi / 3.0f;
			const vec2 Tip = C + Dir(A) * R;
			Line(P, C, Tip, Width, Width * 0.6f, Color, Color);
			const vec2 Fork = C + Dir(A) * R * 0.55f;
			Line(P, Fork, Fork + Dir(A + 0.75f) * R * 0.36f, Width * 0.8f, Width * 0.4f, Color, Color);
			Line(P, Fork, Fork + Dir(A - 0.75f) * R * 0.36f, Width * 0.8f, Width * 0.4f, Color, Color);
		}
	}

	// ---------------------------------------------------------------- effects behind the tee

	// wings of light, they beat faster while jumping or falling
	template<typename TPainter>
	void Wings(TPainter &P, vec2 C, float Time, float Phase, ColorRGBA Col, float Size)
	{
		const float Beat = std::sin(Phase);
		const ColorRGBA Light = MixColor(Col, ColorRGBA(1, 1, 1, 1), 0.65f);
		for(int Side = -1; Side <= 1; Side += 2)
		{
			const vec2 Root = C + vec2(Side * 9.0f, -4.0f) * Size;
			P.Additive(true);
			P.Glow(Root + vec2(Side * 34.0f, -12.0f - Beat * 8.0f) * Size, 84.0f * Size, Solid(Col, 0.32f));
			P.Additive(false);
			// long feathers first, the shorter and brighter ones lie on top
			for(int Layer = 0; Layer < 2; Layer++)
			{
				for(int i = 0; i < 6; i++)
				{
					const float Spread = -0.95f + i * 0.29f - Beat * (0.28f - i * 0.025f);
					const vec2 D(std::cos(Spread) * Side, std::sin(Spread));
					const vec2 N(-D.y * Side, D.x * Side);
					const float Len = (66.0f - i * 6.5f) * Size * (Layer ? 0.62f : 1.0f);
					const float Wide = (13.0f - i) * Size * (Layer ? 0.8f : 1.0f);
					const vec2 Middle = Root + D * Len * 0.55f;
					const vec2 Tip = Root + D * Len + vec2(0.0f, 5.0f * Size);
					const ColorRGBA Base = Solid(Layer ? Light : Col, 0.92f);
					const ColorRGBA End = Solid(Layer ? Col : MixColor(Col, Light, 0.35f), Layer ? 0.75f : 0.45f);
					P.Quad(Root, Root, Middle - N * Wide * 0.5f, Middle + N * Wide * 0.5f, Base, Base, Base, Base);
					P.Quad(Middle - N * Wide * 0.5f, Middle + N * Wide * 0.5f, Tip, Tip, Base, Base, End, End);
				}
			}
			P.Additive(true);
			for(int i = 0; i < 3; i++)
			{
				const float Spread = -0.95f + i * 0.29f - Beat * (0.28f - i * 0.025f);
				const vec2 Tip = Root + vec2(std::cos(Spread) * Side, std::sin(Spread)) * (66.0f - i * 6.5f) * Size + vec2(0.0f, 5.0f * Size);
				P.Star(Tip, (10.0f + 4.0f * std::sin(Time * 5.0f + i * 2.0f + Side)) * Size, Time + i, Solid(Light, 0.9f));
			}
			P.Additive(false);
		}
	}

	// a ribbon of light along the last positions, pPoints[0] is the newest one
	template<typename TPainter>
	void Comet(TPainter &P, const vec2 *pPoints, int Num, float Time, ColorRGBA Col, ColorRGBA Col2, float Size)
	{
		if(Num < 2)
			return;
		P.Additive(true);
		for(int Pass = 0; Pass < 3; Pass++)
		{
			const float Width = (Pass == 0 ? 52.0f : Pass == 1 ? 26.0f :
									     9.0f) *
					    Size;
			const float Strength = Pass == 0 ? 0.16f : Pass == 1 ? 0.5f :
									       0.85f;
			vec2 PrevLeft, PrevRight;
			ColorRGBA PrevColor;
			for(int i = 0; i < Num; i++)
			{
				const float T = (float)i / (Num - 1);
				const vec2 D = pPoints[std::max(i - 1, 0)] - pPoints[std::min(i + 1, Num - 1)];
				const float Len = length(D);
				const vec2 N = Len > 0.001f ? vec2(-D.y, D.x) / Len : vec2(0.0f, 1.0f);
				const vec2 Half = N * Width * 0.5f * (1.0f - T);
				const vec2 Left = pPoints[i] - Half, Right = pPoints[i] + Half;
				const ColorRGBA Color = Solid(Pass == 2 ? MixColor(Col, ColorRGBA(1, 1, 1, 1), 0.75f) : MixColor(Col, Col2, T), Strength * (1.0f - T));
				if(i > 0)
					P.Quad(PrevLeft, PrevRight, Left, Right, PrevColor, PrevColor, Color, Color);
				PrevLeft = Left;
				PrevRight = Right;
				PrevColor = Color;
			}
		}
		for(int i = 3; i < Num; i += 3)
		{
			const float T = (float)i / Num;
			const vec2 Jitter = vec2(Hash(i, 1) - 0.5f, Hash(i, 2) - 0.5f) * 26.0f * Size;
			if(distance(pPoints[i], pPoints[0]) > 14.0f)
				P.Star(pPoints[i] + Jitter, (16.0f * (1.0f - T) + 3.0f) * Size, Time * 2.0f + i, Solid(Col2, 0.85f * (1.0f - T)));
		}
		P.Additive(false);
	}

	// a slowly turning circle of light with three arcs like a portal
	template<typename TPainter>
	void Portal(TPainter &P, vec2 C, float Time, ColorRGBA Col, ColorRGBA Col2, float Size)
	{
		P.Additive(true);
		P.Glow(C, (150.0f + std::sin(Time * 2.0f) * 8.0f) * Size, Solid(Col, 0.3f));
		for(int Arc = 0; Arc < 3; Arc++)
		{
			const float Radius = (34.0f + Arc * 9.0f) * Size;
			const float Speed = (Arc == 1 ? -1.6f : 1.1f + Arc * 0.35f);
			const float Head = Time * Speed + Arc * 2.1f;
			const float Sweep = 3.6f * (Speed > 0.0f ? 1.0f : -1.0f);
			const ColorRGBA Color = Arc == 1 ? Col2 : Col;
			constexpr int SEGMENTS = 26;
			for(int i = 0; i < SEGMENTS; i++)
			{
				const float T0 = (float)i / SEGMENTS, T1 = (float)(i + 1) / SEGMENTS;
				const vec2 A = C + Dir(Head - Sweep * T0) * Radius;
				const vec2 B = C + Dir(Head - Sweep * T1) * Radius;
				Line(P, A, B, 9.0f * Size * (1.0f - T0), 9.0f * Size * (1.0f - T1), Solid(Color, 0.22f * (1.0f - T0)), Solid(Color, 0.22f * (1.0f - T1)));
				Line(P, A, B, 2.8f * Size * (1.0f - T0), 2.8f * Size * (1.0f - T1), Solid(Color, 0.95f * (1.0f - T0)), Solid(Color, 0.95f * (1.0f - T1)));
			}
			P.Star(C + Dir(Head) * Radius, 17.0f * Size, Time * 3.0f, Solid(MixColor(Color, ColorRGBA(1, 1, 1, 1), 0.6f), 0.95f));
		}
		P.Additive(false);
	}

	// two ribbons which orbit around the tee; the half which is behind it and the one in front are drawn separately
	template<typename TPainter>
	void Ribbons(TPainter &P, vec2 C, float Time, ColorRGBA Col, ColorRGBA Col2, float Size, bool Front)
	{
		P.Additive(true);
		for(int k = 0; k < 2; k++)
		{
			const float Tilt = k == 0 ? 0.42f : -0.42f;
			const float Head = Time * (k == 0 ? 3.1f : -2.6f) + k * pi;
			const float Back = k == 0 ? 0.11f : -0.11f;
			const ColorRGBA Color = k == 0 ? Col : Col2;
			const auto At = [&](float Angle) {
				const vec2 Flat(std::cos(Angle) * 43.0f, std::sin(Angle) * 13.0f);
				return C + vec2(Flat.x * std::cos(Tilt) - Flat.y * std::sin(Tilt), Flat.x * std::sin(Tilt) + Flat.y * std::cos(Tilt)) * Size;
			};
			constexpr int SEGMENTS = 34;
			for(int i = 0; i < SEGMENTS; i++)
			{
				const float A0 = Head - Back * i, A1 = Head - Back * (i + 1);
				if((std::sin((A0 + A1) / 2.0f) > 0.0f) != Front)
					continue;
				const float T0 = 1.0f - (float)i / SEGMENTS, T1 = 1.0f - (float)(i + 1) / SEGMENTS;
				const vec2 A = At(A0), B = At(A1);
				Line(P, A, B, 13.0f * Size * T0, 13.0f * Size * T1, Solid(Color, 0.25f * T0), Solid(Color, 0.25f * T1));
				Line(P, A, B, 4.5f * Size * T0, 4.5f * Size * T1, Solid(Color, 0.95f * T0), Solid(Color, 0.95f * T1));
			}
			if((std::sin(Head) > 0.0f) == Front)
			{
				P.Glow(At(Head), 24.0f * Size, Solid(Color, 0.7f));
				P.Star(At(Head), 14.0f * Size, Time * 4.0f, ColorRGBA(1, 1, 1, 0.95f));
			}
		}
		P.Additive(false);
	}

	// ---------------------------------------------------------------- winter effects

	inline ColorRGBA FestiveColor(int i)
	{
		static const float s_aaColors[4][3] = {{1.0f, 0.22f, 0.25f}, {1.0f, 0.78f, 0.2f}, {0.25f, 0.95f, 0.4f}, {0.3f, 0.6f, 1.0f}};
		const int Index = (unsigned)i % 4;
		return ColorRGBA(s_aaColors[Index][0], s_aaColors[Index][1], s_aaColors[Index][2], 1.0f);
	}

	// snow which falls off the tee where it has just been, pPoints[0] is the newest position
	template<typename TPainter>
	void SnowTrail(TPainter &P, const vec2 *pPoints, const float *pAges, const int *pIds, int Num, float Amount)
	{
		for(int i = 1; i < Num; i++)
		{
			const int Id = pIds[i];
			if(distance(pPoints[i], pPoints[i - 1]) < 1.5f || Hash(Id, 1) > 0.75f * Amount)
				continue;
			const float Age = pAges[i];
			const float Fade = std::clamp(1.0f - Age / 1.1f, 0.0f, 1.0f);
			const vec2 Pos = pPoints[i] + vec2((Hash(Id, 2) - 0.5f) * 36.0f + std::sin(Age * 6.0f + Id) * 4.0f, (Hash(Id, 3) - 0.3f) * 24.0f + Age * 38.0f);
			const float R = 2.5f + 3.5f * Hash(Id, 4);
			P.Additive(true);
			P.Glow(Pos, R * 4.5f, ColorRGBA(0.6f, 0.8f, 1.0f, 0.3f * Fade));
			P.Additive(false);
			Flake(P, Pos, R * (0.6f + 0.4f * Fade), Age * 3.0f + Id, ColorRGBA(1.0f, 1.0f, 1.0f, Fade));
		}
	}

	// one firework which bursts at Center, Age goes from 0 to 1
	template<typename TPainter>
	void Firework(TPainter &P, vec2 Center, float Age, int Seed, float Size, float Alpha)
	{
		if(Age < 0.0f || Age >= 1.0f)
			return;
		const ColorRGBA Color = FestiveColor((int)(Hash(Seed, 3) * 16.0f));
		const float Out = 1.0f - std::exp(-Age * 5.0f);
		const float Fade = std::clamp(1.3f - Age * 1.4f, 0.0f, 1.0f) * Alpha;
		P.Additive(true);
		P.Glow(Center, 130.0f * Size * Out, Solid(Color, 0.4f * Fade * Fade));
		constexpr int RAYS = 20;
		for(int i = 0; i < RAYS; i++)
		{
			const float Angle = i * 2.0f * pi / RAYS + Hash(Seed, 4);
			const float Far = (44.0f + 30.0f * Hash(Seed * 31 + i, 5)) * Size * Out;
			const vec2 Drop(0.0f, 40.0f * Age * Age * Size);
			const vec2 Head = Center + Dir(Angle) * Far + Drop;
			const vec2 Tail = Center + Dir(Angle) * Far * 0.6f + Drop * 0.6f;
			Line(P, Tail, Head, 0.4f, 3.0f * Size, Solid(Color, 0.0f), Solid(Color, Fade));
			P.Star(Head, 9.0f * Size * Fade, Age * 8.0f + i, Solid(MixColor(Color, ColorRGBA(1, 1, 1, 1), 0.5f), Fade));
		}
		P.Additive(false);
	}

	// fireworks in the sky: the world is split into big cells and every cell fires now and then
	template<typename TPainter>
	void SkySalute(TPainter &P, vec2 TopLeft, vec2 BottomRight, float Time, float Amount)
	{
		constexpr float CELL_W = 560.0f, CELL_H = 420.0f;
		const int FirstX = (int)std::floor(TopLeft.x / CELL_W), LastX = (int)std::floor(BottomRight.x / CELL_W);
		const int FirstY = (int)std::floor(TopLeft.y / CELL_H), LastY = (int)std::floor(BottomRight.y / CELL_H);
		// very far zoomed out there would be too many
		if((LastX - FirstX + 1) * (LastY - FirstY + 1) > 80)
			return;
		for(int y = FirstY; y <= LastY; y++)
		{
			for(int x = FirstX; x <= LastX; x++)
			{
				const int Cell = x * 928371 + y * 1237;
				const float Period = 3.5f + 3.0f * Hash(Cell, 1);
				const float Shifted = Time + Hash(Cell, 2) * Period;
				const int Round = (int)std::floor(Shifted / Period);
				const int Seed = Cell + Round * 7919;
				if(Hash(Seed, 6) > 0.6f * Amount)
					continue;
				const vec2 Center((x + 0.2f + 0.6f * Hash(Seed, 7)) * CELL_W, (y + 0.2f + 0.6f * Hash(Seed, 8)) * CELL_H);
				const float Age = (Shifted - Round * Period) / 1.6f;
				Firework(P, Center, Age, Seed, 0.9f + 0.5f * Hash(Seed, 9), 0.85f);
			}
		}
	}

	// ---------------------------------------------------------------- laser and shotgun

	enum
	{
		LASER_GLOW = 0,
		LASER_SPARKS,
		LASER_SPIRAL,
		LASER_LIGHTNING,
		LASER_SNOW,
		NUM_LASER_STYLES,
	};

	// an effect over the beam From-To of the game, Out and In are the two colors of the laser
	template<typename TPainter>
	void Laser(TPainter &P, vec2 From, vec2 To, float Fade, float Time, int Style, float Power, ColorRGBA Out, ColorRGBA In, int Seed)
	{
		const vec2 D = To - From;
		const float Len = length(D);
		if(Len < 1.0f || Fade <= 0.0f)
			return;
		const vec2 T = D / Len;
		const vec2 N(-T.y, T.x);
		const ColorRGBA Core = MixColor(In, ColorRGBA(1, 1, 1, 1), 0.5f);
		P.Additive(true);
		// every style has the soft shine and the flares at both ends
		Line(P, From, To, 34.0f * Power * Fade, 34.0f * Power * Fade, Solid(Out, 0.13f * Fade), Solid(Out, 0.13f * Fade));
		Line(P, From, To, 17.0f * Power * Fade, 17.0f * Power * Fade, Solid(Out, 0.28f * Fade), Solid(Out, 0.28f * Fade));
		for(int End = 0; End < 2; End++)
		{
			const vec2 Pos = End ? To : From;
			const float Size = (End ? 1.0f : 0.65f) * Power;
			P.Glow(Pos, 78.0f * Size * (0.4f + 0.6f * Fade), Solid(Out, 0.8f * Fade));
			P.Star(Pos, 46.0f * Size * Fade, Time * 2.5f + End, Solid(Core, Fade));
		}

		const int Num = std::clamp((int)(Len / 16.0f), 4, 60);
		if(Style == LASER_SPARKS || Style == LASER_GLOW)
		{
			const int Count = Style == LASER_SPARKS ? Num * 2 : Num / 2;
			for(int i = 0; i < Count; i++)
			{
				const float Life = Frac(Time * (1.2f + Hash(i + Seed, 1)) + Hash(i + Seed, 2));
				const float Along = Hash(i + Seed, 3);
				const float Side = (Hash(i + Seed, 4) - 0.5f) * 2.0f;
				const vec2 Pos = From + D * Along + N * Side * (4.0f + 22.0f * Life) * Power;
				const float Strength = (1.0f - Life) * Fade;
				P.Star(Pos, (7.0f + 8.0f * Hash(i + Seed, 5)) * Power * Strength, Life * 6.0f + i, Solid(i % 2 ? Core : Out, Strength));
			}
		}
		else if(Style == LASER_SPIRAL)
		{
			for(int k = 0; k < 2; k++)
			{
				vec2 Prev = From;
				const int Segments = std::clamp((int)(Len / 6.0f), 8, 120);
				for(int i = 1; i <= Segments; i++)
				{
					const float Along = (float)i / Segments;
					const float Wave = std::sin(Along * Len * 0.075f - Time * 14.0f + k * pi);
					const float Calm = std::min(1.0f, std::sin(Along * pi) * 3.0f);
					const vec2 Pos = From + D * Along + N * Wave * 11.0f * Power * Calm;
					Line(P, Prev, Pos, 7.0f * Power * Fade, 7.0f * Power * Fade, Solid(Out, 0.3f * Fade), Solid(Out, 0.3f * Fade));
					Line(P, Prev, Pos, 2.4f * Power * Fade, 2.4f * Power * Fade, Solid(k ? Core : Out, Fade), Solid(k ? Core : Out, Fade));
					Prev = Pos;
				}
			}
		}
		else if(Style == LASER_LIGHTNING)
		{
			const int Frame = (int)(Time * 18.0f);
			for(int k = 0; k < 2; k++)
			{
				vec2 Prev = From;
				for(int i = 1; i <= Num; i++)
				{
					const float Along = (float)i / Num;
					const float Jump = i == Num ? 0.0f : (Hash(Seed + i + k * 97, Frame) - 0.5f) * (k ? 34.0f : 20.0f) * Power;
					const vec2 Pos = From + D * Along + N * Jump;
					Line(P, Prev, Pos, 8.0f * Power * Fade, 8.0f * Power * Fade, Solid(Out, 0.28f * Fade), Solid(Out, 0.28f * Fade));
					Line(P, Prev, Pos, 2.2f * Power * Fade, 2.2f * Power * Fade, Solid(Core, Fade * (k ? 0.6f : 1.0f)), Solid(Core, Fade * (k ? 0.6f : 1.0f)));
					Prev = Pos;
				}
			}
		}
		else if(Style == LASER_SNOW)
		{
			for(int i = 0; i < Num; i++)
			{
				const float Along = Frac((float)i / Num + Time * 0.25f);
				const float Side = std::sin(Time * 3.0f + i * 1.7f);
				const vec2 Pos = From + D * Along + N * Side * (8.0f + 8.0f * Hash(i + Seed, 1)) * Power;
				P.Glow(Pos, 18.0f * Power * Fade, Solid(Out, 0.55f * Fade));
				Flake(P, Pos, (4.0f + 3.5f * Hash(i + Seed, 2)) * Power * Fade, Time * 2.0f + i, ColorRGBA(1.0f, 1.0f, 1.0f, Fade));
			}
		}
		P.Additive(false);
	}

	// the pattern behind a bullet, From is the end of its way and To the bullet
	template<typename TPainter>
	void BulletTrail(TPainter &P, vec2 From, vec2 To, float Time, int Style, float Power, ColorRGBA Col, int Seed, float Alpha)
	{
		const vec2 D = To - From;
		const float Len = length(D);
		if(Len < 4.0f)
			return;
		const vec2 T = D / Len;
		const vec2 N(-T.y, T.x);
		const ColorRGBA Light = MixColor(Col, ColorRGBA(1, 1, 1, 1), 0.6f);
		P.Additive(true);
		Line(P, From, To, 1.0f, 15.0f * Power, Solid(Col, 0.0f), Solid(Col, 0.35f * Alpha));
		Line(P, From, To, 0.4f, 4.0f * Power, Solid(Light, 0.0f), Solid(Light, 0.85f * Alpha));
		P.Glow(To, 40.0f * Power, Solid(Col, 0.65f * Alpha));
		const int Num = std::clamp((int)(Len / 14.0f), 3, 14);
		if(Style == LASER_GLOW)
		{
			P.Star(To, 17.0f * Power, Time * 5.0f + Seed, Solid(Light, 0.9f * Alpha));
		}
		else if(Style == LASER_SPARKS)
		{
			for(int i = 0; i < Num; i++)
			{
				const float Life = Frac(Time * 3.0f + Hash(i + Seed, 2));
				const float Along = 1.0f - (i + Life) / Num;
				const vec2 Pos = From + D * Along + N * (Hash(i + Seed, 4) - 0.5f) * 30.0f * Power * (1.0f - Along);
				P.Star(Pos, (5.0f + 9.0f * Along) * Power, Life * 6.0f + i, Solid(i % 2 ? Light : Col, Along * Alpha));
			}
		}
		else if(Style == LASER_SPIRAL)
		{
			for(int k = 0; k < 2; k++)
			{
				vec2 Prev = From;
				for(int i = 1; i <= Num * 3; i++)
				{
					const float Along = (float)i / (Num * 3);
					const vec2 Pos = From + D * Along + N * std::sin(Along * Len * 0.11f - Time * 16.0f + k * pi) * 9.0f * Power;
					Line(P, Prev, Pos, 2.6f * Power, 2.6f * Power, Solid(k ? Light : Col, Along * Alpha), Solid(k ? Light : Col, Along * Alpha));
					Prev = Pos;
				}
			}
		}
		else if(Style == LASER_LIGHTNING)
		{
			const int Frame = (int)(Time * 20.0f);
			vec2 Prev = From;
			for(int i = 1; i <= Num; i++)
			{
				const float Along = (float)i / Num;
				const float Jump = i == Num ? 0.0f : (Hash(Seed + i, Frame) - 0.5f) * 24.0f * Power;
				const vec2 Pos = From + D * Along + N * Jump;
				Line(P, Prev, Pos, 7.0f * Power, 7.0f * Power, Solid(Col, 0.3f * Along * Alpha), Solid(Col, 0.3f * Along * Alpha));
				Line(P, Prev, Pos, 2.0f * Power, 2.0f * Power, Solid(Light, Along * Alpha), Solid(Light, Along * Alpha));
				Prev = Pos;
			}
		}
		else if(Style == LASER_SNOW)
		{
			for(int i = 0; i < Num / 2 + 1; i++)
			{
				const float Along = 1.0f - (float)i / (Num / 2 + 1);
				const vec2 Pos = From + D * Along + N * std::sin(Time * 6.0f + i * 2.1f + Seed) * 9.0f * Power;
				Flake(P, Pos, (3.0f + 4.0f * Along) * Power, Time * 4.0f + i, ColorRGBA(1.0f, 1.0f, 1.0f, Along * Alpha));
			}
		}
		P.Additive(false);
	}

	// ---------------------------------------------------------------- hammer combo

	// the higher the combo, the further the color goes from the own one over pink to gold
	inline ColorRGBA ComboColor(ColorRGBA Col, int Count)
	{
		if(Count >= 25)
			return MixColor(Rgb(255, 90, 170), Rgb(255, 206, 70), std::min(1.0f, (Count - 25) / 25.0f));
		return MixColor(Col, Rgb(255, 90, 170), std::clamp((Count - 8) / 17.0f, 0.0f, 1.0f));
	}

	// the number of the combo stands this far above the place of the blow
	constexpr float HIT_BELOW_NUMBER = 40.0f;

	// everything of the combo but the text: Remaining is the time left for the next hit from 1 to 0
	template<typename TPainter>
	void Combo(TPainter &P, vec2 C, int Count, float SinceHit, float Remaining, float SinceMilestone, int Style, float S, ColorRGBA Col, float Alpha)
	{
		const ColorRGBA Light = MixColor(Col, ColorRGBA(1, 1, 1, 1), 0.65f);
		const ColorRGBA Panel = Rgb(22, 10, 38, 0.82f * Alpha);
		const float Hit = std::exp(-SinceHit * 9.0f);
		P.Additive(true);
		P.Glow(C, (70.0f + 26.0f * Hit) * S, Solid(Col, (0.25f + 0.25f * Hit) * Alpha));
		P.Additive(false);

		// the blow itself, below the number: a white burst, pointed rays and sparks which fly away
		const vec2 Blow = C + vec2(0.0f, HIT_BELOW_NUMBER * S);
		const float Out = std::clamp(SinceHit / 0.24f, 0.0f, 1.0f);
		if(Out < 1.0f)
		{
			const float Ease = 1.0f - (1.0f - Out) * (1.0f - Out);
			const float Gone = 1.0f - Out;
			for(int i = 0; i < 9; i++)
			{
				const vec2 D = Dir(2.0f * pi * (i + Hash(i, Count) * 0.5f) / 9.0f);
				const float Long = (i % 3 == 0 ? 36.0f : 25.0f) * S;
				const vec2 From = Blow + D * (6.0f + 16.0f * Ease) * S;
				const vec2 To = Blow + D * (10.0f * S + Long * Ease);
				Line(P, From, To, 7.5f * S * Gone, 0.3f, Rgb(40, 14, 66, 0.85f * Alpha * Gone), Rgb(40, 14, 66, 0.0f));
				Line(P, From, To, 4.6f * S * Gone, 0.2f, Solid(ColorRGBA(1, 1, 1, 1), Alpha), Solid(Col, Alpha * Gone));
			}
			P.Disc(Blow, 13.0f * S * Gone, Solid(Light, Alpha * Gone));
			P.Disc(Blow, 7.0f * S * Gone, ColorRGBA(1, 1, 1, Alpha));
			P.Additive(true);
			P.Glow(Blow, 80.0f * S * (0.4f + Ease), Solid(Col, Alpha * Gone));
			P.Star(Blow, 56.0f * S * Gone, Count * 0.6f, Solid(Light, Alpha));
			P.Additive(false);
			constexpr int PARTS = 28;
			const float R = (8.0f + 30.0f * Ease) * S;
			for(int i = 0; i < PARTS; i++)
				Line(P, Blow + Dir(i * 2.0f * pi / PARTS) * R, Blow + Dir((i + 1) * 2.0f * pi / PARTS) * R, 3.0f * S * Gone, 3.0f * S * Gone, Solid(Light, Gone * Alpha), Solid(Light, Gone * Alpha));
		}
		const float Fly = std::clamp(SinceHit / 0.45f, 0.0f, 1.0f);
		if(Fly < 1.0f)
		{
			for(int i = 0; i < 7; i++)
			{
				const float Angle = 2.0f * pi * Hash(i, Count * 3);
				const float Speed = 26.0f + 30.0f * Hash(i, Count * 5);
				const vec2 Pos = Blow + (Dir(Angle) * Speed * Fly + vec2(0.0f, 30.0f * Fly * Fly)) * S;
				P.Disc(Pos, 2.8f * S * (1.0f - Fly), Solid(i % 2 ? Light : Col, Alpha));
			}
		}

		// an arc of the circle, it starts at the top
		const auto Ring = [&](float Radius, float Width, float Part, ColorRGBA From, ColorRGBA To) {
			const int Parts = std::max(1, (int)(40.0f * Part));
			for(int i = 0; i < Parts; i++)
			{
				const float T0 = (float)i / Parts, T1 = (float)(i + 1) / Parts;
				Line(P, C + Dir(-pi / 2.0f + T0 * Part * 2.0f * pi) * Radius, C + Dir(-pi / 2.0f + T1 * Part * 2.0f * pi) * Radius, Width, Width, MixColor(From, To, T0), MixColor(From, To, T1));
			}
		};
		// a rounded bar below the number which gets shorter
		const auto Bar = [&](float Y, float Half, float Width) {
			const vec2 Left = C + vec2(-Half, Y), Right = C + vec2(Half, Y);
			Line(P, Left, Right, Width, Width, Panel, Panel);
			P.Disc(Left, Width / 2.0f, Panel);
			P.Disc(Right, Width / 2.0f, Panel);
			const vec2 End = mix(Left, Right, std::clamp(Remaining, 0.0f, 1.0f));
			Line(P, Left, End, Width * 0.6f, Width * 0.6f, Solid(Col, Alpha), Solid(Light, Alpha));
			P.Disc(Left, Width * 0.3f, Solid(Col, Alpha));
			P.Additive(true);
			P.Glow(End, Width * 3.5f, Solid(Light, 0.8f * Alpha));
			P.Additive(false);
		};

		if(Style == 1)
		{
			// a dark badge in a ring which runs out
			const float R = 21.0f * S * (1.0f + 0.12f * Hit);
			P.Disc(C, R, Panel);
			Ring(R, 4.2f * S, 1.0f, Rgb(74, 40, 112, 0.9f * Alpha), Rgb(74, 40, 112, 0.9f * Alpha));
			Ring(R, 3.0f * S, std::clamp(Remaining, 0.0f, 1.0f), Solid(Light, Alpha), Solid(Col, Alpha));
		}
		else if(Style == 2)
		{
			// stars burst out with every hit and a few circle around
			const float Burst = 1.0f - std::exp(-SinceHit * 7.0f);
			P.Additive(true);
			for(int i = 0; i < 10; i++)
			{
				const vec2 D = Dir(2.0f * pi * i / 10.0f + Count * 0.7f);
				const float R = (14.0f + 30.0f * Burst * (0.7f + 0.3f * Hash(i, Count))) * S;
				Line(P, C + D * R * 0.72f, C + D * R, 0.3f, 2.2f * S, Solid(Col, 0.0f), Solid(Col, (1.0f - Burst) * Alpha));
				P.Star(C + D * R, (11.0f - 7.0f * Burst) * S, Burst * 3.0f + i, Solid(i % 2 ? Light : Col, (1.0f - Burst) * Alpha));
			}
			for(int i = 0; i < 3; i++)
				P.Star(C + vec2(std::cos(SinceHit * 6.0f + i * 2.1f) * 24.0f, std::sin(SinceHit * 6.0f + i * 2.1f) * 12.0f) * S, 8.0f * S, i, Solid(Light, Remaining * Alpha));
			P.Additive(false);
			Bar(21.0f * S, 20.0f * S, 4.5f * S);
		}
		else if(Style == 3)
		{
			// two neon lines like brackets around the number
			P.Additive(true);
			for(int Side = -1; Side <= 1; Side += 2)
			{
				const float X = (28.0f + 8.0f * Hit) * Side * S;
				const vec2 aPath[4] = {C + vec2(X - 7.0f * Side * S, -15.0f * S), C + vec2(X, -8.0f * S), C + vec2(X, 8.0f * S), C + vec2(X - 7.0f * Side * S, 15.0f * S)};
				for(int i = 0; i < 3; i++)
				{
					Line(P, aPath[i], aPath[i + 1], 8.0f * S, 8.0f * S, Solid(Col, 0.25f * Alpha), Solid(Col, 0.25f * Alpha));
					Line(P, aPath[i], aPath[i + 1], 2.2f * S, 2.2f * S, Solid(Light, Alpha), Solid(Light, Alpha));
				}
			}
			P.Additive(false);
			Bar(21.0f * S, 22.0f * S, 4.0f * S);
		}
		else
			Bar(19.0f * S, 18.0f * S, 4.5f * S);

		// every hundred: rings and a firework
		if(SinceMilestone >= 0.0f && SinceMilestone < 1.3f)
		{
			P.Additive(true);
			for(int i = 0; i < 3; i++)
			{
				const float T = std::clamp((SinceMilestone - i * 0.12f) / 0.9f, 0.0f, 1.0f);
				if(T <= 0.0f || T >= 1.0f)
					continue;
				constexpr int PARTS = 40;
				const float R = 14.0f + 76.0f * T * S;
				const ColorRGBA Gold = Rgb(255, 220, 110, 0.85f * (1.0f - T));
				for(int k = 0; k < PARTS; k++)
					Line(P, C + Dir(k * 2.0f * pi / PARTS) * R, C + Dir((k + 1) * 2.0f * pi / PARTS) * R, 4.0f * (1.0f - T) + 0.5f, 4.0f * (1.0f - T) + 0.5f, Gold, Gold);
			}
			P.Additive(false);
			Firework(P, C, SinceMilestone / 1.3f, Count, S, 1.0f);
		}
	}

	// ---------------------------------------------------------------- capes

	enum
	{
		CAPE_OFF = 0,
		CAPE_ROYAL,
		CAPE_RGB,
		CAPE_DARK,
		CAPE_NIGHT,
		CAPE_COMET,
		CAPE_NEON,
		CAPE_FLAME,
		CAPE_ICE,
		CAPE_XMAS,
		CAPE_PIZZA,
		CAPE_404,
		CAPE_PAPER,
		CAPE_WEB,
		CAPE_BRUTE,
		NUM_CAPES,
	};

	struct SCape
	{
		int m_Type;
		vec2 m_Body; // center of the tee body
		float m_FloorY;
		float m_TeeSize;
		float m_LookX;
		float m_Sway; // -1 to 1: how strong the cape is blown to the left or the right
		float m_Lift; // 0 hangs, 1 flies up while falling
		float m_Time;
		float m_Alpha;
		float m_Phase; // of the wave, the caller advances it, so a change of speed does not make the cloth jump
	};

	// a domino mask: two rounded ends, a bar between them and slits to look through
	template<typename TPainter>
	void MaskBand(TPainter &P, vec2 C, float S, const ColorRGBA &Edge, const ColorRGBA &Fill)
	{
		const vec2 Left = C + vec2(-8.0f, 0.0f) * S, Right = C + vec2(8.0f, 0.0f) * S;
		for(int Pass = 0; Pass < 2; Pass++)
		{
			const float R = (Pass == 0 ? 8.0f : 6.6f) * S;
			const ColorRGBA &Color = Pass == 0 ? Edge : Fill;
			P.Disc(Left, R, Color);
			P.Disc(Right, R, Color);
			P.Quad(Left + vec2(0.0f, -R), Right + vec2(0.0f, -R), Left + vec2(0.0f, R * 0.65f), Right + vec2(0.0f, R * 0.65f), Color, Color, Color, Color);
		}
	}

	template<typename TPainter>
	void MaskSlits(TPainter &P, vec2 C, float S, const ColorRGBA &Color)
	{
		for(int Side = -1; Side <= 1; Side += 2)
		{
			const vec2 Eye = C + vec2(Side * 8.0f, 0.0f) * S;
			P.Quad(Eye + vec2(Side * 4.5f, -3.5f) * S, Eye + vec2(Side * -4.0f, -0.5f) * S, Eye + vec2(Side * 3.0f, 2.0f) * S, Eye + vec2(Side * -2.5f, 2.5f) * S, Color, Color, Color, Color);
		}
	}

	// draws a mask through another painter: bigger, moved to where the tee looks and narrower on the
	// side which turns away, like a face on a ball
	template<typename TPainter>
	struct CTurnedPainter
	{
		static constexpr float GROW = 1.22f;
		TPainter &m_P;
		vec2 m_Center;
		vec2 m_Move;
		float m_Turn; // -1 to 1

		vec2 Map(vec2 Pos) const
		{
			const vec2 Local = Pos - m_Center;
			const float Narrow = Local.x * m_Turn > 0.0f ? 1.0f - 0.3f * std::fabs(m_Turn) : 1.0f;
			return m_Center + m_Move + vec2(Local.x * GROW * Narrow, Local.y * GROW);
		}
		void Additive(bool Enable) { m_P.Additive(Enable); }
		void Disc(vec2 Center, float Radius, ColorRGBA Color) { m_P.Disc(Map(Center), Radius * GROW, Color); }
		void Glow(vec2 Center, float Size, ColorRGBA Color) { m_P.Glow(Map(Center), Size * GROW, Color); }
		void Star(vec2 Center, float Size, float Angle, ColorRGBA Color) { m_P.Star(Map(Center), Size * GROW, Angle, Color); }
		void Quad(vec2 A, vec2 B, vec2 C, vec2 D, ColorRGBA CA, ColorRGBA CB, ColorRGBA CC, ColorRGBA CD) { m_P.Quad(Map(A), Map(B), Map(C), Map(D), CA, CB, CC, CD); }
	};

	// the mask as seen from the front
	template<typename TPainter>
	void MaskFace(TPainter &P, int Type, vec2 Body, float TeeSize, vec2 Look, float Time, float A)
	{
		const float S = TeeSize / 64.0f;
		const vec2 C = Body + vec2(0.0f, -5.0f) * S;
		const ColorRGBA White = Rgb(244, 244, 255, A), Black = Rgb(16, 14, 22, A);
		switch(Type)
		{
		case CAPE_WEB:
		{
			// a red mask with a web and round goggles
			const ColorRGBA Red = Rgb(208, 34, 46, A), Blue = Rgb(36, 70, 190, A), Thread = Rgb(30, 10, 18, A);
			MaskBand(P, C, S, Black, Red);
			for(int i = -2; i <= 2; i++)
				Line(P, C + vec2(0.0f, 4.0f) * S, C + vec2(i * 6.0f, -6.5f) * S, 0.9f * S, 0.9f * S, Thread, Thread);
			Line(P, C + vec2(-9.0f, -4.5f) * S, C + vec2(0.0f, -3.0f) * S, 0.8f * S, 0.8f * S, Thread, Thread);
			Line(P, C + vec2(0.0f, -3.0f) * S, C + vec2(9.0f, -4.5f) * S, 0.8f * S, 0.8f * S, Thread, Thread);
			for(int Side = -1; Side <= 1; Side += 2)
			{
				const vec2 Eye = C + vec2(Side * 7.5f, 0.0f) * S;
				P.Disc(Eye, 5.2f * S, Blue);
				P.Disc(Eye, 3.7f * S, White);
				P.Disc(Eye + vec2(Look.x, Look.y) * 1.2f * S, 1.7f * S, Black);
			}
			break;
		}
		case CAPE_BRUTE:
		{
			// a green brute: shaggy hair, a heavy brow and gritted teeth
			const ColorRGBA Green = Rgb(104, 190, 62, A), Shade = Rgb(52, 118, 38, A), Hair = Rgb(22, 30, 20, A);
			P.Disc(C + vec2(0.0f, -0.5f) * S, 12.5f * S, Shade);
			P.Disc(C + vec2(0.0f, -1.0f) * S, 11.3f * S, Green);
			P.Quad(C + vec2(-12.5f, 1.0f) * S, C + vec2(12.5f, 1.0f) * S, C + vec2(-9.0f, 15.0f) * S, C + vec2(9.0f, 15.0f) * S, Green, Green, Shade, Shade);
			static const float s_aaLocks[7][3] = {{-11.0f, -7.0f, -14.0f}, {-7.5f, -9.0f, -9.0f}, {-3.5f, -10.0f, -6.0f}, {0.5f, -10.5f, -2.0f}, {4.5f, -10.0f, 4.0f}, {8.0f, -9.0f, 9.0f}, {11.0f, -7.0f, 14.0f}};
			P.Disc(C + vec2(0.0f, -9.5f) * S, 6.5f * S, Hair);
			for(const auto &aLock : s_aaLocks)
			{
				const vec2 Base = C + vec2(aLock[0], aLock[1]) * S;
				P.Quad(Base + vec2(-3.4f, 0.0f) * S, Base + vec2(3.4f, 0.0f) * S, C + vec2(aLock[2] * 0.85f, aLock[1] + 6.0f) * S, C + vec2(aLock[2] * 0.85f, aLock[1] + 6.0f) * S, Hair, Hair, Hair, Hair);
				P.Disc(Base, 3.4f * S, Hair);
			}
			for(int Side = -1; Side <= 1; Side += 2)
			{
				const vec2 Eye = C + vec2(Side * 5.6f, 0.8f) * S;
				P.Disc(Eye, 3.0f * S, Rgb(250, 255, 210, A));
				P.Disc(Eye + vec2(Look.x, Look.y) * 1.1f * S, 1.4f * S, Black);
				Line(P, C + vec2(Side * 11.5f, -4.5f) * S, C + vec2(Side * 1.0f, -0.8f) * S, 3.2f * S, 4.4f * S, Shade, Shade);
				Line(P, C + vec2(Side * 2.0f, 3.5f) * S, C + vec2(Side * 3.0f, 6.0f) * S, 1.6f * S, 1.6f * S, Shade, Shade);
			}
			P.Quad(C + vec2(-7.5f, 8.0f) * S, C + vec2(7.5f, 8.0f) * S, C + vec2(-6.5f, 13.0f) * S, C + vec2(6.5f, 13.0f) * S, Hair, Hair, Hair, Hair);
			P.Quad(C + vec2(-6.3f, 9.0f) * S, C + vec2(6.3f, 9.0f) * S, C + vec2(-5.6f, 12.0f) * S, C + vec2(5.6f, 12.0f) * S, White, White, White, White);
			Line(P, C + vec2(-6.0f, 10.5f) * S, C + vec2(6.0f, 10.5f) * S, 0.7f * S, 0.7f * S, Hair, Hair);
			for(int i = -1; i <= 1; i++)
				Line(P, C + vec2(i * 3.0f, 9.0f) * S, C + vec2(i * 3.0f, 12.0f) * S, 0.7f * S, 0.7f * S, Hair, Hair);
			break;
		}
		case CAPE_OFF:
		case CAPE_DARK:
		{
			// short pointed ears which do not stick out of the tee
			const ColorRGBA Dark = Rgb(34, 32, 52, A), Edge = Rgb(120, 100, 190, A);
			for(int Side = -1; Side <= 1; Side += 2)
			{
				const vec2 Base = Body + vec2(Look.x * 2.0f + Side * 9.0f, -9.0f) * S;
				const vec2 Tip = Body + vec2(Look.x * 1.0f + Side * 11.0f, -20.5f) * S;
				P.Quad(Base + vec2(-5.0f, 0.0f) * S, Base + vec2(5.0f, 0.0f) * S, Tip, Tip, Dark, Dark, Edge, Edge);
			}
			MaskBand(P, C, S, Edge, Dark);
			MaskSlits(P, C, S, White);
			break;
		}
		case CAPE_ROYAL:
			MaskBand(P, C, S, Rgb(255, 209, 64, A), Rgb(172, 14, 40, A));
			MaskSlits(P, C, S, White);
			P.Disc(C + vec2(0.0f, -8.0f) * S, 3.2f * S, Rgb(255, 209, 64, A));
			P.Disc(C + vec2(0.0f, -8.0f) * S, 1.6f * S, Rgb(60, 190, 255, A));
			break;
		case CAPE_RGB:
		{
			const ColorRGBA Edge = Solid(color_cast<ColorRGBA>(ColorHSLA(Frac(Time * 0.3f), 1.0f, 0.55f)), A);
			const ColorRGBA Fill = Solid(color_cast<ColorRGBA>(ColorHSLA(Frac(Time * 0.3f + 0.35f), 0.9f, 0.45f)), A);
			MaskBand(P, C, S, Edge, Fill);
			MaskSlits(P, C, S, White);
			break;
		}
		case CAPE_NIGHT:
			MaskBand(P, C, S, Rgb(190, 204, 240, A), Rgb(30, 32, 92, A));
			MaskSlits(P, C, S, Rgb(255, 240, 150, A));
			P.Star(C + vec2(-12.0f, -5.0f) * S, 8.0f * S, Time, White);
			P.Star(C + vec2(10.0f, 4.0f) * S, 6.0f * S, -Time, White);
			break;
		case CAPE_COMET:
			MaskBand(P, C, S, Rgb(255, 200, 40, A), Rgb(214, 30, 46, A));
			MaskSlits(P, C, S, White);
			for(int i = -1; i <= 1; i++)
				Line(P, C + vec2(-9.0f, -10.0f + i * 3.0f) * S, C + vec2(2.0f, -8.0f) * S, 0.5f * S, 2.5f * S, Rgb(255, 200, 40, A), Rgb(255, 230, 120, A));
			P.Disc(C + vec2(2.0f, -8.0f) * S, 2.8f * S, Rgb(255, 230, 120, A));
			break;
		case CAPE_NEON:
		{
			// a glowing visor
			const ColorRGBA Cyan = Solid(color_cast<ColorRGBA>(ColorHSLA(0.5f + 0.06f * std::sin(Time * 2.0f), 1.0f, 0.6f)), A);
			MaskBand(P, C, S, Cyan, Rgb(10, 14, 24, A));
			const float Scan = std::sin(Time * 2.5f) * 10.0f;
			Line(P, C + vec2(-12.0f, 0.0f) * S, C + vec2(12.0f, 0.0f) * S, 2.0f * S, 2.0f * S, Cyan, Cyan);
			P.Disc(C + vec2(Scan, 0.0f) * S, 2.4f * S, White);
			break;
		}
		case CAPE_FLAME:
		{
			const ColorRGBA Yellow = Rgb(255, 214, 60, A), Orange = Rgb(232, 74, 14, A);
			for(int i = -2; i <= 2; i++)
			{
				const float Height = 7.0f - std::abs(i) * 1.5f + std::sin(Time * 9.0f + i * 1.7f) * 1.5f;
				const vec2 Base = C + vec2(i * 5.0f, -5.0f) * S;
				P.Quad(Base + vec2(-3.5f, 0.0f) * S, Base + vec2(3.5f, 0.0f) * S, Base + vec2(0.0f, -Height) * S, Base + vec2(0.0f, -Height) * S, Orange, Orange, Yellow, Yellow);
			}
			MaskBand(P, C, S, Yellow, Orange);
			MaskSlits(P, C, S, White);
			break;
		}
		case CAPE_ICE:
			MaskBand(P, C, S, White, Rgb(110, 175, 235, A));
			MaskSlits(P, C, S, White);
			Flake(P, C + vec2(0.0f, -9.0f) * S, 5.0f * S, Time * 0.6f, White);
			break;
		case CAPE_XMAS:
			MaskBand(P, C, S, Rgb(30, 130, 60, A), Rgb(196, 22, 34, A));
			MaskSlits(P, C, S, White);
			for(int i = 0; i <= 4; i++)
				P.Disc(C + vec2(-10.0f + i * 5.0f, -7.5f) * S, 3.0f * S, White);
			break;
		case CAPE_PIZZA:
			MaskBand(P, C, S, Rgb(190, 118, 48, A), Rgb(255, 205, 70, A));
			for(int Side = -1; Side <= 1; Side += 2)
			{
				// pepperoni with holes to look through
				const vec2 Eye = C + vec2(Side * 7.5f, 0.0f) * S;
				P.Disc(Eye, 5.0f * S, Rgb(190, 44, 28, A));
				P.Disc(Eye, 2.6f * S, White);
				P.Disc(Eye + vec2(Look.x, Look.y) * S, 1.3f * S, Black);
			}
			break;
		case CAPE_404:
		{
			// pixel glasses
			const float Pixel = 2.4f * S;
			const auto Block = [&](float X, float Y, float W, float H, const ColorRGBA &Color) {
				const vec2 TL = C + vec2(X, Y) * Pixel;
				P.Quad(TL, TL + vec2(W * Pixel, 0.0f), TL + vec2(0.0f, H * Pixel), TL + vec2(W * Pixel, H * Pixel), Color, Color, Color, Color);
			};
			Block(-7.0f, -2.0f, 14.0f, 1.0f, Black);
			Block(-6.0f, -1.0f, 5.0f, 2.0f, Black);
			Block(1.0f, -1.0f, 5.0f, 2.0f, Black);
			Block(-5.0f, 1.0f, 3.0f, 1.0f, Black);
			Block(2.0f, 1.0f, 3.0f, 1.0f, Black);
			Block(-5.0f, -1.0f, 1.0f, 1.0f, White);
			Block(-4.0f, 0.0f, 1.0f, 1.0f, White);
			Block(2.0f, -1.0f, 1.0f, 1.0f, White);
			Block(3.0f, 0.0f, 1.0f, 1.0f, White);
			break;
		}
		default:
		{
			// paper with torn holes
			MaskBand(P, C, S, Rgb(150, 155, 172, A), Rgb(248, 248, 252, A));
			MaskSlits(P, C, S, Black);
			for(int i = 0; i < 4; i++)
				Line(P, C + vec2(0.0f, -7.0f + i * 3.5f) * S, C + vec2(0.0f, -5.5f + i * 3.5f) * S, 1.2f * S, 1.2f * S, Rgb(150, 155, 172, A), Rgb(150, 155, 172, A));
			break;
		}
		}
	}

	// every cape has its own funny mask; all of them stay inside of the circle of the tee and turn to
	// where it looks
	template<typename TPainter>
	void Mask(TPainter &P, int Type, vec2 Body, float TeeSize, vec2 Look, float Time, float A)
	{
		const float S = TeeSize / 64.0f;
		// less upwards, the mask already sits high
		const vec2 Move(Look.x * 7.0f * S, Look.y * (Look.y > 0.0f ? 8.0f : 3.0f) * S);
		CTurnedPainter<TPainter> Turned{P, Body + vec2(0.0f, -5.0f) * S, Move, std::clamp(Look.x, -1.0f, 1.0f)};
		MaskFace(Turned, Type, Body, TeeSize, Look, Time, A);
	}

	inline ColorRGBA CapeTrim(int Type, float Time)
	{
		switch(Type)
		{
		case CAPE_ROYAL: return Rgb(255, 209, 64);
		case CAPE_DARK: return Rgb(115, 107, 153);
		case CAPE_NIGHT: return Rgb(190, 204, 240);
		case CAPE_COMET: return Rgb(255, 200, 40);
		case CAPE_NEON: return color_cast<ColorRGBA>(ColorHSLA(0.5f + 0.06f * std::sin(Time * 2.0f), 1.0f, 0.6f));
		case CAPE_FLAME: return Rgb(255, 224, 90);
		case CAPE_ICE: return Rgb(240, 252, 255);
		case CAPE_XMAS: return Rgb(250, 248, 244);
		case CAPE_PIZZA: return Rgb(190, 118, 48);
		case CAPE_404: return Rgb(70, 70, 82);
		case CAPE_PAPER: return Rgb(196, 200, 214);
		case CAPE_WEB: return Rgb(30, 30, 42);
		case CAPE_BRUTE: return Rgb(40, 92, 30);
		default: return Rgb(255, 255, 255);
		}
	}

	template<typename TPainter>
	void Cape(TPainter &P, const SCape &Cape)
	{
		const int Type = Cape.m_Type;
		if(Type <= CAPE_OFF || Type >= NUM_CAPES)
			return;
		const float Time = Cape.m_Time;
		const float Size = Cape.m_TeeSize;
		const float A = Cape.m_Alpha;
		// the shoulders are deep inside the tee, so the cloth comes out from behind its body
		const float TopY = Cape.m_Body.y - 0.08f * Size;
		const float Hang = std::max(Cape.m_FloorY - TopY, 0.3f * Size);
		const float Sway = std::clamp(Cape.m_Sway, -1.0f, 1.0f);
		const float Speed = std::fabs(Sway);
		const float Fly = std::clamp(std::max(Speed, Cape.m_Lift), 0.0f, 1.0f);
		// standing it drags on the floor behind the tee, moving it streams out like a flag
		const float Length = 1.5f * Hang + (1.5f * Size - 1.5f * Hang) * Fly;
		// the side to which the cloth flies up while falling, it changes smoothly
		const float Direction = std::clamp(Sway * 6.0f - (1.0f - std::min(1.0f, Speed * 6.0f)) * Cape.m_LookX, -1.0f, 1.0f);
		// standing it falls a bit to the back of the tee
		const float Angle = std::clamp(Sway * 1.6f + Direction * Cape.m_Lift * 1.2f - std::clamp(Cape.m_LookX, -1.0f, 1.0f) * 1.05f * (1.0f - Speed), -2.2f, 2.2f);
		constexpr int SLICES = 24;
		constexpr int COLUMNS = 8;
		const float TopHalf = 0.19f * Size;
		const float HemHalf = (0.48f + 0.04f * Fly) * Size;

		vec2 aMid[SLICES + 1], aSide[SLICES + 1];
		vec2 Point(Cape.m_Body.x - Cape.m_LookX * 0.04f * Size, TopY);
		for(int i = 0; i <= SLICES; i++)
		{
			const float T = (float)i / SLICES;
			// one slow and soft wave which grows towards the hem
			const float Wave = std::sin(Cape.m_Phase - T * 4.2f) * (0.004f + 0.1f * Fly) * T;
			const float Theta = Angle * (0.6f + 0.4f * T) + Wave;
			const vec2 Forward(std::sin(Theta), std::cos(Theta));
			const float Half = TopHalf + (HemHalf - TopHalf) * std::pow(T, 1.5f);
			aMid[i] = Point;
			aSide[i] = vec2(std::cos(Theta), -std::sin(Theta)) * Half;
			Point += Forward * (Length / SLICES);
		}
		const vec2 HemDir = normalize(vec2(std::sin(Angle), std::cos(Angle)));
		const bool Teeth = Type == CAPE_DARK || Type == CAPE_FLAME || Type == CAPE_ICE || Type == CAPE_BRUTE;
		// a cloth which would reach into the floor gets shorter as a whole: cutting single points off
		// at the floor folded the hem over itself and drew stray lines under the tee
		const float Floor = Cape.m_FloorY + (0.14f * Fly + 0.56f * std::clamp(Cape.m_Lift, 0.0f, 1.0f)) * Size;
		// measured without the wave, else the whole cloth would pulse with it
		float StillY = TopY;
		for(int i = 0; i < SLICES; i++)
			StillY += std::cos(Angle * (0.6f + 0.4f * i / SLICES)) * (Length / SLICES);
		const float Lowest = StillY + 0.5f * std::fabs(std::sin(Angle)) * HemHalf + (Teeth ? 0.2f : 0.11f) * Size;
		const float Squash = Lowest > Floor ? std::max(0.35f, (Floor - TopY) / (Lowest - TopY)) : 1.0f;
		// the point of the cloth at height T (0 shoulders, 1 hem) and U (-1 one edge, 1 the other one)
		const auto At = [&](float T, float U) {
			const float Scaled = std::clamp(T, 0.0f, 1.0f) * SLICES;
			const int i = std::min((int)Scaled, SLICES - 1);
			const float F = Scaled - i;
			// the edges are uneven like folded cloth
			const float Ripple = 1.0f + std::sin(T * 12.0f - Time * 2.0f + (U > 0.0f ? 0.0f : 2.4f)) * (0.008f + 0.13f * Fly) * T * std::fabs(U * U * U);
			vec2 Pos = mix(aMid[i], aMid[i + 1], F) + mix(aSide[i], aSide[i + 1], F) * (U * Ripple);
			// the hem hangs in points
			if(!Teeth)
				Pos += HemDir * (std::cos(U * pi * 4.0f) * 0.085f + std::cos(U * 5.0f + 1.0f) * 0.035f) * Size * (0.45f + 0.55f * Fly) * T * T * T * T;
			if(Pos.y > TopY)
				Pos.y = TopY + (Pos.y - TopY) * Squash;
			return Pos;
		};

		const auto Cloth = [&](float T, float U) {
			ColorRGBA Color;
			switch(Type)
			{
			case CAPE_ROYAL: Color = MixColor(Rgb(209, 23, 46), Rgb(107, 5, 28), T); break;
			case CAPE_RGB: Color = color_cast<ColorRGBA>(ColorHSLA(Frac(Time * 0.3f + T * 0.55f + U * 0.08f + 1.0f), 1.0f, 0.55f)); break;
			case CAPE_DARK: Color = MixColor(Rgb(43, 43, 56), Rgb(13, 13, 20), T); break;
			case CAPE_NIGHT: Color = MixColor(Rgb(20, 26, 74), Rgb(72, 26, 112), T); break;
			case CAPE_COMET: Color = MixColor(Rgb(235, 40, 52), Rgb(150, 12, 40), T); break;
			case CAPE_NEON: Color = MixColor(Rgb(18, 24, 36), Rgb(8, 10, 18), T); break;
			case CAPE_FLAME: Color = T < 0.55f ? MixColor(Rgb(130, 8, 8), Rgb(228, 60, 10), T / 0.55f) : MixColor(Rgb(228, 60, 10), Rgb(255, 190, 30), (T - 0.55f) / 0.45f); break;
			case CAPE_ICE: Color = MixColor(Rgb(90, 160, 235), Rgb(215, 242, 255), T); break;
			case CAPE_XMAS: Color = MixColor(Rgb(196, 22, 34), Rgb(122, 6, 20), T); break;
			case CAPE_PIZZA: Color = MixColor(Rgb(255, 205, 70), Rgb(244, 168, 40), T); break;
			case CAPE_404: Color = Rgb(16, 16, 20); break;
			case CAPE_WEB: Color = std::fabs(U) < 0.56f ? MixColor(Rgb(214, 30, 44), Rgb(140, 10, 28), T) : MixColor(Rgb(36, 70, 190), Rgb(18, 36, 110), T); break;
			case CAPE_BRUTE: Color = T < 0.62f + 0.06f * std::sin(U * 14.0f) ? MixColor(Rgb(96, 196, 62), Rgb(48, 128, 36), T) : MixColor(Rgb(112, 52, 150), Rgb(66, 28, 96), T); break;
			default: Color = MixColor(Rgb(250, 250, 252), Rgb(215, 218, 228), T); break;
			}
			// folds: they run down the cloth and move with it
			const float Fold = std::sin(U * 7.5f + std::sin(Cape.m_Phase + T * 3.0f) * 0.9f * Fly + T * 2.0f) * 0.07f * (0.35f + T);
			Color.r = std::clamp(Color.r + Fold, 0.0f, 1.0f);
			Color.g = std::clamp(Color.g + Fold, 0.0f, 1.0f);
			Color.b = std::clamp(Color.b + Fold, 0.0f, 1.0f);
			Color.a = A;
			return Color;
		};

		P.Additive(false);
		for(int i = 0; i < SLICES; i++)
		{
			const float T0 = (float)i / SLICES, T1 = (float)(i + 1) / SLICES;
			for(int k = 0; k < COLUMNS; k++)
			{
				const float U0 = -1.0f + 2.0f * k / COLUMNS, U1 = -1.0f + 2.0f * (k + 1) / COLUMNS;
				P.Quad(At(T0, U0), At(T0, U1), At(T1, U0), At(T1, U1), Cloth(T0, U0), Cloth(T0, U1), Cloth(T1, U0), Cloth(T1, U1));
			}
		}

		ColorRGBA Trim = CapeTrim(Type, Time);
		Trim.a = A;
		const ColorRGBA Outline = ColorRGBA(0.0f, 0.0f, 0.0f, 0.75f * A);
		// trim along both edges with a thin dark outline, so the cape stands out from every background
		for(int i = 0; i < SLICES; i++)
		{
			const float T0 = (float)i / SLICES, T1 = (float)(i + 1) / SLICES;
			for(int Side = -1; Side <= 1; Side += 2)
			{
				// thin at the shoulders
				const float Wide0 = (0.02f + 0.03f * T0) * Size, Wide1 = (0.02f + 0.03f * T1) * Size;
				Line(P, At(T0, Side * 0.93f), At(T1, Side * 0.93f), Wide0, Wide1, Trim, Trim);
				Line(P, At(T0, Side), At(T1, Side), 1.6f, 1.6f, Outline, Outline);
			}
		}

		// the hem
		if(Teeth)
		{
			constexpr int TEETH = 6;
			for(int i = 0; i < TEETH; i++)
			{
				const float U0 = -1.0f + 2.0f * i / TEETH, U1 = -1.0f + 2.0f * (i + 1) / TEETH;
				float Long = 0.13f;
				if(Type == CAPE_FLAME)
					Long = 0.12f + 0.14f * std::fabs(std::sin(Time * 6.0f + i * 1.9f));
				else if(Type == CAPE_ICE || Type == CAPE_BRUTE)
					Long = 0.09f + 0.14f * Hash(i, 5);
				const vec2 Left = At(1.0f, U0), Right = At(1.0f, U1);
				const vec2 Tip = (Left + Right) / 2.0f + HemDir * Long * Squash * Size + vec2(Type == CAPE_FLAME ? std::sin(Time * 8.0f + i) * 0.04f * Size : 0.0f, 0.0f);
				const ColorRGBA Base = Cloth(1.0f, (U0 + U1) / 2.0f);
				const ColorRGBA End = Type == CAPE_DARK || Type == CAPE_BRUTE ? Base : Type == CAPE_FLAME ? Solid(Rgb(255, 235, 120), 0.5f * A) :
															    Solid(Rgb(255, 255, 255), A);
				P.Quad(Left, Right, Tip, Tip, Base, Base, End, End);
				Line(P, Left, Tip, 1.4f, 1.0f, Outline, Outline);
				Line(P, Right, Tip, 1.4f, 1.0f, Outline, Outline);
			}
		}
		else
		{
			const float Wide = Type == CAPE_XMAS || Type == CAPE_PIZZA ? 0.11f * Size : 0.06f * Size;
			constexpr int PARTS = 12;
			for(int i = 0; i < PARTS; i++)
			{
				// ends in front of the edges, so nothing sticks out at the corners
				const vec2 Left = At(0.97f, -0.93f + 1.86f * i / PARTS), Right = At(0.97f, -0.93f + 1.86f * (i + 1) / PARTS);
				Line(P, Left, Right, Wide, Wide, Trim, Trim);
				if(Type == CAPE_XMAS)
					P.Disc(Left, Wide * 0.58f, Trim);
				Line(P, At(1.0f, -1.0f + 2.0f * i / PARTS), At(1.0f, -1.0f + 2.0f * (i + 1) / PARTS), 1.6f, 1.6f, Outline, Outline);
			}
		}

		// the pattern
		if(Type == CAPE_NIGHT)
		{
			for(int i = 0; i < 16; i++)
			{
				const vec2 Pos = At(0.2f + 0.72f * Hash(i, 1), (Hash(i, 2) - 0.5f) * 1.7f);
				const float Twinkle = 0.35f + 0.65f * std::fabs(std::sin(Time * 2.2f + i * 1.3f));
				P.Additive(true);
				P.Star(Pos, (4.0f + 7.0f * Hash(i, 3)) * Twinkle, i, Solid(Rgb(220, 232, 255), A * Twinkle));
				P.Additive(false);
			}
		}
		else if(Type == CAPE_COMET)
		{
			// a golden comet with three tails
			const vec2 Head = At(0.74f, 0.42f);
			for(int i = -1; i <= 1; i++)
				Line(P, At(0.5f + 0.08f * i, -0.62f + 0.16f * std::abs(i)), Head + vec2(0.0f, i * 3.0f), 0.6f, 5.0f, Solid(Trim, 0.0f), Trim);
			P.Disc(Head, 0.115f * Size, Trim);
			P.Disc(Head, 0.06f * Size, Solid(Rgb(255, 250, 220), A));
			P.Additive(true);
			P.Star(Head, 0.34f * Size, Time, Solid(Rgb(255, 230, 150), 0.8f * A));
			P.Additive(false);
		}
		else if(Type == CAPE_NEON)
		{
			const float Pulse = Frac(Time * 0.6f);
			for(int Side = -1; Side <= 1; Side += 2)
			{
				const vec2 aPath[4] = {At(0.12f, Side * 0.2f), At(0.45f, Side * 0.55f), At(0.66f, Side * 0.55f), At(0.9f, Side * 0.82f)};
				for(int i = 0; i < 3; i++)
				{
					Line(P, aPath[i], aPath[i + 1], 5.0f, 5.0f, Solid(Trim, 0.35f), Solid(Trim, 0.35f));
					Line(P, aPath[i], aPath[i + 1], 1.8f, 1.8f, Trim, Trim);
				}
				P.Disc(aPath[3], 2.6f, Trim);
				const int Part = std::min(2, (int)(Pulse * 3.0f));
				P.Additive(true);
				P.Glow(mix(aPath[Part], aPath[Part + 1], Pulse * 3.0f - Part), 16.0f, Solid(Rgb(255, 255, 255), A));
				P.Additive(false);
			}
		}
		else if(Type == CAPE_ICE || Type == CAPE_XMAS)
		{
			static const float s_aaPlaces[5][2] = {{0.38f, -0.66f}, {0.45f, 0.6f}, {0.68f, -0.2f}, {0.76f, 0.7f}, {0.8f, -0.72f}};
			for(int i = 0; i < 5; i++)
				Flake(P, At(s_aaPlaces[i][0], s_aaPlaces[i][1]), 0.075f * Size + Hash(i, 2) * 2.0f, i * 0.7f, Solid(Rgb(255, 255, 255), 0.92f * A));
		}
		else if(Type == CAPE_PIZZA)
		{
			static const float s_aaPlaces[6][2] = {{0.32f, -0.6f}, {0.4f, 0.55f}, {0.62f, -0.1f}, {0.7f, 0.68f}, {0.76f, -0.66f}, {0.84f, 0.22f}};
			for(int i = 0; i < 6; i++)
			{
				const vec2 Pos = At(s_aaPlaces[i][0], s_aaPlaces[i][1]);
				P.Disc(Pos, 0.1f * Size, Solid(Rgb(150, 30, 20), A));
				P.Disc(Pos, 0.078f * Size, Solid(Rgb(212, 56, 36), A));
				P.Disc(Pos + vec2(-2.0f, -1.5f), 1.4f, Solid(Rgb(245, 140, 110), A));
				P.Disc(Pos + vec2(2.0f, 2.0f), 1.1f, Solid(Rgb(120, 20, 16), A));
				// little leaves of basil between the slices
				const vec2 Leaf = At(s_aaPlaces[i][0] + 0.1f, s_aaPlaces[i][1] * 0.55f);
				Line(P, Leaf - vec2(3.0f, 1.5f), Leaf, 0.5f, 4.0f, Solid(Rgb(70, 160, 60), A), Solid(Rgb(70, 160, 60), A));
				Line(P, Leaf, Leaf + vec2(3.0f, 1.5f), 4.0f, 0.5f, Solid(Rgb(70, 160, 60), A), Solid(Rgb(70, 160, 60), A));
			}
		}
		else if(Type == CAPE_404)
		{
			// the digits as pixels, the picture glitches from time to time
			static const unsigned char s_aaFour[5] = {0b101, 0b101, 0b111, 0b001, 0b001};
			static const unsigned char s_aaZero[5] = {0b111, 0b101, 0b101, 0b101, 0b111};
			const float Glitch = Frac(Time * 0.45f) > 0.9f ? std::sin(Time * 60.0f) * 3.0f : 0.0f;
			// the text stays upright however the cloth turns
			const float Pixel = 0.064f * Size;
			vec2 Corner = At(0.68f, 0.0f) - vec2(5.5f, 2.5f) * Pixel;
			Corner.y = std::min(Corner.y, Cape.m_FloorY - 5.5f * Pixel);
			// behind the tee only a half of the digits would be seen, so they appear when the cloth streams out
			const float Shown = std::clamp((Fly - 0.45f) * 3.0f, 0.0f, 1.0f);
			for(int Layer = 0; Layer < 3 && Shown > 0.0f; Layer++)
			{
				ColorRGBA Color = Layer == 0 ? Solid(Rgb(255, 40, 80), A) : Layer == 1 ? Solid(Rgb(40, 230, 255), A) :
													 Solid(Rgb(245, 245, 250), A);
				Color.a *= Shown;
				const float Shift = Layer == 0 ? -1.3f + Glitch : Layer == 1 ? 1.3f - Glitch :
											       0.0f;
				for(int Digit = 0; Digit < 3; Digit++)
				{
					const unsigned char *pRows = Digit == 1 ? s_aaZero : s_aaFour;
					for(int y = 0; y < 5; y++)
					{
						for(int x = 0; x < 3; x++)
						{
							if(!(pRows[y] & (4 >> x)))
								continue;
							const vec2 TL = Corner + vec2((Digit * 4 + x) * Pixel + Shift, y * Pixel);
							P.Quad(TL, TL + vec2(Pixel, 0.0f), TL + vec2(0.0f, Pixel), TL + vec2(Pixel, Pixel), Color, Color, Color, Color);
						}
					}
				}
			}
		}
		else if(Type == CAPE_WEB)
		{
			// a web: threads from the neck and sagging rings between them
			const ColorRGBA Thread = Solid(Rgb(20, 20, 30), 0.85f * A);
			static const float s_aSpokes[7] = {-0.9f, -0.6f, -0.3f, 0.0f, 0.3f, 0.6f, 0.9f};
			for(float Spoke : s_aSpokes)
			{
				for(int i = 0; i < 6; i++)
					Line(P, At(0.1f + 0.145f * i, Spoke * (0.3f + 0.7f * i / 6.0f)), At(0.1f + 0.145f * (i + 1), Spoke * (0.3f + 0.7f * (i + 1) / 6.0f)), 1.3f, 1.3f, Thread, Thread);
			}
			for(int Ring = 1; Ring <= 5; Ring++)
			{
				const float T = 0.1f + 0.16f * Ring;
				const float Spread = 0.3f + 0.7f * (T - 0.1f) / 0.87f;
				for(int i = 0; i < 6; i++)
				{
					const vec2 A0 = At(T, s_aSpokes[i] * Spread), A1 = At(T, s_aSpokes[i + 1] * Spread);
					const vec2 Sag = At(T - 0.035f, (s_aSpokes[i] + s_aSpokes[i + 1]) * 0.5f * Spread);
					Line(P, A0, Sag, 1.2f, 1.2f, Thread, Thread);
					Line(P, Sag, A1, 1.2f, 1.2f, Thread, Thread);
				}
			}
		}
		else if(Type == CAPE_BRUTE)
		{
			// scratches in the cloth
			const ColorRGBA Scratch = Solid(Rgb(28, 66, 20), 0.9f * A);
			for(int i = 0; i < 3; i++)
			{
				const float U = -0.35f + 0.22f * i;
				Line(P, At(0.24f, U), At(0.52f, U + 0.34f), 0.8f, 3.2f, Scratch, Scratch);
			}
		}
		else if(Type == CAPE_PAPER)
		{
			// perforated lines between the sheets
			for(int Row = 1; Row <= 3; Row++)
			{
				const float T = Row * 0.25f;
				for(int i = 0; i < 9; i++)
					Line(P, At(T, -0.9f + i * 0.2f), At(T, -0.8f + i * 0.2f), 1.5f, 1.5f, Trim, Trim);
			}
		}

		// collar and clasp at the neck
		const vec2 NeckLeft = At(0.04f, -1.0f), NeckRight = At(0.04f, 1.0f);
		const vec2 Clasp = At(0.14f, 0.0f) + vec2(0.0f, 0.02f * Size);
		if(Type == CAPE_ROYAL || Type == CAPE_XMAS)
		{
			const ColorRGBA Fur = Solid(Rgb(250, 247, 242), A);
			for(int i = 0; i <= 6; i++)
				P.Disc(mix(NeckLeft, NeckRight, 0.16f + 0.68f * i / 6.0f), 0.07f * Size, Fur);
			if(Type == CAPE_ROYAL)
			{
				for(int i = 1; i <= 5; i++)
					P.Disc(mix(NeckLeft, NeckRight, 0.16f + 0.68f * i / 6.0f) + vec2(0.0f, (i % 2) * 0.02f * Size), 0.022f * Size, Solid(Rgb(20, 20, 26), A));
			}
		}
		else if(Type == CAPE_PAPER)
		{
			// the roll on the shoulder
			const vec2 Roll = NeckRight + vec2(0.06f * Size, -0.02f * Size);
			P.Disc(Roll, 0.16f * Size, Trim);
			P.Disc(Roll, 0.14f * Size, Solid(Rgb(252, 252, 255), A));
			P.Disc(Roll, 0.055f * Size, Solid(Rgb(168, 128, 84), A));
			P.Disc(Roll, 0.03f * Size, Solid(Rgb(70, 50, 34), A));
		}
		P.Disc(Clasp, 0.06f * Size, Outline);
		P.Disc(Clasp, 0.045f * Size, Type == CAPE_XMAS ? Solid(Rgb(255, 209, 64), A) : Trim);
	}
}

#endif
