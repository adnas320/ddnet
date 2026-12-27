#ifndef GAME_CLIENT_COMPONENTS_WINTER_SCENE_H
#define GAME_CLIENT_COMPONENTS_WINTER_SCENE_H

#include "fx_shapes.h"

// The winter hats and the scarf of the tee and a few shapes of winter things which the decorations of the map
// use too. Everything is drawn through the same painter as the effects, nothing allocates.
namespace WinterScene
{
	using FxShapes::Dir;
	using FxShapes::Hash;
	using FxShapes::Line;
	using FxShapes::Rgb;
	using FxShapes::Solid;

	template<typename TPainter>
	void Rect(TPainter &P, float X, float Y, float W, float H, ColorRGBA Top, ColorRGBA Bottom)
	{
		P.Quad(vec2(X, Y), vec2(X + W, Y), vec2(X, Y + H), vec2(X + W, Y + H), Top, Top, Bottom, Bottom);
	}

	template<typename TPainter>
	void Triangle(TPainter &P, vec2 A, vec2 B, vec2 C, ColorRGBA Color)
	{
		P.Quad(A, A, B, C, Color, Color, Color, Color);
	}

	// a fir tree with snow on its branches, Base is the foot of the trunk
	template<typename TPainter>
	void Pine(TPainter &P, vec2 Base, float Height)
	{
		const float Width = Height * 0.56f;
		Rect(P, Base.x - Height * 0.035f, Base.y - Height * 0.16f, Height * 0.07f, Height * 0.17f, Rgb(70, 48, 40), Rgb(52, 36, 32));
		for(int i = 0; i < 3; i++)
		{
			const float Y = Base.y - Height * (0.12f + i * 0.26f);
			const float Half = Width * 0.5f * (1.0f - i * 0.22f);
			const vec2 Top(Base.x, Y - Height * 0.4f);
			Triangle(P, Top, vec2(Base.x - Half, Y), vec2(Base.x + Half, Y), Rgb(28 + i * 6, 78 + i * 9, 76 + i * 8));
			Triangle(P, Top, vec2(Base.x - Half * 0.42f, Top.y + Height * 0.17f), vec2(Base.x + Half * 0.42f, Top.y + Height * 0.17f), Rgb(214, 228, 248));
		}
	}

	// the snow island a scene stands on
	template<typename TPainter>
	void Mound(TPainter &P, vec2 C, float Half)
	{
		constexpr int PARTS = 16;
		const auto Top = [&](float U) { return vec2(C.x + U * Half, C.y - std::sqrt(std::max(0.0f, 1.0f - U * U)) * 16.0f + 14.0f); };
		const auto Bottom = [&](float U) { return vec2(C.x + U * Half, C.y + 14.0f + std::sqrt(std::max(0.0f, 1.0f - U * U)) * (34.0f + 8.0f * std::sin(U * 9.0f))); };
		for(int i = 0; i < PARTS; i++)
		{
			const float U0 = -1.0f + 2.0f * i / PARTS, U1 = -1.0f + 2.0f * (i + 1) / PARTS;
			P.Quad(Top(U0), Top(U1), Bottom(U0), Bottom(U1), Rgb(206, 220, 246), Rgb(206, 220, 246), Rgb(74, 88, 142, 0.85f), Rgb(74, 88, 142, 0.85f));
			Line(P, Top(U0), Top(U1), 3.0f, 3.0f, Rgb(244, 249, 255), Rgb(244, 249, 255));
		}
	}

	template<typename TPainter>
	void Snowman(TPainter &P, vec2 Base, float S, ColorRGBA Scarf)
	{
		const ColorRGBA Snow = Rgb(238, 244, 255), Shade = Rgb(196, 210, 240);
		P.Disc(Base + vec2(0.0f, -20.0f) * S, 23.0f * S, Shade);
		P.Disc(Base + vec2(-2.0f, -22.0f) * S, 21.0f * S, Snow);
		P.Disc(Base + vec2(0.0f, -52.0f) * S, 16.0f * S, Shade);
		P.Disc(Base + vec2(-1.5f, -54.0f) * S, 14.5f * S, Snow);
		P.Disc(Base + vec2(0.0f, -76.0f) * S, 11.0f * S, Snow);
		Line(P, Base + vec2(-13.0f, -56.0f) * S, Base + vec2(-34.0f, -68.0f) * S, 2.6f * S, 2.0f * S, Rgb(96, 66, 48), Rgb(96, 66, 48));
		Line(P, Base + vec2(13.0f, -56.0f) * S, Base + vec2(33.0f, -64.0f) * S, 2.6f * S, 2.0f * S, Rgb(96, 66, 48), Rgb(96, 66, 48));
		Line(P, Base + vec2(-11.0f, -66.0f) * S, Base + vec2(11.0f, -66.0f) * S, 6.0f * S, 6.0f * S, Scarf, Scarf);
		Line(P, Base + vec2(8.0f, -66.0f) * S, Base + vec2(14.0f, -48.0f) * S, 5.0f * S, 5.0f * S, Scarf, Scarf);
		P.Disc(Base + vec2(-4.0f, -79.0f) * S, 1.6f * S, Rgb(30, 32, 48));
		P.Disc(Base + vec2(4.0f, -79.0f) * S, 1.6f * S, Rgb(30, 32, 48));
		Triangle(P, Base + vec2(0.0f, -76.0f) * S, Base + vec2(0.0f, -72.0f) * S, Base + vec2(14.0f, -73.0f) * S, Rgb(255, 140, 50));
		for(int i = 0; i < 3; i++)
			P.Disc(Base + vec2(0.0f, -58.0f + i * 7.0f) * S, 1.8f * S, Rgb(40, 44, 66));
		Rect(P, Base.x - 12.0f * S, Base.y - 87.0f * S, 24.0f * S, 3.5f * S, Rgb(36, 38, 58), Rgb(36, 38, 58));
		Rect(P, Base.x - 8.0f * S, Base.y - 100.0f * S, 16.0f * S, 13.0f * S, Rgb(52, 54, 80), Rgb(36, 38, 58));
		Rect(P, Base.x - 8.0f * S, Base.y - 90.0f * S, 16.0f * S, 3.0f * S, Scarf, Scarf);
	}

