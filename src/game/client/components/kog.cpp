#include "kog.h"

#include <base/color.h>
#include <base/str.h>

#include <engine/graphics.h>
#include <engine/shared/config.h>
#include <engine/textrender.h>

#include <generated/protocol.h>

#include <game/client/gameclient.h>
#include <game/collision.h>
#include <game/mapitems.h>

#include <algorithm>
#include <cmath>

namespace
{
	bool IsFreezeTile(int Index)
	{
		return Index == TILE_FREEZE || Index == TILE_DFREEZE || Index == TILE_LFREEZE;
	}

	void Quad(IGraphics *pGraphics, float x, float y, float w, float h)
	{
		const IGraphics::CQuadItem Item(x, y, w, h);
		pGraphics->QuadsDrawTL(&Item, 1);
	}

	// ring made of pieces, every second one is left out for a dashed look
	void Ring(IGraphics *pGraphics, vec2 Center, float Radius, float Width, int Pieces, bool Dashed, float Turn)
	{
		const float Step = 2.0f * pi / Pieces;
		for(int i = 0; i < Pieces; i += Dashed ? 2 : 1)
		{
			const vec2 From = direction(Turn + i * Step);
			const vec2 To = direction(Turn + (i + 1) * Step);
			const vec2 a = Center + From * (Radius + Width / 2.0f);
			const vec2 b = Center + To * (Radius + Width / 2.0f);
			const vec2 c = Center + From * (Radius - Width / 2.0f);
			const vec2 d = Center + To * (Radius - Width / 2.0f);
			const IGraphics::CFreeformItem Item(a.x, a.y, b.x, b.y, c.x, c.y, d.x, d.y);
			pGraphics->QuadsDrawFreeform(&Item, 1);
		}
	}

	void FormatTime(double Seconds, char *pBuf, int Size)
	{
		const int Total = (int)Seconds;
		if(Total >= 3600)
			str_format(pBuf, Size, "%d:%02d:%02d", Total / 3600, Total / 60 % 60, Total % 60);
		else
			str_format(pBuf, Size, "%d:%02d", Total / 60, Total % 60);
	}
}

void CKog::ResetAttempt()
{
	m_NumFreezes = 0;
	m_WasFrozen = false;
	m_Started = false;
	m_Best = 0.0;
}

int CKog::LocalId() const
{
	if(Client()->State() != IClient::STATE_ONLINE || GameClient()->m_Snap.m_SpecInfo.m_Active)
		return -1;
	const int ClientId = GameClient()->m_Snap.m_LocalClientId;
	if(ClientId < 0 || !GameClient()->m_Snap.m_aCharacters[ClientId].m_Active)
		return -1;
	return ClientId;
}

void CKog::Track(int ClientId)
{
	const auto &Data = GameClient()->m_aClients[ClientId];
	const bool Frozen = Data.m_FreezeEnd != 0 || Data.m_DeepFrozen;
	const double Now = Client()->LocalTime();
	if(!m_Started)
	{
		m_Started = true;
		m_MapStart = Now;
		m_FreeStart = Now;
		m_WasFrozen = Frozen;
		m_Dummy = g_Config.m_ClDummy;
		return;
	}
	// switching to the dummy is not a freeze of the other tee
	if(m_Dummy != g_Config.m_ClDummy)
	{
		m_Dummy = g_Config.m_ClDummy;
		m_WasFrozen = Frozen;
		m_FreeStart = Now;
		return;
	}
	if(Frozen && !m_WasFrozen)
	{
		m_Best = std::max(m_Best, Now - m_FreeStart);
		m_aMarks[m_NumFreezes % MAX_MARKS] = Data.m_RenderPos;
		m_NumFreezes++;
	}
	else if(!Frozen && m_WasFrozen)
		m_FreeStart = Now;
	m_WasFrozen = Frozen;
}

