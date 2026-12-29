#ifndef GAME_CLIENT_COMPONENTS_HOLIDAY_SHAPES_H
#define GAME_CLIENT_COMPONENTS_HOLIDAY_SHAPES_H

#include "winter_scene.h"

// The things which can stand on the floor of the map and the pets, drawn from simple shapes through the
// painter of the effects. A thing fits into 3 tiles of width and 4 of height, nothing allocates.
namespace HolidayShapes
{
	using FxShapes::Line;
	using FxShapes::Rgb;
	using WinterScene::Rect;
	using WinterScene::Triangle;

	enum
	{
		DECOR_TREE = 0,
		DECOR_SNOWMAN,
		DECOR_GIFTS,
		DECOR_KOLOBOK,
		DECOR_HOOK,
		DECOR_CAT,
		DECOR_DOG,
		DECOR_POOP,
		DECOR_TOILET,
		DECOR_MUSHROOM,
		NUM_DECOR,
	};

	enum
	{
		PET_OFF = 0,
		PET_DEER,
		PET_SANTA,
		PET_CAT,
		PET_DOG,
		PET_PENGUIN,
		NUM_PETS,
	};

	// snow lying on the floor, Base is the middle of its bottom
	template<typename TPainter>
	void SnowPile(TPainter &P, vec2 Base, float Half)
	{
		constexpr int PARTS = 14;
		const auto Top = [&](float U) {
			return vec2(Base.x + U * Half, Base.y - std::sqrt(std::max(0.0f, 1.0f - U * U)) * (9.0f + 2.5f * std::sin(U * 8.0f)));
		};
		for(int i = 0; i < PARTS; i++)
		{
			const float U0 = -1.0f + 2.0f * i / PARTS, U1 = -1.0f + 2.0f * (i + 1) / PARTS;
			P.Quad(Top(U0), Top(U1), vec2(Base.x + U0 * Half, Base.y), vec2(Base.x + U1 * Half, Base.y), Rgb(248, 251, 255), Rgb(248, 251, 255), Rgb(198, 214, 244), Rgb(198, 214, 244));
		}
	}

	// a cat which sits or walks, Facing is 1 to the right and -1 to the left
	template<typename TPainter>
	void Cat(TPainter &P, vec2 Base, float S, float Facing, float Time, float Walk)
	{
		const auto At = [&](float X, float Y) { return Base + vec2(X * Facing, Y) * S; };
		const ColorRGBA Fur = Rgb(238, 160, 70), Dark = Rgb(186, 108, 40), White = Rgb(255, 242, 226);
		const float Tail = std::sin(Time * 3.0f) * 6.0f;
		Line(P, At(-14, -12), At(-26, -20), 7 * S, 6 * S, Fur, Fur);
		Line(P, At(-26, -20), At(-24 + Tail, -38), 6 * S, 4 * S, Fur, Dark);
		for(int i = 0; i < 2; i++)
		{
			const float Step = std::sin(Walk + i * pi) * 4.0f;
			Line(P, At(-8 + i * 16, -10), At(-8 + i * 16 + Step, -1), 6 * S, 5 * S, Dark, Dark);
		}
		P.Disc(At(-7, -14), 11 * S, Fur);
		P.Disc(At(3, -15), 11 * S, Fur);
		P.Disc(At(5, -11), 6 * S, White);
		P.Disc(At(12, -28), 11 * S, Fur);
		Triangle(P, At(3, -33), At(9, -37), At(3, -46), Fur);
		Triangle(P, At(15, -37), At(22, -33), At(22, -46), Fur);
		P.Disc(At(9, -29), 2.2f * S, Rgb(40, 60, 40));
		P.Disc(At(17, -29), 2.2f * S, Rgb(40, 60, 40));
		P.Disc(At(13, -24), 4.5f * S, White);
		P.Disc(At(13, -25), 1.4f * S, Rgb(230, 110, 130));
		for(int i = -1; i <= 1; i += 2)
		{
			Line(P, At(16, -23), At(27, -23 + i * 3), 0.9f, 0.6f, White, White);
			Line(P, At(10, -23), At(0, -23 + i * 3), 0.9f, 0.6f, White, White);
		}
	}