	template<typename TPainter>
	void Gift(TPainter &P, vec2 Base, float S, ColorRGBA Color, ColorRGBA Band)
	{
		Rect(P, Base.x - S / 2.0f, Base.y - S * 0.8f, S, S * 0.8f, Color, FxShapes::MixColor(Color, Rgb(20, 10, 40), 0.35f));
		Rect(P, Base.x - S * 0.57f, Base.y - S, S * 1.14f, S * 0.22f, Color, Color);
		Rect(P, Base.x - S * 0.09f, Base.y - S, S * 0.18f, S, Band, Band);
		Line(P, vec2(Base.x, Base.y - S), vec2(Base.x - S * 0.3f, Base.y - S * 1.3f), S * 0.12f, S * 0.06f, Band, Band);
		Line(P, vec2(Base.x, Base.y - S), vec2(Base.x + S * 0.3f, Base.y - S * 1.3f), S * 0.12f, S * 0.06f, Band, Band);
	}

	enum
	{
		HAT_SANTA = 0, // drawn with its own texture
		HAT_ELF,
		HAT_ANTLERS,
		HAT_KNITTED,
		HAT_EARMUFFS,
		NUM_HATS,
	};

	// Head is the center of the tee body, Size the size of the tee, Flip goes from -1 (looks left) to 1
	// and Angle tilts the hat
	template<typename TPainter>
	void Hat(TPainter &P, int Type, vec2 Head, float Size, float Flip, float Angle, float Time, float Alpha)
	{
		const vec2 Pivot = Head + vec2(0.0f, -0.24f * Size);
		const float Cos = std::cos(Angle), Sin = std::sin(Angle);
		// the point X, Y in tee sizes relative to the pivot on the head
		const auto At = [&](float X, float Y) {
			const vec2 V(X * Flip * Size, Y * Size);
			return Pivot + vec2(V.x * Cos - V.y * Sin, V.x * Sin + V.y * Cos);
		};
		const auto Color = [&](int R, int G, int B) { return Rgb(R, G, B, Alpha); };
		const auto Band = [&](float Y, float Half, float Width, ColorRGBA C) {
			constexpr int PARTS = 8;
			for(int i = 0; i < PARTS; i++)
			{
				const float U0 = -1.0f + 2.0f * i / PARTS, U1 = -1.0f + 2.0f * (i + 1) / PARTS;
				Line(P, At(U0 * Half, Y + U0 * U0 * 0.08f), At(U1 * Half, Y + U1 * U1 * 0.08f), Width * Size, Width * Size, C, C);
			}
			P.Disc(At(-Half, Y + 0.08f), Width * Size * 0.5f, C);
			P.Disc(At(Half, Y + 0.08f), Width * Size * 0.5f, C);
		};
		if(Type == HAT_ELF)
		{
			const float Swing = std::sin(Time * 2.4f) * 0.03f;
			P.Quad(At(-0.36f, 0.02f), At(0.36f, 0.02f), At(-0.12f, -0.42f), At(0.14f, -0.36f), Color(36, 120, 74), Color(36, 120, 74), Color(56, 164, 96), Color(56, 164, 96));
			Triangle(P, At(-0.12f, -0.42f), At(0.14f, -0.36f), At(-0.46f + Swing, -0.36f), Color(56, 164, 96));
			P.Disc(At(-0.47f + Swing, -0.34f), 0.07f * Size, Color(150, 100, 20));
			P.Disc(At(-0.48f + Swing, -0.35f), 0.055f * Size, Color(255, 206, 70));
			Band(0.0f, 0.38f, 0.1f, Color(200, 44, 58));
			for(int i = -1; i <= 1; i++)
				Triangle(P, At(i * 0.24f - 0.1f, 0.03f), At(i * 0.24f + 0.1f, 0.03f), At(i * 0.24f, 0.14f), Color(200, 44, 58));
		}
		else if(Type == HAT_ANTLERS)
		{
			const ColorRGBA Horn = Color(150, 106, 72), Dark = Color(100, 68, 48);
			for(int Side = -1; Side <= 1; Side += 2)
			{
				const vec2 aMain[4] = {At(Side * 0.17f, -0.02f), At(Side * 0.27f, -0.24f), At(Side * 0.42f, -0.36f), At(Side * 0.48f, -0.52f)};
				for(int i = 0; i < 3; i++)
					Line(P, aMain[i], aMain[i + 1], (0.085f - i * 0.018f) * Size, (0.067f - i * 0.018f) * Size, i == 0 ? Dark : Horn, Horn);
				Line(P, aMain[1], At(Side * 0.17f, -0.4f), 0.055f * Size, 0.028f * Size, Horn, Horn);
				Line(P, aMain[2], At(Side * 0.57f, -0.35f), 0.045f * Size, 0.025f * Size, Horn, Horn);
				P.Disc(aMain[3], 0.02f * Size, Horn);
			}
			Band(0.0f, 0.3f, 0.055f, Dark);
		}
		else if(Type == HAT_KNITTED)
		{
			constexpr int PARTS = 10;
			const vec2 Middle = At(0.0f, -0.04f);
			const auto Dome = [&](float T) { return At(-std::cos(T * pi) * 0.4f, -0.04f - std::sin(T * pi) * 0.34f); };
			for(int i = 0; i < PARTS; i++)
				Triangle(P, Middle, Dome((float)i / PARTS), Dome((float)(i + 1) / PARTS), i % 2 ? Color(52, 92, 170) : Color(62, 106, 190));
			Line(P, At(-0.33f, -0.18f), At(0.33f, -0.18f), 0.05f * Size, 0.05f * Size, Color(236, 242, 255), Color(236, 242, 255));
			Band(-0.02f, 0.41f, 0.12f, Color(236, 242, 255));
			P.Disc(At(0.0f, -0.43f), 0.12f * Size, Color(196, 208, 236));
			P.Disc(At(-0.02f, -0.45f), 0.095f * Size, Color(244, 248, 255));
		}
		else if(Type == HAT_EARMUFFS)
		{
			constexpr int PARTS = 14;
			const auto Arc = [&](float T) { return At(-std::cos(T * pi) * 0.45f, 0.18f - std::sin(T * pi) * 0.47f); };
			for(int i = 0; i < PARTS; i++)
				Line(P, Arc((float)i / PARTS), Arc((float)(i + 1) / PARTS), 0.06f * Size, 0.06f * Size, Color(60, 56, 84), Color(60, 56, 84));
			for(int Side = -1; Side <= 1; Side += 2)
			{
				P.Disc(At(Side * 0.46f, 0.2f), 0.17f * Size, Color(150, 60, 130));
				P.Disc(At(Side * 0.46f, 0.2f), 0.13f * Size, Color(224, 110, 190));
				P.Disc(At(Side * 0.44f, 0.16f), 0.045f * Size, Color(255, 190, 232));
			}
		}
	}

