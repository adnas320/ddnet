#include "paint.h"

#include "fx_painter.h"
#include "holiday_shapes.h"

#include <engine/client.h>
#include <engine/graphics.h>
#include <engine/shared/config.h>

#include <game/client/gameclient.h>

#include <algorithm>
#include <cmath>

static constexpr size_t MAX_POINTS = 30000;

void CPaint::ConKeyPaint(IConsole::IResult *pResult, void *pUserData)
{
	CPaint *pSelf = (CPaint *)pUserData;
	pSelf->m_Active = pResult->GetInteger(0) != 0 && g_Config.m_ClPaintEnabled;
}

void CPaint::ConPaintClear(IConsole::IResult *pResult, void *pUserData)
{
	((CPaint *)pUserData)->Clear();
}

void CPaint::ConPaintUndo(IConsole::IResult *pResult, void *pUserData)
{
	((CPaint *)pUserData)->Undo();
}

void CPaint::OnConsoleInit()
{
	Console()->Register("+paint", "", CFGFLAG_CLIENT, ConKeyPaint, this, "Draw in the world while the key is held");
	Console()->Register("paint_clear", "", CFGFLAG_CLIENT, ConPaintClear, this, "Remove all drawings");
	Console()->Register("paint_undo", "", CFGFLAG_CLIENT, ConPaintUndo, this, "Remove the last drawing");
}

void CPaint::OnReset()
{
	m_Active = false;
	Clear();
}

void CPaint::RecountPoints()
{
	m_NumPoints = 0;
	for(const CStroke &Stroke : m_vStrokes)
		m_NumPoints += Stroke.m_vPoints.size();
}

void CPaint::Clear()
{
	m_vStrokes.clear();
	m_vShapes.clear();
	m_Dragging = false;
	m_Drawing = false;
	m_NumPoints = 0;
}

void CPaint::Undo()
{
	const int Stroke = m_vStrokes.empty() ? -1 : m_vStrokes.back().m_Order;
	const int Shape = m_vShapes.empty() ? -1 : m_vShapes.back().m_Order;
	if(Shape > Stroke)
		m_vShapes.pop_back();
	else if(Stroke >= 0)
	{
		m_vStrokes.pop_back();
		m_Drawing = false;
		RecountPoints();
	}
}

void CPaint::SetKey(int Key)
{
	if(g_Config.m_ClPaintKey > 0)
		GameClient()->m_Binds.Bind(g_Config.m_ClPaintKey, "");
	g_Config.m_ClPaintKey = std::clamp(Key, 0, 1023);
	if(g_Config.m_ClPaintKey > 0)
		GameClient()->m_Binds.Bind(g_Config.m_ClPaintKey, "+paint");
}

void CPaint::OnRender()
{
	const int State = Client()->State();
	if(State != IClient::STATE_ONLINE && State != IClient::STATE_DEMOPLAYBACK)
		return;

	const double Now = Client()->LocalTime();
	const float Lifetime = (float)g_Config.m_ClPaintLifetime;

	// drawing with the cursor
	const int Tool = std::clamp(g_Config.m_ClPaintTool, 0, (int)HolidayShapes::NUM_PAINT_TOOLS - 1);
	ColorRGBA Chosen = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClPaintColor));
	Chosen.a = 1.0f;
	if(m_Active && Tool != HolidayShapes::PAINT_PENCIL)
	{
		// press to set the start, pull to the end, release to leave it there
		const vec2 Pos = GameClient()->m_Controls.m_aTargetPos[g_Config.m_ClDummy];
		m_Drawing = false;
		if(!m_Dragging)
		{
			m_Dragged.m_From = Pos;
			m_Dragged.m_Order = m_NextOrder++;
			m_Dragging = true;
		}
		m_Dragged.m_To = Pos;
		m_Dragged.m_Tool = Tool;
		m_Dragged.m_Width = (float)g_Config.m_ClPaintWidth;
		m_Dragged.m_Color = g_Config.m_ClPaintRainbow ? color_cast<ColorRGBA>(ColorHSLA(std::fmod(m_Dragged.m_Order * 0.17f, 1.0f), 1.0f, 0.6f)) : Chosen;
		m_Dragged.m_Created = Now;
	}
	else if(m_Active)
	{
		const vec2 Pos = GameClient()->m_Controls.m_aTargetPos[g_Config.m_ClDummy];
		const float Width = (float)g_Config.m_ClPaintWidth;
		if(!m_Drawing)
		{
			CStroke Stroke;
			Stroke.m_Width = Width;
			Stroke.m_LastChange = Now;
			Stroke.m_Order = m_NextOrder++;
			m_vStrokes.push_back(Stroke);
			m_Drawing = true;
		}
		CStroke &Stroke = m_vStrokes.back();
		if(Stroke.m_vPoints.empty() || distance(Stroke.m_vPoints.back(), Pos) >= std::max(2.0f, Width * 0.3f))
		{
			ColorRGBA Color = Chosen;
			if(g_Config.m_ClPaintRainbow)
				Color = color_cast<ColorRGBA>(ColorHSLA(std::fmod((float)Stroke.m_vPoints.size() * 0.012f + (float)Now * 0.2f, 1.0f), 1.0f, 0.6f));
			Color.a = 1.0f;
			Stroke.m_vPoints.push_back(Pos);
			Stroke.m_vColors.push_back(Color);
			Stroke.m_LastChange = Now;
			m_NumPoints++;
		}
	}
	else
	{
		m_Drawing = false;
	}

	// the pulled shape stays where the key was released
	if(m_Dragging && (!m_Active || Tool == HolidayShapes::PAINT_PENCIL))
	{
		if(distance(m_Dragged.m_From, m_Dragged.m_To) >= 6.0f)
		{
			if((int)m_vShapes.size() >= MAX_SHAPES)
				m_vShapes.erase(m_vShapes.begin());
			m_vShapes.push_back(m_Dragged);
		}
		m_Dragging = false;
	}

	// forget old drawings
	if(Lifetime > 0.0f)
	{
		const size_t Before = m_vStrokes.size();
		for(size_t i = 0; i < m_vStrokes.size();)
		{
			if(!(m_Drawing && i + 1 == m_vStrokes.size()) && Now - m_vStrokes[i].m_LastChange > Lifetime)
				m_vStrokes.erase(m_vStrokes.begin() + i);
			else
				i++;
		}
		if(Before != m_vStrokes.size())
			RecountPoints();
	}
	// too much: drop the oldest
	while(m_NumPoints > MAX_POINTS && m_vStrokes.size() > 1)
	{
		m_NumPoints -= m_vStrokes.front().m_vPoints.size();
		m_vStrokes.erase(m_vStrokes.begin());
	}
	RenderStrokes(Now, Lifetime);
	RenderShapes(Now, Lifetime);
}