	template<typename TPainter>
	void Dog(TPainter &P, vec2 Base, float S, float Facing, float Time, float Walk)
	{
		const auto At = [&](float X, float Y) { return Base + vec2(X * Facing, Y) * S; };
		const ColorRGBA Fur = Rgb(190, 140, 96), Dark = Rgb(120, 80, 54), White = Rgb(250, 240, 226);
		Line(P, At(-16, -18), At(-26 + std::sin(Time * 9.0f) * 4.0f, -32), 6 * S, 4 * S, Fur, White);
		for(int i = 0; i < 2; i++)
		{
			const float Step = std::sin(Walk + i * pi) * 5.0f;
			Line(P, At(-10 + i * 18, -12), At(-10 + i * 18 + Step, -1), 6.5f * S, 5.5f * S, Dark, Dark);
		}
		P.Disc(At(-9, -16), 11 * S, Fur);
		P.Disc(At(4, -17), 12 * S, Fur);
		Line(P, At(-9, -16), At(4, -17), 22 * S, 24 * S, Fur, Fur);
		P.Disc(At(14, -31), 12 * S, Fur);
		P.Disc(At(21, -27), 7 * S, White);
		P.Disc(At(26, -29), 2.8f * S, Rgb(34, 26, 30));
		Line(P, At(8, -40), At(3, -23), 8 * S, 6 * S, Dark, Dark);
		P.Disc(At(17, -34), 2.2f * S, Rgb(34, 26, 30));
		Line(P, At(22, -22), At(23, -17 + std::sin(Time * 6.0f) * 1.5f), 4 * S, 3 * S, Rgb(236, 120, 140), Rgb(236, 120, 140));
		Line(P, At(6, -22), At(18, -19), 4 * S, 4 * S, Rgb(206, 40, 56), Rgb(206, 40, 56));
	}

	template<typename TPainter>
	void Deer(TPainter &P, vec2 Base, float S, float Facing, float Time, float Walk)
	{
		const auto At = [&](float X, float Y) { return Base + vec2(X * Facing, Y) * S; };
		const ColorRGBA Fur = Rgb(166, 108, 66), Dark = Rgb(100, 64, 42), White = Rgb(246, 230, 208), Horn = Rgb(208, 170, 112);
		for(int i = 0; i < 4; i++)
		{
			const float X = i < 2 ? -13.0f + i * 7.0f : 3.0f + (i - 2) * 7.0f;
			const float Step = std::sin(Walk + i * 1.7f) * 5.0f;
			Line(P, At(X, -22), At(X + Step, -1), 4.5f * S, 3.2f * S, i % 2 ? Dark : Fur, Dark);
		}
		P.Disc(At(-11, -25), 10 * S, Fur);
		P.Disc(At(8, -25), 10 * S, Fur);
		Line(P, At(-11, -25), At(8, -25), 20 * S, 20 * S, Fur, Fur);
		P.Disc(At(-19, -30), 4 * S, White);
		Line(P, At(10, -28), At(18, -44), 10 * S, 8 * S, Fur, Fur);
		P.Disc(At(20, -47), 9 * S, Fur);
		Line(P, At(20, -46), At(30, -43), 10 * S, 7 * S, Fur, White);
		P.Disc(At(31, -43), 3.4f * S, Rgb(236, 46, 56));
		P.Additive(true);
		P.Glow(At(31, -43), 18 * S, Rgb(255, 70, 70, 0.5f + 0.25f * std::sin(Time * 4.0f)));
		P.Additive(false);
		P.Disc(At(21, -49), 1.9f * S, Rgb(30, 22, 26));
		Triangle(P, At(13, -52), At(17, -54), At(8, -61), Fur);
		for(int Side = -1; Side <= 1; Side += 2)
		{
			const vec2 Root = At(19 + Side * 3, -55);
			const vec2 Middle = At(19 + Side * 9, -67);
			Line(P, Root, Middle, 3 * S, 2.4f * S, Horn, Horn);
			Line(P, Middle, At(19 + Side * 8, -77), 2.4f * S, 1.4f * S, Horn, Horn);
			Line(P, Middle, At(19 + Side * 17, -71), 2.2f * S, 1.2f * S, Horn, Horn);
		}
		Line(P, At(10, -33), At(20, -38), 4 * S, 4 * S, Rgb(206, 40, 56), Rgb(206, 40, 56));
		P.Disc(At(16, -31), 2.8f * S, Rgb(255, 209, 64));
	}

