#include "holiday.h"

#include "fx_painter.h"
#include "holiday_shapes.h"
#include "visuals.h"

#include <base/math.h>

#include <engine/client.h>
#include <engine/graphics.h>
#include <engine/shared/config.h>

#include <game/client/gameclient.h>
#include <game/collision.h>
#include <game/mapitems.h>

#include <algorithm>
#include <cmath>

void CHoliday::OnMapLoad()
{
	m_PlacedMask = -1;
	m_NumDecor = 0;
	m_PetActive = false;
}

// air without anything in it: no entity, no tile of the front layer, no teleport and no switch
bool CHoliday::IsFree(int x, int y) const
{
	const CCollision *pCollision = Collision();
	const int Index = y * pCollision->GetWidth() + x;
	if(pCollision->GetTileIndex(Index) != TILE_AIR || pCollision->GetFrontTileIndex(Index) != TILE_AIR)
		return false;
	if(pCollision->TeleLayer() && pCollision->TeleLayer()[Index].m_Type != 0)
		return false;
	return !pCollision->SwitchLayer() || pCollision->SwitchLayer()[Index].m_Type == 0;
}

// Chooses the places once: a thing needs three solid tiles of floor side by side and 3 x 4 free tiles
// above them. In every part of the map at most one place is taken, so the things are spread out.
void CHoliday::Place()
{
	m_PlacedMask = g_Config.m_ClDecorMask;
	m_PlacedGap = g_Config.m_ClDecorGap;
	m_NumDecor = 0;
	const int Width = Collision()->GetWidth();
	const int Height = Collision()->GetHeight();
	int aTypes[HolidayShapes::NUM_DECOR];
	int NumTypes = 0;
	for(int i = 0; i < HolidayShapes::NUM_DECOR; i++)
		if(m_PlacedMask & (1 << i))
			aTypes[NumTypes++] = i;
	if(NumTypes == 0 || Width < 5 || Height < 6)
		return;

	const auto IsFloor = [&](int x, int y) {
		const int Tile = Collision()->GetTileIndex(y * Width + x);
		return Tile == TILE_SOLID || Tile == TILE_NOHOOK;
	};
	const int PartW = m_PlacedGap, PartH = 7;
	for(int PartY = 0; PartY < Height && m_NumDecor < MAX_DECOR; PartY += PartH)
	{
		for(int PartX = 0; PartX < Width && m_NumDecor < MAX_DECOR; PartX += PartW)
		{
			// the candidate with the smallest hash wins, so the choice does not stick to the left edge
			float Best = 2.0f;
			int BestX = 0, BestY = 0;
			for(int y = std::max(PartY, 4); y < std::min(PartY + PartH, Height); y++)
			{
				for(int x = std::max(PartX, 1); x < std::min(PartX + PartW, Width - 1); x++)
				{
					const float Value = FxShapes::Hash(x * 7919 + y, 3);
					if(Value >= Best || !IsFloor(x - 1, y) || !IsFloor(x, y) || !IsFloor(x + 1, y))
						continue;
					bool Free = true;
					for(int Up = 1; Up <= 4 && Free; Up++)
						Free = IsFree(x - 1, y - Up) && IsFree(x, y - Up) && IsFree(x + 1, y - Up);
					if(!Free)
						continue;
					Best = Value;
					BestX = x;
					BestY = y;
				}
			}
			if(Best > 1.0f)
				continue;
			CDecor &Decor = m_aDecor[m_NumDecor++];
			Decor.m_Pos = vec2(BestX * 32.0f + 16.0f, BestY * 32.0f);
			Decor.m_Seed = BestX * 31 + BestY * 17;
			Decor.m_Type = aTypes[std::min((int)(FxShapes::Hash(Decor.m_Seed, 11) * NumTypes), NumTypes - 1)];
		}
	}
}