void CKog::RenderEdges()
{
	const CCollision *pCollision = Collision();
	const CTile *pGame = pCollision->GameLayer();
	const CTile *pFront = pCollision->FrontLayer();
	const int Width = pCollision->GetWidth();
	const int Height = pCollision->GetHeight();
	if(!pGame || Width <= 0 || Height <= 0)
		return;

	const CScreenRect Screen = Graphics()->GetScreen();
	const int MinX = std::max(0, (int)(Screen.m_TopLeft.x / 32.0f) - 1);
	const int MinY = std::max(0, (int)(Screen.m_TopLeft.y / 32.0f) - 1);
	const int MaxX = std::min(Width - 1, (int)(Screen.m_BottomRight.x / 32.0f) + 1);
	const int MaxY = std::min(Height - 1, (int)(Screen.m_BottomRight.y / 32.0f) + 1);
	// zoomed out this far the edges are only noise
	if((int64_t)(MaxX - MinX) * (MaxY - MinY) > 40000)
		return;

	// 1 freeze, 2 death, 3 wall, 0 air
	const auto Kind = [&](int x, int y) {
		x = std::clamp(x, 0, Width - 1);
		y = std::clamp(y, 0, Height - 1);
		const int Index = y * Width + x;
		const int Game = pGame[Index].m_Index;
		const int Front = pFront ? pFront[Index].m_Index : 0;
		if(Game == TILE_DEATH || Front == TILE_DEATH)
			return 2;
		if(IsFreezeTile(Game) || IsFreezeTile(Front))
			return 1;
		return Game == TILE_SOLID || Game == TILE_NOHOOK ? 3 : 0;
	};

	ColorRGBA Freeze = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClKogEdgesColor));
	const ColorRGBA Death(1.0f, 0.25f, 0.3f, 1.0f);
	const float Line = 4.0f * g_Config.m_ClKogEdgesWidth / 100.0f;
	const float Pulse = 0.85f + 0.15f * std::sin((float)std::fmod(Client()->LocalTime(), 100.0) * 3.0f);

	Graphics()->TextureClear();
	Graphics()->QuadsBegin();
	for(int y = MinY; y <= MaxY; y++)
	{
		for(int x = MinX; x <= MaxX; x++)
		{
			const int Own = Kind(x, y);
			if(Own != 1 && Own != 2)
				continue;
			const ColorRGBA &Color = Own == 1 ? Freeze : Death;
			const float Left = x * 32.0f;
			const float Top = y * 32.0f;
			// only the sides which face the free air
			const bool aOpen[4] = {Kind(x, y - 1) == 0, Kind(x, y + 1) == 0, Kind(x - 1, y) == 0, Kind(x + 1, y) == 0};
			for(int Pass = 0; Pass < 2; Pass++)
			{
				const float w = Pass == 0 ? Line * 3.0f : Line;
				Graphics()->SetColor(Color.r, Color.g, Color.b, (Pass == 0 ? 0.22f : 0.95f) * Pulse);
				if(aOpen[0])
					Quad(Graphics(), Left, Top, 32.0f, w);
				if(aOpen[1])
					Quad(Graphics(), Left, Top + 32.0f - w, 32.0f, w);
				if(aOpen[2])
					Quad(Graphics(), Left, Top, w, 32.0f);
				if(aOpen[3])
					Quad(Graphics(), Left + 32.0f - w, Top, w, 32.0f);
			}
		}
	}
	Graphics()->QuadsEnd();
}

void CKog::RenderMarks()
{
	const int Count = std::min(m_NumFreezes, (int)MAX_MARKS);
	if(Count == 0)
		return;
	Graphics()->TextureClear();
	Graphics()->QuadsBegin();
	for(int i = 0; i < Count; i++)
	{
		// the newest is the brightest one
		const int Age = (m_NumFreezes - 1 - i + MAX_MARKS) % MAX_MARKS;
		const float Alpha = 0.9f - 0.7f * Age / (float)MAX_MARKS;
		const vec2 Pos = m_aMarks[i];
		for(int Pass = 0; Pass < 2; Pass++)
		{
			const float Half = Pass == 0 ? 5.0f : 2.5f;
			const float Long = Pass == 0 ? 13.0f : 11.0f;
			if(Pass == 0)
				Graphics()->SetColor(0.08f, 0.02f, 0.14f, Alpha);
			else
				Graphics()->SetColor(0.75f, 0.45f, 1.0f, Alpha);
			for(const float Dir : {1.0f, -1.0f})
			{
				const vec2 Along = normalize(vec2(1.0f, Dir)) * Long;
				const vec2 Side = normalize(vec2(-Dir, 1.0f)) * Half;
				const vec2 a = Pos - Along + Side, b = Pos + Along + Side, c = Pos - Along - Side, d = Pos + Along - Side;
				const IGraphics::CFreeformItem Item(a.x, a.y, b.x, b.y, c.x, c.y, d.x, d.y);
				Graphics()->QuadsDrawFreeform(&Item, 1);
			}
		}
	}
	Graphics()->QuadsEnd();
}