	// a little Santa with a sack
	template<typename TPainter>
	void Santa(TPainter &P, vec2 Base, float S, float Facing, float Time, float Walk)
	{
		const auto At = [&](float X, float Y) { return Base + vec2(X * Facing, Y) * S; };
		const ColorRGBA Red = Rgb(212, 34, 46), DarkRed = Rgb(140, 14, 28), White = Rgb(250, 248, 244), Skin = Rgb(246, 194, 156), Boot = Rgb(40, 30, 36);
		P.Disc(At(-17, -25), 13 * S, Rgb(128, 86, 56));
		Line(P, At(-17, -36), At(-8, -38), 5 * S, 4 * S, Rgb(150, 104, 66), Rgb(150, 104, 66));
		for(int i = 0; i < 2; i++)
		{
			const float Step = std::sin(Walk + i * pi) * 5.0f;
			Line(P, At(-5 + i * 10, -10), At(-5 + i * 10 + Step, -2), 7 * S, 8 * S, DarkRed, Boot);
		}
		P.Disc(At(0, -20), 15 * S, Red);
		Line(P, At(-13, -18), At(13, -18), 4.5f * S, 4.5f * S, Boot, Boot);
		Rect(P, At(0, 0).x - 3.5f * S, At(0, -21).y, 7 * S, 6 * S, Rgb(255, 209, 64), Rgb(220, 160, 30));
		P.Disc(At(2, -39), 10 * S, Skin);
		for(int i = 0; i < 5; i++)
			P.Disc(At(-5 + i * 3.6f, -33 + std::sin(i * 0.8f) * 4.0f), 4.8f * S, White);
		P.Disc(At(3, -38), 2.6f * S, Rgb(236, 130, 120));
		P.Disc(At(0, -42), 1.5f * S, Boot);
		P.Disc(At(7, -42), 1.5f * S, Boot);
		const vec2 Tip = At(-9 + std::sin(Time * 2.5f) * 2.0f, -60);
		Triangle(P, At(-8, -46), At(13, -46), Tip, Red);
		Line(P, At(-9, -46), At(14, -46), 5 * S, 5 * S, White, White);
		P.Disc(Tip, 4 * S, White);
		Line(P, At(9, -24), At(17, -17 + std::sin(Walk) * 2.0f), 6 * S, 5 * S, Red, Red);
		P.Disc(At(18, -16 + std::sin(Walk) * 2.0f), 3.6f * S, White);
	}

	template<typename TPainter>
	void Penguin(TPainter &P, vec2 Base, float S, float Facing, float Time, float Walk)
	{
		const float Waddle = std::sin(Walk) * 3.0f;
		const auto At = [&](float X, float Y) { return Base + vec2(X * Facing + Waddle * (-Y / 44.0f), Y) * S; };
		const ColorRGBA Black = Rgb(36, 40, 60), White = Rgb(246, 248, 255), Orange = Rgb(255, 156, 40);
		for(int Side = -1; Side <= 1; Side += 2)
			Line(P, Base + vec2(Side * 7.0f, -3.0f) * S, Base + vec2(Side * 7.0f + 6.0f * Facing, -2.0f) * S, 5 * S, 4 * S, Orange, Orange);
		P.Disc(At(0, -18), 15 * S, Black);
		P.Disc(At(0, -34), 11.5f * S, Black);
		P.Disc(At(3, -17), 11 * S, White);
		P.Disc(At(3, -35), 6.5f * S, White);
		P.Disc(At(1, -37), 1.6f * S, Black);
		P.Disc(At(8, -37), 1.6f * S, Black);
		Triangle(P, At(6, -34), At(7, -29), At(17, -31), Orange);
		const float Flap = std::sin(Time * 5.0f) * 3.0f;
		Line(P, At(-11, -26), At(-21, -12 - Flap), 7 * S, 3 * S, Black, Black);
		Line(P, At(-9, -26), At(11, -26), 4.5f * S, 4.5f * S, Rgb(206, 40, 56), Rgb(206, 40, 56));
		Line(P, At(8, -26), At(10, -16), 4 * S, 4 * S, Rgb(206, 40, 56), Rgb(206, 40, 56));
	}