	// a scarf around the lower part of the tee, the loose end swings against the movement
	template<typename TPainter>
	void Scarf(TPainter &P, vec2 Body, float Size, float Sway, float Time, ColorRGBA Col, float Alpha)
	{
		const ColorRGBA Main(Col.r, Col.g, Col.b, Alpha);
		const ColorRGBA Dark = Solid(FxShapes::MixColor(Col, ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f), 0.35f), Alpha);
		const ColorRGBA Stripe = Rgb(244, 248, 255, Alpha);
		const float Side = Sway >= 0.0f ? 1.0f : -1.0f;
		const float Strength = std::min(1.0f, std::fabs(Sway));
		vec2 Point = Body + vec2(Side * 0.24f * Size, 0.27f * Size);
		constexpr int PARTS = 8;
		for(int i = 0; i < PARTS; i++)
		{
			const float T = (float)i / PARTS;
			const float Wave = std::sin(Time * 3.0f - T * 4.0f) * 0.12f * T;
			const float Theta = Side * (0.25f + Strength * 1.25f) + Wave;
			const vec2 Next = Point + vec2(std::sin(Theta), std::cos(Theta)) * (0.45f * Size / PARTS);
			Line(P, Point, Next, 0.16f * Size, 0.17f * Size, i == PARTS - 2 ? Stripe : Dark, i == PARTS - 2 ? Stripe : Dark);
			Point = Next;
		}
		constexpr int BAND = 10;
		for(int i = 0; i < BAND; i++)
		{
			const float U0 = -1.0f + 2.0f * i / BAND, U1 = -1.0f + 2.0f * (i + 1) / BAND;
			const vec2 A = Body + vec2(U0 * 0.43f, 0.2f + (1.0f - U0 * U0) * 0.13f) * Size;
			const vec2 B = Body + vec2(U1 * 0.43f, 0.2f + (1.0f - U1 * U1) * 0.13f) * Size;
			const ColorRGBA C = i % 3 == 1 ? Stripe : Main;
			Line(P, A, B, 0.16f * Size, 0.16f * Size, C, C);
		}
		P.Disc(Body + vec2(Side * 0.24f, 0.3f) * Size, 0.1f * Size, Main);
	}
}

#endif
