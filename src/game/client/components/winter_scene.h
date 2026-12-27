#ifndef GAME_CLIENT_COMPONENTS_WINTER_SCENE_H
#define GAME_CLIENT_COMPONENTS_WINTER_SCENE_H

#include "fx_shapes.h"

// The winter night which can be shown behind the map: sky, stars, snow and little islands of snow with ten
// different scenes on them. Everything is drawn through the same painter as the effects, nothing allocates.
namespace WinterScene
{
	using FxShapes::Dir;
	using FxShapes::Hash;
	using FxShapes::Line;
	using FxShapes::Rgb;
	using FxShapes::Solid;

	constexpr int NUM_SCENES = 10;
	// the size of one part of the world which holds one scene
	constexpr float CELL_W = 620.0f;
	constexpr float CELL_H = 430.0f;

	// which scene a part shows, neighbours never show the same one
	inline int SceneOf(int X, int Y)
	{
		const int Value = (X * 3 + Y * 4) % NUM_SCENES;
		return Value < 0 ? Value + NUM_SCENES : Value;
	}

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
	void Window(TPainter &P, float X, float Y, float W, float H)
	{
		P.Additive(true);
		P.Glow(vec2(X + W / 2.0f, Y + H / 2.0f), W * 3.2f, Rgb(255, 180, 70, 0.35f));
		P.Additive(false);
		Rect(P, X, Y, W, H, Rgb(255, 222, 130), Rgb(250, 164, 60));
		Rect(P, X + W / 2.0f - 0.8f, Y, 1.6f, H, Rgb(90, 56, 48), Rgb(90, 56, 48));
		Rect(P, X, Y + H / 2.0f - 0.8f, W, 1.6f, Rgb(90, 56, 48), Rgb(90, 56, 48));
	}