	template<typename TPainter>
	void Pet(TPainter &P, int Type, vec2 Base, float S, float Facing, float Time, float Walk)
	{
		if(Type == PET_DEER)
			Deer(P, Base, S, Facing, Time, Walk);
		else if(Type == PET_SANTA)
			Santa(P, Base, S, Facing, Time, Walk);
		else if(Type == PET_CAT)
			Cat(P, Base, S, Facing, Time, Walk);
		else if(Type == PET_DOG)
			Dog(P, Base, S, Facing, Time, Walk);
		else if(Type == PET_PENGUIN)
			Penguin(P, Base, S, Facing, Time, Walk);
	}

	// a thing on the floor, Base is the middle of the floor under it
	template<typename TPainter>
	void Decor(TPainter &P, int Type, vec2 Base, float Time, int Seed, bool Snow, bool Gifts)
	{
		if(Snow && Type != DECOR_HOOK)
			SnowPile(P, Base, 46.0f);
		if(Type == DECOR_TREE)
		{
			WinterScene::Pine(P, Base + vec2(0.0f, -3.0f), 118.0f);
			static const float s_aaLamps[9][2] = {{-20, -30}, {8, -36}, {24, -28}, {-12, -52}, {14, -60}, {-4, -68}, {10, -84}, {-8, -90}, {1, -46}};
			static const int s_aaColors[4][3] = {{255, 70, 80}, {255, 210, 60}, {80, 200, 255}, {120, 255, 120}};
			for(int i = 0; i < 9; i++)
			{
				const int *pC = s_aaColors[(i + Seed) & 3];
				const vec2 Pos = Base + vec2(s_aaLamps[i][0], s_aaLamps[i][1]);
				const float Blink = 0.5f + 0.5f * std::sin(Time * 2.4f + i * 1.7f + Seed);
				P.Disc(Pos, 2.8f, Rgb(pC[0], pC[1], pC[2]));
				P.Additive(true);
				P.Glow(Pos, 15.0f, Rgb(pC[0], pC[1], pC[2], 0.55f * Blink));
				P.Additive(false);
			}
			P.Additive(true);
			P.Glow(Base + vec2(0.0f, -120.0f), 34.0f, Rgb(255, 220, 110, 0.6f));
			P.Star(Base + vec2(0.0f, -120.0f), 17.0f, std::sin(Time) * 0.3f, Rgb(255, 235, 150));
			P.Additive(false);
			if(Gifts)
			{
				WinterScene::Gift(P, Base + vec2(-26.0f, -5.0f), 18.0f, Rgb(206, 50, 66), Rgb(255, 214, 90));
				WinterScene::Gift(P, Base + vec2(24.0f, -5.0f), 14.0f, Rgb(72, 110, 214), Rgb(240, 244, 255));
				WinterScene::Gift(P, Base + vec2(8.0f, -3.0f), 11.0f, Rgb(120, 62, 176), Rgb(255, 214, 90));
			}
		}
		else if(Type == DECOR_SNOWMAN)
			WinterScene::Snowman(P, Base + vec2(0.0f, -3.0f), 0.86f, Seed & 1 ? Rgb(206, 40, 56) : Rgb(50, 110, 210));
		else if(Type == DECOR_GIFTS)
		{
			WinterScene::Gift(P, Base + vec2(-18.0f, -5.0f), 28.0f, Rgb(206, 50, 66), Rgb(255, 214, 90));
			WinterScene::Gift(P, Base + vec2(16.0f, -5.0f), 22.0f, Rgb(50, 140, 90), Rgb(240, 244, 255));
			WinterScene::Gift(P, Base + vec2(-4.0f, -28.0f), 16.0f, Rgb(72, 110, 214), Rgb(255, 214, 90));
		}
		else if(Type == DECOR_KOLOBOK)
		{
			const vec2 C = Base + vec2(0.0f, -30.0f);
			P.Disc(C, 27.0f, Rgb(186, 118, 34));
			P.Disc(C + vec2(-1.5f, -2.0f), 24.0f, Rgb(250, 196, 74));
			P.Disc(C + vec2(-9.0f, -11.0f), 7.0f, Rgb(255, 226, 130));
			for(int Side = -1; Side <= 1; Side += 2)
			{
				P.Disc(C + vec2(Side * 8.0f, -5.0f), 3.4f, Rgb(50, 30, 24));
				P.Disc(C + vec2(Side * 16.0f, 4.0f), 4.0f, Rgb(244, 130, 110));
			}
			Line(P, C + vec2(-9.0f, 8.0f), C + vec2(0.0f, 13.0f), 2.6f, 2.6f, Rgb(120, 50, 30), Rgb(120, 50, 30));
			Line(P, C + vec2(0.0f, 13.0f), C + vec2(9.0f, 8.0f), 2.6f, 2.6f, Rgb(120, 50, 30), Rgb(120, 50, 30));
		}
		else if(Type == DECOR_HOOK)
		{
			const ColorRGBA Metal = Rgb(176, 184, 204), Dark = Rgb(92, 98, 122);
			for(int i = 0; i < 6; i++)
			{
				const vec2 Link = Base + vec2(std::sin(i * 0.9f) * 4.0f, -92.0f + i * 11.0f);
				P.Disc(Link, 6.0f, Dark);
				P.Disc(Link, 3.0f, Metal);
			}
			Line(P, Base + vec2(0.0f, -30.0f), Base + vec2(0.0f, -10.0f), 8.0f, 8.0f, Metal, Dark);
			for(int Side = -1; Side <= 1; Side += 2)
			{
				Line(P, Base + vec2(0.0f, -12.0f), Base + vec2(Side * 18.0f, -4.0f), 8.0f, 6.0f, Metal, Metal);
				Line(P, Base + vec2(Side * 18.0f, -4.0f), Base + vec2(Side * 24.0f, -22.0f), 6.0f, 1.0f, Metal, Dark);
			}
		}
		else if(Type == DECOR_CAT)
			Cat(P, Base + vec2(0.0f, -2.0f), 1.25f, Seed & 1 ? 1.0f : -1.0f, Time + Seed, 0.0f);
		else if(Type == DECOR_DOG)
			Dog(P, Base + vec2(0.0f, -2.0f), 1.2f, Seed & 1 ? 1.0f : -1.0f, Time + Seed, 0.0f);
		else if(Type == DECOR_POOP)
		{
			const ColorRGBA Brown = Rgb(132, 82, 40), Light = Rgb(168, 112, 60);
			for(int Level = 0; Level < 3; Level++)
			{
				const float Half = 24.0f - Level * 7.0f, Y = -8.0f - Level * 13.0f, R = 9.0f - Level;
				P.Disc(Base + vec2(-Half + R, Y), R, Brown);
				P.Disc(Base + vec2(Half - R, Y), R, Brown);
				Line(P, Base + vec2(-Half + R, Y), Base + vec2(Half - R, Y), R * 2.0f, R * 2.0f, Brown, Brown);
				Line(P, Base + vec2(-Half + R, Y - R * 0.5f), Base + vec2(Half - R * 2.0f, Y - R * 0.5f), 3.0f, 3.0f, Light, Light);
			}
			Triangle(P, Base + vec2(-7.0f, -42.0f), Base + vec2(7.0f, -42.0f), Base + vec2(6.0f, -55.0f), Brown);
			for(int Side = -1; Side <= 1; Side += 2)
			{
				P.Disc(Base + vec2(Side * 7.0f, -23.0f), 4.6f, Rgb(250, 250, 255));
				P.Disc(Base + vec2(Side * 7.0f + 1.0f, -22.0f), 2.2f, Rgb(30, 24, 30));
			}
		}
		else if(Type == DECOR_TOILET)
		{
			const ColorRGBA White = Rgb(246, 248, 255), Shade = Rgb(190, 200, 228);
			Rect(P, Base.x - 24.0f, Base.y - 66.0f, 20.0f, 36.0f, White, Shade);
			Rect(P, Base.x - 27.0f, Base.y - 72.0f, 26.0f, 8.0f, White, Shade);
			P.Disc(Base + vec2(-9.0f, -66.0f), 3.0f, Rgb(160, 168, 196));
			P.Quad(Base + vec2(-10.0f, -34.0f), Base + vec2(28.0f, -34.0f), Base + vec2(-4.0f, -12.0f), Base + vec2(16.0f, -12.0f), White, White, Shade, Shade);
			Rect(P, Base.x - 8.0f, Base.y - 13.0f, 22.0f, 11.0f, White, Shade);
			Line(P, Base + vec2(-12.0f, -35.0f), Base + vec2(30.0f, -35.0f), 7.0f, 7.0f, White, White);
		}
		else if(Type == DECOR_MUSHROOM)
		{
			Rect(P, Base.x - 9.0f, Base.y - 34.0f, 18.0f, 32.0f, Rgb(248, 236, 214), Rgb(210, 190, 160));
			for(int i = 0; i < 12; i++)
			{
				const float A0 = pi + pi * i / 12.0f, A1 = pi + pi * (i + 1) / 12.0f;
				const vec2 C = Base + vec2(0.0f, -30.0f);
				Triangle(P, C, C + vec2(std::cos(A0) * 34.0f, std::sin(A0) * 28.0f), C + vec2(std::cos(A1) * 34.0f, std::sin(A1) * 28.0f), Rgb(214, 40, 48));
			}
			P.Disc(Base + vec2(-15.0f, -40.0f), 5.0f, Rgb(250, 248, 244));
			P.Disc(Base + vec2(4.0f, -50.0f), 4.0f, Rgb(250, 248, 244));
			P.Disc(Base + vec2(18.0f, -38.0f), 3.4f, Rgb(250, 248, 244));
		}
	}
	// the beating heart over a happy pet
	template<typename TPainter>
	void Heart(TPainter &P, vec2 C, float Scale, float Alpha, float Time)
	{
		const float S = Scale * (1.0f + 0.07f * std::max(0.0f, std::sin(Time * 5.0f)));
		const ColorRGBA Red = Rgb(232, 44, 84, Alpha), Deep = Rgb(178, 20, 66, Alpha);
		P.Disc(C + vec2(-16.0f, -10.0f) * S, 20.0f * S, Red);
		P.Disc(C + vec2(16.0f, -10.0f) * S, 20.0f * S, Red);
		P.Quad(C + vec2(-33.0f, 0.0f) * S, C + vec2(33.0f, 0.0f) * S, C + vec2(0.0f, 36.0f) * S, C + vec2(0.0f, 36.0f) * S, Red, Red, Deep, Deep);
		P.Disc(C + vec2(-21.0f, -17.0f) * S, 6.0f * S, Rgb(255, 160, 180, Alpha));
	}

