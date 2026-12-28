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

bool CHoliday::PetStandsAt(vec2 Feet) const
{
	return Collision()->CheckPoint(Feet.x - 9.0f, Feet.y + 1.0f) || Collision()->CheckPoint(Feet.x + 9.0f, Feet.y + 1.0f);
}

// The pet lives on the floor: it runs behind the tee, jumps over steps and gaps and takes a balloon
// only when the tee is somewhere it cannot walk to.
void CHoliday::StepPet(vec2 Owner, float OwnerVelX, float DeltaTime)
{
	const vec2 OwnerFeet = Owner + vec2(0.0f, 14.0f);
	// it stays behind the way the tee walks, turning the aim around does not move it
	if(OwnerVelX > 2.0f)
		m_PetSide = -1.0f;
	else if(OwnerVelX < -2.0f)
		m_PetSide = 1.0f;
	const float TargetX = OwnerFeet.x + m_PetSide * 56.0f;
	const float DX = TargetX - m_PetPos.x;
	const float DY = OwnerFeet.y - m_PetPos.y;

	// the balloon: the tee is far above, or there is no floor below the pet at all
	bool FloorBelow = false;
	for(int i = 0; i < 8 && !FloorBelow; i++)
		FloorBelow = PetStandsAt(m_PetPos + vec2(0.0f, i * 32.0f));
	if(!m_PetFlying && (DY < -150.0f || (!FloorBelow && !m_PetOnGround) || m_PetStuck > 1.2f))
	{
		m_PetFlying = true;
		m_PetStuck = 0.0f;
	}

	if(m_PetFlying)
	{
		const vec2 Target(TargetX, OwnerFeet.y - 4.0f);
		const vec2 Wanted = (Target - m_PetPos) * 3.0f;
		m_PetVel += (Wanted - m_PetVel) * (1.0f - std::exp(-DeltaTime * 4.0f));
		m_PetPos += m_PetVel * DeltaTime;
		m_PetOnGround = false;
		// lands where there is a floor close to the tee
		if(std::fabs(DX) < 80.0f && std::fabs(DY) < 40.0f && PetStandsAt(m_PetPos + vec2(0.0f, 12.0f)) && !Collision()->CheckPoint(m_PetPos.x, m_PetPos.y - 8.0f))
		{
			m_PetFlying = false;
			m_PetVel = vec2(0.0f, 0.0f);
		}
		return;
	}

	// run towards the place behind the tee, with a little room to just stand
	const float Wanted = std::fabs(DX) < (std::fabs(m_PetVel.x) > 30.0f ? 6.0f : 34.0f) ? 0.0f : std::clamp(DX * 4.0f, -620.0f, 620.0f);
	m_PetVel.x += (Wanted - m_PetVel.x) * (1.0f - std::exp(-DeltaTime * 10.0f));
	m_PetVel.y = std::min(m_PetVel.y + 1500.0f * DeltaTime, 900.0f);

	if(m_PetOnGround && Wanted != 0.0f)
	{
		const float Dir = Wanted > 0.0f ? 1.0f : -1.0f;
		const bool Wall = Collision()->CheckPoint(m_PetPos.x + Dir * 20.0f, m_PetPos.y - 8.0f);
		const bool Gap = !PetStandsAt(m_PetPos + vec2(Dir * 28.0f, 0.0f)) && !PetStandsAt(m_PetPos + vec2(Dir * 28.0f, 32.0f)) && DY < 32.0f;
		const bool Above = DY < -48.0f && std::fabs(DX) < 120.0f;
		if(Wall || Gap || Above)
		{
			m_PetVel.y = -540.0f;
			m_PetOnGround = false;
		}
	}

	// moved in small steps so it does not go through blocks
	const vec2 Before = m_PetPos;
	const vec2 Move = m_PetVel * DeltaTime;
	const int Steps = std::clamp((int)std::ceil(length(Move) / 6.0f), 1, 16);
	for(int i = 0; i < Steps; i++)
	{
		const float NextX = m_PetPos.x + m_PetVel.x * DeltaTime / Steps;
		const float Front = NextX + (m_PetVel.x > 0.0f ? 11.0f : -11.0f);
		if(Collision()->CheckPoint(Front, m_PetPos.y - 6.0f) || Collision()->CheckPoint(Front, m_PetPos.y - 26.0f))
			m_PetVel.x = 0.0f;
		else
			m_PetPos.x = NextX;

		const float NextY = m_PetPos.y + m_PetVel.y * DeltaTime / Steps;
		if(m_PetVel.y >= 0.0f && PetStandsAt(vec2(m_PetPos.x, NextY)))
		{
			// stands on the upper edge of the tile
			m_PetPos.y = std::floor((NextY + 1.0f) / 32.0f) * 32.0f - 1.0f;
			m_PetVel.y = 0.0f;
		}
		else if(m_PetVel.y < 0.0f && Collision()->CheckPoint(m_PetPos.x, NextY - 30.0f))
			m_PetVel.y = 0.0f;
		else
			m_PetPos.y = NextY;
	}
	m_PetOnGround = m_PetVel.y == 0.0f && PetStandsAt(m_PetPos);
	const bool Blocked = Wanted != 0.0f && std::fabs(m_PetPos.x - Before.x) < 20.0f * DeltaTime;
	m_PetStuck = Blocked && std::fabs(DX) > 90.0f ? m_PetStuck + DeltaTime : 0.0f;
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
	const float OwnerVelX = GameClient()->m_Snap.m_aCharacters[LocalId].m_Cur.m_VelX / 256.0f;
	// after a swap with the dummy, a teleport or a respawn the pet is simply there
	if(!m_PetActive || m_PetOwner != LocalId || distance(m_PetPos, Owner) > 600.0f)
	{
		m_PetActive = true;
		m_PetOwner = LocalId;
		m_PetPos = Owner + vec2(0.0f, 14.0f);
		m_PetVel = vec2(0.0f, 0.0f);
		m_PetFlying = false;
		m_PetStuck = m_PetIdle = m_PetHappy = 0.0f;
	}
	if(DeltaTime > 0.0f)
		StepPet(Owner, OwnerVelX, DeltaTime);

	const float Speed = std::fabs(m_PetVel.x);
	const bool Resting = m_PetOnGround && Speed < 20.0f;
	if(Resting)
	{
		// happy to be back after a run
		if(m_PetIdle == 0.0f && m_PetWalk > 0.6f)
			m_PetHappy = 1.2f;
		m_PetIdle += DeltaTime;
	}
	else
		m_PetIdle = 0.0f;
	m_PetHappy = std::max(0.0f, m_PetHappy - DeltaTime);

	if(Speed > 30.0f)
		m_PetFacing = m_PetVel.x > 0.0f ? 1.0f : -1.0f;
	else if(Resting)
		m_PetFacing = Owner.x > m_PetPos.x ? 1.0f : -1.0f;
	// the legs move while the pet runs and come to rest when it stands
	m_PetStep = std::fmod(m_PetStep + DeltaTime * std::min(Speed / 12.0f, 16.0f), 2.0f * pi);
	m_PetWalk += ((m_PetOnGround && Speed > 30.0f ? 1.0f : 0.0f) - m_PetWalk) * (1.0f - std::exp(-DeltaTime * 8.0f));

	const float S = g_Config.m_ClPetSize / 100.0f;
	const float Time = (float)std::fmod(Client()->LocalTime(), 10000.0);
	// breathing, slower while it sleeps
	const bool Asleep = m_PetIdle > 8.0f;
	const float Hop = m_PetHappy > 0.0f ? std::fabs(std::sin(m_PetHappy * 8.0f)) * 7.0f * S : 0.0f;
	const vec2 Feet = m_PetPos + vec2(0.0f, -Hop + (Resting ? std::sin(Time * (Asleep ? 1.2f : 2.6f)) * 0.7f : 0.0f));
	CFxPainter Painter(Graphics(), GameClient()->m_Visuals.GlowTexture(), GameClient()->m_Visuals.StarTexture());
	if(m_PetFlying)
	{
		const vec2 Balloon = Feet + vec2(std::sin(Time * 1.7f) * 6.0f - std::clamp(m_PetVel.x * 0.05f, -18.0f, 18.0f), -112.0f * S);
		const ColorRGBA String = FxShapes::Rgb(70, 70, 90);
		FxShapes::Line(Painter, Feet + vec2(0.0f, -36.0f * S), Balloon + vec2(0.0f, 24.0f * S), 1.5f, 1.5f, String, String);
		Painter.Disc(Balloon, 24.0f * S, FxShapes::Rgb(188, 30, 60));
		Painter.Disc(Balloon + vec2(-2.0f, -2.0f) * S, 21.0f * S, FxShapes::Rgb(236, 62, 90));
		Painter.Disc(Balloon + vec2(-9.0f, -10.0f) * S, 6.0f * S, FxShapes::Rgb(255, 170, 185));
		Painter.Disc(Balloon + vec2(0.0f, 24.0f) * S, 3.5f * S, FxShapes::Rgb(188, 30, 60));
	}
	HolidayShapes::Pet(Painter, Type, Feet, S, m_PetFacing, Time, m_PetStep * m_PetWalk);
	if(m_PetHappy > 0.0f)
		HolidayShapes::Stamp(Painter, HolidayShapes::STAMP_HEART, Feet + vec2(0.0f, -(84.0f + (1.2f - m_PetHappy) * 20.0f) * S), 0.22f * S, std::min(1.0f, m_PetHappy * 2.0f), Time, 0);
	if(Asleep)
	{
		for(int i = 0; i < 3; i++)
		{
			const float T = std::fmod(Time * 0.5f + i / 3.0f, 1.0f);
			const vec2 C = Feet + vec2(m_PetFacing * (14.0f + T * 22.0f), -54.0f - T * 34.0f) * S;
			const float Size = (3.0f + T * 4.0f) * S;
			const ColorRGBA Ink = FxShapes::Rgb(235, 240, 255, std::sin(T * pi));
			FxShapes::Line(Painter, C + vec2(-Size, -Size), C + vec2(Size, -Size), 2.0f * S, 2.0f * S, Ink, Ink);
			FxShapes::Line(Painter, C + vec2(Size, -Size), C + vec2(-Size, Size), 2.0f * S, 2.0f * S, Ink, Ink);
			FxShapes::Line(Painter, C + vec2(-Size, Size), C + vec2(Size, Size), 2.0f * S, 2.0f * S, Ink, Ink);
		}
	}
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
