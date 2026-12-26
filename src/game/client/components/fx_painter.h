#ifndef GAME_CLIENT_COMPONENTS_FX_PAINTER_H
#define GAME_CLIENT_COMPONENTS_FX_PAINTER_H

#include <base/color.h>
#include <base/vmath.h>

#include <engine/graphics.h>

#include <algorithm>

// Draws the shapes of fx_shapes.h with the graphics of the game. Quads which use the same texture and
// blending are collected in one batch. Call Finish when done.
class CFxPainter
{
	enum class EMode
	{
		NONE,
		PLAIN,
		GLOW,
		STAR,
	};

	IGraphics *m_pGraphics;
	IGraphics::CTextureHandle m_GlowTexture;
	IGraphics::CTextureHandle m_StarTexture;
	EMode m_Mode = EMode::NONE;
	bool m_Additive = false;

	void Flush()
	{
		if(m_Mode == EMode::NONE)
			return;
		m_pGraphics->QuadsEnd();
		m_Mode = EMode::NONE;
	}

	void Use(EMode Mode)
	{
		if(m_Mode == Mode)
			return;
		Flush();
		if(Mode == EMode::PLAIN)
			m_pGraphics->TextureClear();
		else
			m_pGraphics->TextureSet(Mode == EMode::GLOW ? m_GlowTexture : m_StarTexture);
		m_pGraphics->QuadsBegin();
		m_Mode = Mode;
	}

	void Sprite(EMode Mode, vec2 Center, float Size, float Angle, ColorRGBA Color)
	{
		if(Size <= 0.0f || Color.a <= 0.0f)
			return;
		Use(Mode);
		m_pGraphics->SetColor(Color.r, Color.g, Color.b, Color.a);
		m_pGraphics->QuadsSetRotation(Angle);
		IGraphics::CQuadItem Quad(Center.x, Center.y, Size, Size);
		m_pGraphics->QuadsDraw(&Quad, 1);
		m_pGraphics->QuadsSetRotation(0.0f);
	}

public:
	CFxPainter(IGraphics *pGraphics, IGraphics::CTextureHandle GlowTexture, IGraphics::CTextureHandle StarTexture) :
		m_pGraphics(pGraphics), m_GlowTexture(GlowTexture), m_StarTexture(StarTexture)
	{
		m_pGraphics->BlendNormal();
	}

	void Additive(bool Enable)
	{
		if(Enable == m_Additive)
			return;
		Flush();
		if(Enable)
			m_pGraphics->BlendAdditive();
		else
			m_pGraphics->BlendNormal();
		m_Additive = Enable;
	}

	void Glow(vec2 Center, float Size, ColorRGBA Color) { Sprite(EMode::GLOW, Center, Size, 0.0f, Color); }
	// the rays of the sparkle are thin, so it is drawn larger than the shape asks for
	void Star(vec2 Center, float Size, float Angle, ColorRGBA Color) { Sprite(EMode::STAR, Center, Size * 1.7f, Angle, Color); }

	void Disc(vec2 Center, float Radius, ColorRGBA Color)
	{
		Use(EMode::PLAIN);
		m_pGraphics->SetColor(Color.r, Color.g, Color.b, Color.a);
		m_pGraphics->DrawCircle(Center.x, Center.y, std::max(0.5f, Radius), 14);
	}

	void Quad(vec2 TopLeft, vec2 TopRight, vec2 BottomLeft, vec2 BottomRight, ColorRGBA C0, ColorRGBA C1, ColorRGBA C2, ColorRGBA C3)
	{
		Use(EMode::PLAIN);
		// the colors of a freeform quad are given clockwise, its corners are not
		m_pGraphics->SetColor4(C0, C1, C3, C2);
		const IGraphics::CFreeformItem Item(TopLeft.x, TopLeft.y, TopRight.x, TopRight.y, BottomLeft.x, BottomLeft.y, BottomRight.x, BottomRight.y);
		m_pGraphics->QuadsDrawFreeform(&Item, 1);
	}

	void Finish()
	{
		Flush();
		Additive(false);
		m_pGraphics->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
	}
};

#endif