	// ---- shapes of the drawing tool: pulled from the point where the key went down to the cursor ----
	enum
	{
		PAINT_PENCIL = 0,
		PAINT_LINE,
		PAINT_CIRCLE,
		PAINT_SQUARE,
		PAINT_TRIANGLE,
		PAINT_HOOK,
		PAINT_KOLOBOK,
		PAINT_CAT,
		PAINT_DOG,
		PAINT_POOP,
		PAINT_TOILET,
		NUM_PAINT_TOOLS,
	};

	// a thick line with round ends
	template<typename TPainter>
	void Stroke(TPainter &P, vec2 From, vec2 To, float Width, ColorRGBA Color)
	{
		P.Disc(From, Width * 0.5f, Color);
		P.Disc(To, Width * 0.5f, Color);
		Line(P, From, To, Width, Width, Color, Color);
	}

	// Width is the thickness of the outlines. Everything is drawn with lines, stretched over the pulled box.
	template<typename TPainter>
	void PaintShape(TPainter &P, int Tool, vec2 From, vec2 To, ColorRGBA Color, float Width, float Time)
	{
		const vec2 Mid = (From + To) * 0.5f;
		const vec2 Half(std::fabs(To.x - From.x) * 0.5f, std::fabs(To.y - From.y) * 0.5f);
		if(Tool == PAINT_LINE)
			Stroke(P, From, To, Width, Color);
		else if(Tool == PAINT_CIRCLE)
		{
			constexpr int PARTS = 48;
			vec2 Last = Mid + vec2(Half.x, 0.0f);
			for(int i = 1; i <= PARTS; i++)
			{
				const float A = 2.0f * pi * i / PARTS;
				const vec2 Next = Mid + vec2(std::cos(A) * Half.x, std::sin(A) * Half.y);
				Stroke(P, Last, Next, Width, Color);
				Last = Next;
			}
		}
		else if(Tool == PAINT_SQUARE)
		{
			Stroke(P, From, vec2(To.x, From.y), Width, Color);
			Stroke(P, vec2(To.x, From.y), To, Width, Color);
			Stroke(P, To, vec2(From.x, To.y), Width, Color);
			Stroke(P, vec2(From.x, To.y), From, Width, Color);
		}
		else if(Tool == PAINT_TRIANGLE)
		{
			// the tip is at the side the pull started from
			const vec2 Tip(Mid.x, From.y), Left(From.x, To.y), Right(To.x, To.y);
			Stroke(P, Tip, Left, Width, Color);
			Stroke(P, Left, Right, Width, Color);
			Stroke(P, Right, Tip, Width, Color);
		}
		else if(Tool == PAINT_HOOK)
		{
			// a rope from the start to the claw at the end, all of it drawn with the same line
			const float Length = distance(From, To);
			if(Length < 1.0f)
				return;
			const vec2 Dir = (To - From) / Length;
			const vec2 Side(-Dir.y, Dir.x);
			const float Claw = std::clamp(Length * 0.16f, Width * 3.0f, Width * 14.0f);
			Stroke(P, From, To, Width, Color);
			for(int i = -1; i <= 1; i += 2)
			{
				const vec2 Elbow = To + Dir * Claw * 0.35f + Side * (Claw * 0.75f * i);
				const vec2 End = To + Dir * Claw * 1.25f + Side * (Claw * 0.45f * i);
				Stroke(P, To, Elbow, Width, Color);
				Stroke(P, Elbow, End, Width, Color);
			}
		}
		else if(Tool > PAINT_HOOK && Tool < NUM_PAINT_TOOLS)
		{
			// line drawings in the pulled box: -1 to 1 in both directions, they look to the side of the pull
			const float Facing = To.x < From.x ? -1.0f : 1.0f;
			const auto At = [&](float u, float v) { return Mid + vec2(u * Half.x * Facing, v * Half.y); };
			const auto Path = [&](std::initializer_list<vec2> Points) {
				const vec2 *pLast = nullptr;
				for(const vec2 &Point : Points)
				{
					if(pLast)
						Stroke(P, At(pLast->x, pLast->y), At(Point.x, Point.y), Width, Color);
					pLast = &Point;
				}
			};
			// part of an ellipse, the angles in turns: 0 is right, a quarter is down
			const auto Arc = [&](float u, float v, float Ru, float Rv, float Start = 0.0f, float End = 1.0f) {
				const int Parts = std::max(6, (int)(40.0f * (End - Start)));
				vec2 Last(0.0f, 0.0f);
				for(int i = 0; i <= Parts; i++)
				{
					const float Angle = 2.0f * pi * (Start + (End - Start) * i / Parts);
					const vec2 Next = At(u + std::cos(Angle) * Ru, v + std::sin(Angle) * Rv);
					if(i > 0)
						Stroke(P, Last, Next, Width, Color);
					Last = Next;
				}
			};
			if(Tool == PAINT_KOLOBOK)
			{
				Arc(0.0f, 0.0f, 1.0f, 1.0f);
				Arc(-0.32f, -0.24f, 0.1f, 0.18f);
				Arc(0.32f, -0.24f, 0.1f, 0.18f);
				Arc(0.0f, 0.12f, 0.52f, 0.46f, 0.07f, 0.43f);
			}
			else if(Tool == PAINT_CAT)
			{
				// head with ears, eyes, nose and whiskers
				Arc(0.42f, -0.3f, 0.42f, 0.38f);
				Path({{0.08f, -0.52f}, {0.14f, -1.0f}, {0.34f, -0.67f}});
				Path({{0.5f, -0.67f}, {0.72f, -1.0f}, {0.77f, -0.52f}});
				Arc(0.28f, -0.36f, 0.035f, 0.07f);
				Arc(0.56f, -0.36f, 0.035f, 0.07f);
				Path({{0.37f, -0.2f}, {0.47f, -0.2f}, {0.42f, -0.13f}, {0.37f, -0.2f}});
				Path({{0.58f, -0.16f}, {0.98f, -0.24f}});
				Path({{0.58f, -0.08f}, {0.96f, -0.02f}});
				Path({{0.26f, -0.16f}, {-0.1f, -0.24f}});
				// body, legs and the tail which curls up
				Arc(-0.15f, 0.36f, 0.56f, 0.42f);
				Path({{-0.48f, 0.7f}, {-0.48f, 1.0f}, {-0.32f, 1.0f}});
				Path({{0.14f, 0.71f}, {0.14f, 1.0f}, {0.3f, 1.0f}});
				Path({{-0.7f, 0.3f}, {-0.92f, 0.12f}, {-0.98f, -0.2f}, {-0.88f, -0.48f}, {-0.72f, -0.52f}});
			}
			else if(Tool == PAINT_DOG)
			{
				// head with muzzle and a hanging ear
				Arc(0.45f, -0.4f, 0.36f, 0.36f, 0.12f, 0.95f);
				Path({{0.78f, -0.51f}, {1.0f, -0.44f}, {1.0f, -0.2f}, {0.72f, -0.15f}});
				Arc(0.97f, -0.42f, 0.05f, 0.07f);
				Arc(0.56f, -0.5f, 0.035f, 0.07f);
				Arc(0.2f, -0.36f, 0.14f, 0.34f);
				// body with four legs and a tail
				Path({{0.6f, -0.07f}, {0.55f, 0.55f}, {0.55f, 1.0f}, {0.36f, 1.0f}, {0.36f, 0.55f}, {-0.36f, 0.55f}, {-0.36f, 1.0f}, {-0.55f, 1.0f}, {-0.55f, 0.55f}, {-0.72f, 0.3f}, {-0.68f, 0.05f}, {0.26f, -0.02f}});
				Path({{-0.69f, 0.08f}, {-0.96f, -0.42f}});
			}
			else if(Tool == PAINT_POOP)
			{
				// three rolls on top of each other with a curled tip
				Arc(0.0f, 0.7f, 1.0f, 0.3f);
				Arc(-0.66f, 0.34f, 0.12f, 0.2f, 0.25f, 0.75f);
				Arc(0.66f, 0.34f, 0.12f, 0.2f, 0.75f, 1.25f);
				Path({{-0.66f, 0.14f}, {0.66f, 0.14f}});
				Arc(-0.42f, -0.14f, 0.12f, 0.22f, 0.25f, 0.75f);
				Arc(0.42f, -0.14f, 0.12f, 0.22f, 0.75f, 1.25f);
				Path({{-0.42f, -0.36f}, {0.42f, -0.36f}});
				Path({{-0.34f, -0.36f}, {-0.2f, -0.62f}, {0.08f, -0.72f}, {0.02f, -1.0f}, {0.3f, -0.78f}, {0.34f, -0.36f}});
				Arc(-0.24f, -0.11f, 0.08f, 0.13f);
				Arc(0.24f, -0.11f, 0.08f, 0.13f);
				Arc(0.0f, 0.24f, 0.3f, 0.2f, 0.08f, 0.42f);
			}
			else
			{
				// tank with its button, the seat, the bowl and its foot
				Path({{-0.92f, -1.0f}, {-0.36f, -1.0f}, {-0.36f, 0.0f}, {-0.92f, 0.0f}, {-0.92f, -1.0f}});
				Path({{-0.72f, -0.82f}, {-0.56f, -0.82f}});
				Arc(0.22f, 0.08f, 0.72f, 0.12f);
				Arc(0.22f, 0.12f, 0.7f, 0.52f, 0.02f, 0.48f);
				Path({{-0.02f, 0.62f}, {-0.2f, 1.0f}, {0.62f, 1.0f}, {0.44f, 0.62f}});
				Path({{-0.66f, 0.0f}, {-0.66f, 0.2f}, {-0.47f, 0.2f}});
			}
		}
	}
}

#endif