void CPaint::RenderShapes(double Now, float Lifetime)
{
	if(Lifetime > 0.0f)
	{
		for(size_t i = 0; i < m_vShapes.size();)
		{
			if(Now - m_vShapes[i].m_Created > Lifetime)
				m_vShapes.erase(m_vShapes.begin() + i);
			else
				i++;
		}
	}
	if(m_vShapes.empty() && !m_Dragging)
		return;
	const CScreenRect View = Graphics()->GetScreen();
	const float Time = (float)std::fmod(Now, 10000.0);
	CFxPainter Painter(Graphics(), GameClient()->m_Visuals.GlowTexture(), GameClient()->m_Visuals.StarTexture());
	const auto Draw = [&](const CShape &Shape, float Fade) {
		// a picture reaches a bit outside of the box it was pulled to
		const float Reach = distance(Shape.m_From, Shape.m_To) + 100.0f;
		const vec2 Mid = (Shape.m_From + Shape.m_To) * 0.5f;
		if(Mid.x < View.m_TopLeft.x - Reach || Mid.x > View.m_BottomRight.x + Reach || Mid.y < View.m_TopLeft.y - Reach || Mid.y > View.m_BottomRight.y + Reach)
			return;
		ColorRGBA Color = Shape.m_Color;
		Color.a = Fade;
		HolidayShapes::PaintShape(Painter, Shape.m_Tool, Shape.m_From, Shape.m_To, Color, Shape.m_Width, Time);
	};
	for(const CShape &Shape : m_vShapes)
		Draw(Shape, Lifetime > 0.0f ? std::clamp((Lifetime - (float)(Now - Shape.m_Created)) / std::min(3.0f, Lifetime), 0.0f, 1.0f) : 1.0f);
	if(m_Dragging)
		Draw(m_Dragged, 1.0f);
	Painter.Finish();
}

void CPaint::RenderStrokes(double Now, float Lifetime)
{
	if(m_vStrokes.empty())
		return;

	Graphics()->TextureClear();
	Graphics()->QuadsBegin();
	for(const CStroke &Stroke : m_vStrokes)
	{
		// fade out during the last seconds
		float Fade = 1.0f;
		if(Lifetime > 0.0f)
		{
			const float Left = Lifetime - (float)(Now - Stroke.m_LastChange);
			Fade = std::clamp(Left / std::min(3.0f, Lifetime), 0.0f, 1.0f);
		}
		const float Half = Stroke.m_Width * 0.5f;
		for(size_t i = 0; i < Stroke.m_vPoints.size(); i++)
		{
			ColorRGBA Color = Stroke.m_vColors[i];
			Color.a = Fade;
			Graphics()->SetColor(Color);
			Graphics()->DrawCircle(Stroke.m_vPoints[i].x, Stroke.m_vPoints[i].y, Half, 12);
			if(i == 0)
				continue;
			const vec2 A = Stroke.m_vPoints[i - 1];
			const vec2 B = Stroke.m_vPoints[i];
			const float Length = distance(A, B);
			if(Length < 0.01f)
				continue;
			const vec2 Dir = (B - A) / Length;
			const vec2 Perp(-Dir.y * Half, Dir.x * Half);
			const IGraphics::CFreeformItem Item(A - Perp, A + Perp, B - Perp, B + Perp);
			Graphics()->QuadsDrawFreeform(&Item, 1);
		}
	}
	Graphics()->QuadsEnd();
	Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
}