	// a house with a snowy roof, Base is the middle of its floor
	template<typename TPainter>
	void House(TPainter &P, vec2 Base, float W, float H, ColorRGBA Wall, float Time, bool Smoke)
	{
		Rect(P, Base.x - W / 2.0f, Base.y - H, W, H, Wall, FxShapes::MixColor(Wall, Rgb(20, 20, 40), 0.35f));
		const vec2 Ridge(Base.x, Base.y - H - W * 0.4f);
		Rect(P, Base.x + W * 0.2f, Base.y - H - W * 0.34f, W * 0.12f, W * 0.3f, Rgb(92, 60, 66), Rgb(92, 60, 66));
		Triangle(P, Ridge, vec2(Base.x - W * 0.62f, Base.y - H + 4.0f), vec2(Base.x + W * 0.62f, Base.y - H + 4.0f), Rgb(232, 240, 255));
		Triangle(P, Ridge + vec2(0.0f, W * 0.14f), vec2(Base.x - W * 0.45f, Base.y - H + 4.0f), vec2(Base.x + W * 0.45f, Base.y - H + 4.0f), FxShapes::MixColor(Wall, Rgb(20, 20, 40), 0.15f));
		Rect(P, Base.x - W * 0.09f, Base.y - H * 0.55f, W * 0.18f, H * 0.55f, Rgb(92, 52, 40), Rgb(64, 36, 30));
		Window(P, Base.x - W * 0.37f, Base.y - H * 0.75f, W * 0.18f, W * 0.18f);
		Window(P, Base.x + W * 0.19f, Base.y - H * 0.75f, W * 0.18f, W * 0.18f);
		if(!Smoke)
			return;
		for(int i = 0; i < 4; i++)
		{
			const float Age = FxShapes::Frac(Time * 0.18f + i * 0.25f);
			P.Disc(vec2(Base.x + W * 0.26f + std::sin(Age * 5.0f + i) * 6.0f + Age * 16.0f, Base.y - H - W * 0.36f - Age * 52.0f), 3.0f + Age * 8.0f, Rgb(196, 204, 228, 0.45f * (1.0f - Age)));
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

	// one of the ten scenes, G is the middle of the ground it stands on
	template<typename TPainter>
	void Scene(TPainter &P, int Type, vec2 G, float Time, int Seed)
	{
		const ColorRGBA Red = Rgb(196, 52, 66), Gold = Rgb(255, 204, 80), Blue = Rgb(66, 110, 200), Green = Rgb(52, 150, 100);
		if(Type == 4)
		{
			// mountains with snow caps
			static const float s_aaPeaks[3][3] = {{-90.0f, 150.0f, 100.0f}, {80.0f, 120.0f, 90.0f}, {0.0f, 205.0f, 125.0f}};
			for(int i = 0; i < 3; i++)
			{
				const vec2 Top(G.x + s_aaPeaks[i][0], G.y - s_aaPeaks[i][1]);
				const float Half = s_aaPeaks[i][2];
				Triangle(P, Top, vec2(Top.x - Half, G.y + 8.0f), vec2(Top.x + Half, G.y + 8.0f), Rgb(58 + i * 8, 70 + i * 9, 124 + i * 10));
				Triangle(P, Top, vec2(Top.x - Half * 0.34f, Top.y + s_aaPeaks[i][1] * 0.34f), vec2(Top.x + Half * 0.34f, Top.y + s_aaPeaks[i][1] * 0.34f), Rgb(226, 236, 255));
				Triangle(P, vec2(Top.x - Half * 0.3f, Top.y + s_aaPeaks[i][1] * 0.3f), vec2(Top.x - Half * 0.14f, Top.y + s_aaPeaks[i][1] * 0.45f), vec2(Top.x, Top.y + s_aaPeaks[i][1] * 0.3f), Rgb(226, 236, 255));
			}
			Mound(P, G, 190.0f);
			Pine(P, G + vec2(-130.0f, 6.0f), 48.0f);
			Pine(P, G + vec2(118.0f, 4.0f), 62.0f);
			return;
		}

		Mound(P, G, 180.0f);
		if(Type == 0)
		{
			static const float s_aaPines[6][2] = {{-132.0f, 62.0f}, {-92.0f, 104.0f}, {-40.0f, 76.0f}, {14.0f, 132.0f}, {76.0f, 88.0f}, {128.0f, 58.0f}};
			for(int i = 0; i < 6; i++)
				Pine(P, G + vec2(s_aaPines[i][0], 4.0f), s_aaPines[i][1] * (0.85f + 0.3f * Hash(Seed, i)));
		}
		else if(Type == 1)
		{
			Pine(P, G + vec2(-112.0f, 4.0f), 98.0f);
			House(P, G + vec2(6.0f, 4.0f), 112.0f, 64.0f, Rgb(128, 76, 80), Time, true);
			Pine(P, G + vec2(104.0f, 4.0f), 70.0f);
		}
		else if(Type == 2)
		{
			Pine(P, G + vec2(-118.0f, 4.0f), 82.0f);
			Snowman(P, G + vec2(-20.0f, 2.0f), 1.15f, Red);
			Snowman(P, G + vec2(66.0f, 2.0f), 0.7f, Green);
			Pine(P, G + vec2(132.0f, 4.0f), 56.0f);
		}
		else if(Type == 3)
		{
			// the decorated tree with a star, lamps and gifts
			const vec2 Base = G + vec2(0.0f, 4.0f);
			Pine(P, Base, 178.0f);
			for(int i = 0; i < 16; i++)
			{
				const float Up = 0.16f + 0.68f * i / 15.0f;
				const vec2 Pos = Base + vec2(std::sin(i * 2.4f) * 46.0f * (1.0f - Up), -178.0f * Up);
				const ColorRGBA Color = FxShapes::FestiveColor(i);
				const float Shine = 0.55f + 0.45f * std::sin(Time * 3.0f + i * 1.7f);
				P.Additive(true);
				P.Glow(Pos, 22.0f * Shine, Solid(Color, 0.6f * Shine));
				P.Additive(false);
				P.Disc(Pos, 2.8f, Color);
			}
			const vec2 Top = Base + vec2(0.0f, -178.0f * 1.04f);
			P.Additive(true);
			P.Glow(Top, 54.0f, Rgb(255, 214, 110, 0.7f));
			P.Star(Top, 30.0f + 3.0f * std::sin(Time * 2.0f), 0.0f, Rgb(255, 236, 170));
			P.Additive(false);
			Gift(P, G + vec2(-70.0f, 4.0f), 30.0f, Red, Gold);
			Gift(P, G + vec2(62.0f, 4.0f), 24.0f, Blue, Rgb(240, 244, 255));
			Gift(P, G + vec2(92.0f, 4.0f), 18.0f, Green, Red);
		}
		else if(Type == 5)
		{
			// an igloo
			const vec2 C = G + vec2(-14.0f, 3.0f);
			constexpr int PARTS = 14;
			for(int i = 0; i < PARTS; i++)
				Triangle(P, C, C + Dir(pi + pi * i / PARTS) * 62.0f, C + Dir(pi + pi * (i + 1) / PARTS) * 62.0f, Rgb(208, 224, 250));
			for(int Row = 1; Row <= 2; Row++)
			{
				const float R = 62.0f * Row / 3.0f + 8.0f;
				for(int i = 0; i < PARTS; i++)
					Line(P, C + Dir(pi + pi * i / PARTS) * R, C + Dir(pi + pi * (i + 1) / PARTS) * R, 1.6f, 1.6f, Rgb(140, 166, 214), Rgb(140, 166, 214));
			}
			for(int i = 1; i < 7; i++)
				Line(P, C + Dir(pi + pi * i / 7.0f) * 28.0f, C + Dir(pi + pi * i / 7.0f) * 62.0f, 1.4f, 1.4f, Rgb(140, 166, 214), Rgb(140, 166, 214));
			for(int i = 0; i < PARTS; i++)
				Triangle(P, C + vec2(52.0f, 0.0f), C + vec2(52.0f, 0.0f) + Dir(pi + pi * i / PARTS) * 24.0f, C + vec2(52.0f, 0.0f) + Dir(pi + pi * (i + 1) / PARTS) * 24.0f, Rgb(46, 56, 96));
			Pine(P, G + vec2(-124.0f, 4.0f), 90.0f);
			Pine(P, G + vec2(122.0f, 4.0f), 74.0f);
		}
		else if(Type == 6)
		{
			// lanterns and a bench
			for(int Side = -1; Side <= 1; Side += 2)
			{
				const vec2 Foot = G + vec2(Side * 92.0f, 3.0f);
				Line(P, Foot, Foot + vec2(0.0f, -96.0f), 5.0f, 3.6f, Rgb(46, 52, 82), Rgb(46, 52, 82));
				P.Additive(true);
				P.Glow(Foot + vec2(0.0f, -104.0f), 132.0f, Rgb(255, 188, 90, 0.42f + 0.04f * std::sin(Time * 5.0f + Side)));
				P.Additive(false);
				P.Disc(Foot + vec2(0.0f, -104.0f), 8.0f, Rgb(255, 224, 140));
				Triangle(P, Foot + vec2(0.0f, -120.0f), Foot + vec2(-11.0f, -109.0f), Foot + vec2(11.0f, -109.0f), Rgb(46, 52, 82));
			}
			Rect(P, G.x - 34.0f, G.y - 24.0f, 68.0f, 6.0f, Rgb(128, 86, 62), Rgb(100, 66, 50));
			Rect(P, G.x - 34.0f, G.y - 42.0f, 68.0f, 6.0f, Rgb(128, 86, 62), Rgb(100, 66, 50));
			Rect(P, G.x - 28.0f, G.y - 42.0f, 4.0f, 46.0f, Rgb(46, 52, 82), Rgb(46, 52, 82));
			Rect(P, G.x + 24.0f, G.y - 42.0f, 4.0f, 46.0f, Rgb(46, 52, 82), Rgb(46, 52, 82));
			Rect(P, G.x - 36.0f, G.y - 46.0f, 72.0f, 4.0f, Rgb(236, 244, 255), Rgb(236, 244, 255));
		}
		else if(Type == 7)
		{
			// a sled full of gifts
			const vec2 C = G + vec2(0.0f, -4.0f);
			Line(P, C + vec2(-78.0f, 0.0f), C + vec2(62.0f, 0.0f), 4.0f, 4.0f, Gold, Gold);
			Line(P, C + vec2(62.0f, 0.0f), C + vec2(84.0f, -20.0f), 4.0f, 3.0f, Gold, Gold);
			Line(P, C + vec2(-52.0f, 0.0f), C + vec2(-48.0f, -16.0f), 3.0f, 3.0f, Gold, Gold);
			Line(P, C + vec2(36.0f, 0.0f), C + vec2(40.0f, -16.0f), 3.0f, 3.0f, Gold, Gold);
			Gift(P, C + vec2(-42.0f, -24.0f), 32.0f, Blue, Gold);
			Gift(P, C + vec2(-6.0f, -24.0f), 40.0f, Green, Rgb(240, 244, 255));
			Gift(P, C + vec2(32.0f, -24.0f), 28.0f, Rgb(150, 74, 180), Gold);
			Rect(P, C.x - 66.0f, C.y - 26.0f, 124.0f, 11.0f, Red, Rgb(130, 30, 48));
			Pine(P, G + vec2(-132.0f, 4.0f), 78.0f);
			Pine(P, G + vec2(134.0f, 4.0f), 60.0f);
		}
		else if(Type == 8)
		{
			// a clock tower between small houses
			House(P, G + vec2(-92.0f, 4.0f), 68.0f, 42.0f, Rgb(72, 92, 138), Time, false);
			Rect(P, G.x - 24.0f, G.y - 140.0f, 48.0f, 144.0f, Rgb(122, 98, 130), Rgb(70, 56, 90));
			Triangle(P, G + vec2(0.0f, -196.0f), G + vec2(-32.0f, -138.0f), G + vec2(32.0f, -138.0f), Rgb(228, 238, 255));
			P.Disc(G + vec2(0.0f, -114.0f), 16.0f, Rgb(255, 232, 170));
			Line(P, G + vec2(0.0f, -114.0f), G + vec2(0.0f, -126.0f), 2.2f, 1.4f, Rgb(50, 40, 60), Rgb(50, 40, 60));
			Line(P, G + vec2(0.0f, -114.0f), G + vec2(9.0f, -114.0f), 2.2f, 1.4f, Rgb(50, 40, 60), Rgb(50, 40, 60));
			Window(P, G.x - 9.0f, G.y - 82.0f, 18.0f, 22.0f);
			Window(P, G.x - 9.0f, G.y - 46.0f, 18.0f, 22.0f);
			House(P, G + vec2(92.0f, 4.0f), 76.0f, 48.0f, Rgb(70, 118, 104), Time, true);
		}
		else
		{
			// a reindeer with a shining nose
			const vec2 C = G + vec2(-6.0f, -44.0f);
			const ColorRGBA Fur = Rgb(146, 100, 72), Dark = Rgb(102, 68, 52);
			for(int i = 0; i < 4; i++)
				Line(P, C + vec2(-24.0f + i * 15.0f, 6.0f), C + vec2(-27.0f + i * 15.0f + (i % 2) * 5.0f, 46.0f), 6.0f, 3.5f, Dark, Dark);
			Line(P, C + vec2(-24.0f, 0.0f), C + vec2(22.0f, 0.0f), 26.0f, 26.0f, Fur, Fur);
			P.Disc(C + vec2(-24.0f, 0.0f), 13.0f, Fur);
			P.Disc(C + vec2(22.0f, 0.0f), 13.0f, Fur);
			Line(P, C + vec2(22.0f, -2.0f), C + vec2(40.0f, -34.0f), 15.0f, 10.0f, Fur, Fur);
			P.Disc(C + vec2(44.0f, -36.0f), 11.0f, Fur);
			P.Disc(C + vec2(47.0f, -39.0f), 1.8f, Rgb(24, 20, 30));
			P.Additive(true);
			P.Glow(C + vec2(56.0f, -33.0f), 26.0f, Rgb(255, 60, 60, 0.7f));
			P.Additive(false);
			P.Disc(C + vec2(55.0f, -33.0f), 3.6f, Rgb(255, 72, 72));
			for(int Side = -1; Side <= 1; Side += 2)
			{
				const vec2 Root = C + vec2(42.0f + Side * 5.0f, -46.0f);
				const vec2 Tip = Root + vec2(Side * 14.0f, -24.0f);
				Line(P, Root, Tip, 3.4f, 1.8f, Rgb(220, 196, 160), Rgb(220, 196, 160));
				Line(P, Root + (Tip - Root) * 0.5f, Root + (Tip - Root) * 0.5f + vec2(Side * 12.0f, -3.0f), 2.4f, 1.2f, Rgb(220, 196, 160), Rgb(220, 196, 160));
			}
			Pine(P, G + vec2(-126.0f, 4.0f), 118.0f);
			Pine(P, G + vec2(122.0f, 4.0f), 66.0f);
		}
	}

	// ---------------------------------------------------------------- hats and the scarf of the tee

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

	// the sky with the moon over the whole view
	template<typename TPainter>
	void Sky(TPainter &P, vec2 TopLeft, vec2 BottomRight)
	{
		const vec2 Size = BottomRight - TopLeft;
		Rect(P, TopLeft.x, TopLeft.y, Size.x, Size.y * 0.6f, Rgb(10, 14, 38), Rgb(30, 34, 76));
		Rect(P, TopLeft.x, TopLeft.y + Size.y * 0.6f, Size.x, Size.y * 0.4f, Rgb(30, 34, 76), Rgb(62, 54, 108));
		const vec2 Moon = TopLeft + vec2(Size.x * 0.84f, Size.y * 0.16f);
		const float R = Size.y * 0.05f;
		P.Additive(true);
		P.Glow(Moon, R * 8.0f, Rgb(160, 180, 255, 0.28f));
		P.Additive(false);
		P.Disc(Moon, R, Rgb(232, 238, 255));
		P.Disc(Moon + vec2(-R * 0.3f, -R * 0.2f), R * 0.22f, Rgb(204, 214, 244));
		P.Disc(Moon + vec2(R * 0.34f, R * 0.3f), R * 0.15f, Rgb(204, 214, 244));
		P.Disc(Moon + vec2(R * 0.1f, -R * 0.52f), R * 0.1f, Rgb(204, 214, 244));
	}

	// stars and far snow, both only depend on the place in the world and on the time
	template<typename TPainter>
	void Stars(TPainter &P, vec2 TopLeft, vec2 BottomRight, float Time)
	{
		constexpr float CELL = 150.0f;
		const int FirstX = (int)std::floor(TopLeft.x / CELL), LastX = (int)std::floor(BottomRight.x / CELL);
		const int FirstY = (int)std::floor(TopLeft.y / CELL), LastY = (int)std::floor(BottomRight.y / CELL);
		if((LastX - FirstX + 1) * (LastY - FirstY + 1) > 600)
			return;
		for(int y = FirstY; y <= LastY; y++)
		{
			for(int x = FirstX; x <= LastX; x++)
			{
				const int Cell = x * 7121 + y * 331;
				const vec2 Pos((x + Hash(Cell, 1)) * CELL, (y + Hash(Cell, 2)) * CELL);
				const float Twinkle = 0.5f + 0.5f * std::sin(Time * (0.6f + Hash(Cell, 3)) + Cell);
				if(Hash(Cell, 4) > 0.86f)
				{
					P.Additive(true);
					P.Star(Pos, 7.0f + 6.0f * Twinkle, 0.0f, Rgb(210, 222, 255, 0.4f + 0.5f * Twinkle));
					P.Additive(false);
				}
				else
					P.Disc(Pos, 0.7f + 1.1f * Hash(Cell, 5), Rgb(210, 222, 255, 0.35f + 0.4f * Twinkle));
			}
		}
	}

	template<typename TPainter>
	void Snow(TPainter &P, vec2 TopLeft, vec2 BottomRight, float Time)
	{
		constexpr float CELL = 120.0f;
		const float Fall = Time * 22.0f, Drift = Time * 7.0f;
		const int FirstX = (int)std::floor((TopLeft.x - Drift) / CELL) - 1, LastX = (int)std::floor((BottomRight.x - Drift) / CELL) + 1;
		const int FirstY = (int)std::floor((TopLeft.y - Fall) / CELL), LastY = (int)std::floor((BottomRight.y - Fall) / CELL);
		if((LastX - FirstX + 1) * (LastY - FirstY + 1) > 700)
			return;
		for(int y = FirstY; y <= LastY; y++)
		{
			for(int x = FirstX; x <= LastX; x++)
			{
				const int Cell = x * 911 + y * 6151;
				const vec2 Pos((x + Hash(Cell, 1)) * CELL + Drift + std::sin(Time * 0.8f + Cell) * 9.0f, (y + Hash(Cell, 2)) * CELL + Fall);
				P.Disc(Pos, 0.9f + 1.5f * Hash(Cell, 3), Rgb(225, 236, 255, 0.3f + 0.35f * Hash(Cell, 4)));
			}
		}
	}

	// the islands with the scenes
	template<typename TPainter>
	void Islands(TPainter &P, vec2 TopLeft, vec2 BottomRight, float Time)
	{
		const int FirstX = (int)std::floor(TopLeft.x / CELL_W) - 1, LastX = (int)std::floor(BottomRight.x / CELL_W) + 1;
		const int FirstY = (int)std::floor(TopLeft.y / CELL_H) - 1, LastY = (int)std::floor(BottomRight.y / CELL_H) + 1;
		// very far zoomed out there would be too many
		if((LastX - FirstX + 1) * (LastY - FirstY + 1) > 120)
			return;
		for(int y = FirstY; y <= LastY; y++)
		{
			for(int x = FirstX; x <= LastX; x++)
			{
				const int Seed = x * 5779 + y * 13007;
				// every second row is shifted, so there is no grid to be seen
				const float Shift = (y & 1) ? CELL_W * 0.5f : 0.0f;
				const vec2 Ground((x + 0.5f) * CELL_W + Shift + (Hash(Seed, 1) - 0.5f) * 150.0f, (y + 0.62f) * CELL_H + (Hash(Seed, 2) - 0.5f) * 90.0f);
				if(Ground.x + 220.0f < TopLeft.x || Ground.x - 220.0f > BottomRight.x || Ground.y + 70.0f < TopLeft.y || Ground.y - 220.0f > BottomRight.y)
					continue;
				Scene(P, SceneOf(x, y), Ground, Time, Seed);
			}
		}
	}
}

#endif