void CKog::RenderReach(int ClientId)
{
	const auto &Data = GameClient()->m_aClients[ClientId];
	const float Reach = Data.m_Predicted.m_Tuning.m_HookLength;
	if(Reach <= 0.0f)
		return;
	const vec2 Pos = Data.m_RenderPos;
	const float Turn = (float)std::fmod(Client()->LocalTime() * 0.15, 2.0 * pi);
	const int Team = GameClient()->m_Teams.Team(ClientId);

	Graphics()->TextureClear();
	Graphics()->QuadsBegin();
	Graphics()->SetColor(0.75f, 0.55f, 1.0f, 0.35f);
	Ring(Graphics(), Pos, Reach, 3.0f, 96, true, Turn);
	for(int Other = 0; Other < MAX_CLIENTS; Other++)
	{
		if(Other == ClientId || !GameClient()->m_Snap.m_aCharacters[Other].m_Active || GameClient()->m_Teams.Team(Other) != Team)
			continue;
		const vec2 There = GameClient()->m_aClients[Other].m_RenderPos;
		vec2 Hit;
		// within the length of the hook and no wall in between
		if(distance(Pos, There) > Reach || Collision()->IntersectLine(Pos, There, &Hit, nullptr) != 0)
			continue;
		Graphics()->SetColor(0.4f, 1.0f, 0.6f, 0.85f);
		Ring(Graphics(), There, 24.0f, 3.5f, 32, false, 0.0f);
	}
	Graphics()->QuadsEnd();
}

void CKog::OnRender()
{
	if(Client()->State() != IClient::STATE_ONLINE && Client()->State() != IClient::STATE_DEMOPLAYBACK)
		return;
	const int ClientId = LocalId();
	if(ClientId >= 0)
		Track(ClientId);
	if(g_Config.m_ClKogEdges)
		RenderEdges();
	if(g_Config.m_ClKogMarks && Client()->State() == IClient::STATE_ONLINE)
		RenderMarks();
	if(g_Config.m_ClKogReach && ClientId >= 0)
		RenderReach(ClientId);
	Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
}

void CKog::CPanel::OnRender()
{
	if(!g_Config.m_ClKogStats || m_pKog->LocalId() < 0 || !m_pKog->m_Started)
		return;
	const double Now = Client()->LocalTime();
	const double Free = m_pKog->m_WasFrozen ? 0.0 : Now - m_pKog->m_FreeStart;
	char aOnMap[16], aFree[16], aBest[16];
	FormatTime(Now - m_pKog->m_MapStart, aOnMap, sizeof(aOnMap));
	FormatTime(Free, aFree, sizeof(aFree));
	FormatTime(std::max(m_pKog->m_Best, Free), aBest, sizeof(aBest));
	char aaLines[4][64];
	str_format(aaLines[0], sizeof(aaLines[0]), "На карте: %s", aOnMap);
	str_format(aaLines[1], sizeof(aaLines[1]), "Фризов: %d", m_pKog->m_NumFreezes);
	str_format(aaLines[2], sizeof(aaLines[2]), "Без фриза: %s", aFree);
	str_format(aaLines[3], sizeof(aaLines[3]), "Рекорд: %s", aBest);

	const CScreenRect Old = Graphics()->GetScreen();
	const float Height = 300.0f;
	Graphics()->MapScreen(CScreenRect(0.0f, 0.0f, Height * Graphics()->ScreenAspect(), Height));
	const float Top = Height * g_Config.m_ClKogStatsY / 100.0f;
	Graphics()->TextureClear();
	Graphics()->QuadsBegin();
	Graphics()->SetColor(0.05f, 0.02f, 0.1f, 0.6f);
	const IGraphics::CQuadItem Back(4.0f, Top, 78.0f, 40.0f);
	Graphics()->QuadsDrawTL(&Back, 1);
	Graphics()->SetColor(0.65f, 0.4f, 1.0f, 0.95f);
	Quad(Graphics(), 4.0f, Top, 1.5f, 40.0f);
	Graphics()->QuadsEnd();
	for(int i = 0; i < 4; i++)
		TextRender()->Text(9.0f, Top + 2.0f + i * 9.0f, 7.0f, aaLines[i], -1.0f);
	Graphics()->MapScreen(Old);
}