void CHoliday::RenderPet()
{
	const int Type = g_Config.m_ClPet;
	const int LocalId = GameClient()->m_Snap.m_LocalClientId;
	if(Type <= HolidayShapes::PET_OFF || Type >= HolidayShapes::NUM_PETS || GameClient()->m_Snap.m_SpecInfo.m_Active || LocalId < 0 || !GameClient()->m_Snap.m_aCharacters[LocalId].m_Active)
	{
		m_PetActive = false;
		return;
	}
	const float DeltaTime = std::min(Client()->RenderFrameTime(), 0.05f);
	const vec2 Owner = GameClient()->m_aClients[LocalId].m_RenderPos;
	const vec2 Aim = GameClient()->m_Controls.m_aMousePos[g_Config.m_ClDummy];
	const float Side = Aim.x < 0.0f ? 1.0f : -1.0f;
	const vec2 Target = Owner + vec2(Side * 56.0f, 0.0f);
	// after a swap with the dummy, a teleport or a respawn the pet is simply there
	if(!m_PetActive || m_PetOwner != LocalId || distance(m_PetPos, Target) > 420.0f)
	{
		m_PetActive = true;
		m_PetOwner = LocalId;
		m_PetPos = Target;
	}
	const vec2 Old = m_PetPos;
	const float Blend = 1.0f - std::exp(-DeltaTime * 6.0f);
	m_PetPos += (Target - m_PetPos) * Blend;
	const float Moved = m_PetPos.x - Old.x;
	const float Speed = DeltaTime > 0.0f ? std::fabs(Moved) / DeltaTime : 0.0f;
	if(Speed > 30.0f)
		m_PetFacing = Moved > 0.0f ? 1.0f : -1.0f;
	else
		m_PetFacing = Aim.x < 0.0f ? -1.0f : 1.0f;
	// the legs move while the pet moves and come to rest when it stands
	m_PetStep = std::fmod(m_PetStep + DeltaTime * std::min(Speed / 12.0f, 14.0f), 2.0f * pi);
	m_PetWalk += ((Speed > 30.0f ? 1.0f : 0.0f) - m_PetWalk) * Blend;

	const float S = g_Config.m_ClPetSize / 100.0f;
	const float Time = (float)std::fmod(Client()->LocalTime(), 10000.0);
	const vec2 Feet = m_PetPos + vec2(0.0f, 14.0f + std::sin(Time * 2.0f) * 0.8f);
	CFxPainter Painter(Graphics(), GameClient()->m_Visuals.GlowTexture(), GameClient()->m_Visuals.StarTexture());
	HolidayShapes::Pet(Painter, Type, Feet, S, m_PetFacing, Time, m_PetStep * m_PetWalk);
	Painter.Finish();
}

void CHoliday::OnRender()
{
	if(Client()->State() != IClient::STATE_ONLINE && Client()->State() != IClient::STATE_DEMOPLAYBACK)
		return;
	if(g_Config.m_ClDecor)
	{
		if(m_PlacedMask != g_Config.m_ClDecorMask || m_PlacedGap != g_Config.m_ClDecorGap)
			Place();
		const CScreenRect View = Graphics()->GetScreen();
		const float Time = (float)std::fmod(Client()->LocalTime(), 10000.0);
		CFxPainter Painter(Graphics(), GameClient()->m_Visuals.GlowTexture(), GameClient()->m_Visuals.StarTexture());
		for(int i = 0; i < m_NumDecor; i++)
		{
			const CDecor &Decor = m_aDecor[i];
			if(Decor.m_Pos.x < View.m_TopLeft.x - 70.0f || Decor.m_Pos.x > View.m_BottomRight.x + 70.0f || Decor.m_Pos.y < View.m_TopLeft.y - 10.0f || Decor.m_Pos.y > View.m_BottomRight.y + 140.0f)
				continue;
			HolidayShapes::Decor(Painter, Decor.m_Type, Decor.m_Pos, Time, Decor.m_Seed, g_Config.m_ClDecorSnow != 0, g_Config.m_ClDecorGifts != 0);
		}
		Painter.Finish();
	}
	RenderPet();
}
