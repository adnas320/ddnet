// Additional parts of the HUD: pressed keys and mouse buttons, radar, frozen players and arrows to teammates.

#include "camera.h"
#include "controls.h"
#include "hud.h"
#include "hud_layout.h"

#include <base/color.h>
#include <base/str.h>

#include <engine/graphics.h>
#include <engine/input.h>
#include <engine/keys.h>
#include <engine/shared/config.h>
#include <engine/textrender.h>

#include <game/client/animstate.h>
#include <game/client/components/mapimages.h>
#include <game/client/gameclient.h>
#include <game/client/render.h>
#include <game/client/ui_rect.h>
#include <game/collision.h>
#include <game/mapitems.h>

#include <algorithm>
#include <cmath>

namespace
{
	const ColorRGBA FROZEN_COLOR(0.35f, 0.75f, 1.0f, 1.0f);

	bool IsFrozen(const CGameClient::CClientData &Client)
	{
		return Client.m_FreezeEnd != 0 || Client.m_DeepFrozen;
	}
}

// the player whose surroundings are shown: yourself or the one you are spectating
int CHud::ViewedClientId() const
{
	if(!GameClient()->m_Snap.m_SpecInfo.m_Active)
		return GameClient()->m_Snap.m_LocalClientId;
	const int SpectatorId = GameClient()->m_Snap.m_SpecInfo.m_SpectatorId;
	return SpectatorId >= 0 && SpectatorId < MAX_CLIENTS ? SpectatorId : GameClient()->m_Snap.m_LocalClientId;
}

void CHud::RenderSmallTee(int ClientId, vec2 Pos, float Size, float Alpha)
{
	CTeeRenderInfo Info = GameClient()->m_aClients[ClientId].m_RenderInfo;
	Info.m_Size = Size;
	const int Emote = IsFrozen(GameClient()->m_aClients[ClientId]) ? EMOTE_BLINK : EMOTE_NORMAL;
	RenderTools()->RenderTee(CAnimState::GetIdle(), &Info, Emote, vec2(1.0f, 0.0f), Pos, Alpha);
}

void CHud::RenderKeysOverlay()
{
	const CUIRect Area = CHudLayout::DefaultRect(CHudLayout::KEYS, m_Width);
	const ColorRGBA Active = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClHudKeysColor)).WithAlpha(0.95f);
	const ColorRGBA Idle(0.0f, 0.0f, 0.0f, 0.45f);

	const auto DoKey = [&](float x, float y, float w, float h, bool Pressed, const char *pLabel, int Corners = IGraphics::CORNER_ALL, float Rounding = 2.5f) {
		// a pressed key sinks in a little
		CUIRect Key{Area.x + x, Area.y + y + (Pressed ? 0.6f : 0.0f), w, h};
		Key.Draw(Pressed ? Active : Idle, Corners, Rounding);
		if(pLabel[0] == '\0')
			return;
		const float FontSize = 6.0f;
		TextRender()->Text(Key.x + (Key.w - TextRender()->TextWidth(FontSize, pLabel)) / 2.0f, Key.y + (Key.h - FontSize) / 2.0f - 0.8f, FontSize, pLabel);
	};

	struct SKey
	{
		int m_Key;
		const char *m_pLabel;
		float m_X, m_Y, m_W;
	};
	static constexpr SKey s_aKeys[] = {
		{KEY_Q, "Q", 0, 0, 14}, {KEY_W, "W", 15.5f, 0, 14}, {KEY_E, "E", 31, 0, 14}, {KEY_R, "R", 46.5f, 0, 14},
		{KEY_A, "A", 4, 15.5f, 14}, {KEY_S, "S", 19.5f, 15.5f, 14}, {KEY_D, "D", 35, 15.5f, 14}, {KEY_F, "F", 50.5f, 15.5f, 14},
		{KEY_LSHIFT, "Shift", 0, 31, 20}, {KEY_SPACE, "Space", 21.5f, 31, 43}};
	for(const SKey &Key : s_aKeys)
		DoKey(Key.m_X, Key.m_Y, Key.m_W, 14.0f, Input()->KeyIsPressed(Key.m_Key), Key.m_pLabel);

	// the mouse to the right of the keyboard: classic, round or square
	const float MouseX = 76.0f;
	const int Style = g_Config.m_ClHudKeysMouse;
	const bool Round = Style == 1;
	const bool Square = Style == 2;
	const int ButtonCorners[2] = {Square ? IGraphics::CORNER_NONE : IGraphics::CORNER_TL, Square ? IGraphics::CORNER_NONE : IGraphics::CORNER_TR};
	const float ButtonRounding = Round ? 11.0f : 2.5f;
	DoKey(MouseX, 0.0f, Round ? 16.0f : 14.0f, 18.0f, Input()->KeyIsPressed(KEY_MOUSE_1), "L", ButtonCorners[0], ButtonRounding);
	DoKey(MouseX + (Round ? 17.0f : 19.0f), 0.0f, Round ? 16.0f : 14.0f, 18.0f, Input()->KeyIsPressed(KEY_MOUSE_2), "R", ButtonCorners[1], ButtonRounding);

	// the wheel flashes for a moment when it is turned
	const float Now = Client()->LocalTime();
	if(Input()->KeyPress(KEY_MOUSE_WHEEL_UP))
		m_WheelUpTime = Now;
	if(Input()->KeyPress(KEY_MOUSE_WHEEL_DOWN))
		m_WheelDownTime = Now;
	const bool Middle = Input()->KeyIsPressed(KEY_MOUSE_3);
	const int WheelMiddle = Square ? IGraphics::CORNER_NONE : IGraphics::CORNER_ALL;
	DoKey(MouseX + 14.5f, 1.0f, 4.0f, 5.0f, Middle || Now - m_WheelUpTime < 0.15f, "", Round ? IGraphics::CORNER_T : WheelMiddle, 2.0f);
	DoKey(MouseX + 14.5f, 6.5f, 4.0f, 5.0f, Middle, "", Round ? IGraphics::CORNER_NONE : WheelMiddle);
	DoKey(MouseX + 14.5f, 12.0f, 4.0f, 5.0f, Middle || Now - m_WheelDownTime < 0.15f, "", Round ? IGraphics::CORNER_B : WheelMiddle, 2.0f);

	const CUIRect Body{Area.x + MouseX, Area.y + 19.0f, 33.0f, 27.0f};
	Body.Draw(Idle, Square ? IGraphics::CORNER_NONE : IGraphics::CORNER_B, Round ? 16.0f : 10.0f);
	const int SideCorners = Square ? IGraphics::CORNER_NONE : IGraphics::CORNER_ALL;
	DoKey(MouseX - 3.0f, 20.0f, 2.5f, 8.0f, Input()->KeyIsPressed(KEY_MOUSE_5), "", SideCorners, 1.2f);
	DoKey(MouseX - 3.0f, 29.0f, 2.5f, 8.0f, Input()->KeyIsPressed(KEY_MOUSE_4), "", SideCorners, 1.2f);

	// a dot which shows where you aim
	vec2 Aim = GameClient()->m_Controls.m_aMousePos[g_Config.m_ClDummy];
	const float Length = length(Aim);
	if(Length > 0.0001f)
		Aim = Aim / Length * 9.0f * std::min(1.0f, Length / 200.0f);
	const CUIRect Dot{Body.x + Body.w / 2.0f + Aim.x - 2.0f, Body.y + Body.h / 2.0f + Aim.y - 2.0f, 4.0f, 4.0f};
	Dot.Draw(Active, Square ? IGraphics::CORNER_NONE : IGraphics::CORNER_ALL, 2.0f);
}

// the blocks of the radar drawn with the entities which the user has chosen
void CHud::RenderRadarTiles(const CUIRect &Area, vec2 CenterTile, int Range)
{
	const CCollision *pCollision = Collision();
	const int Width = pCollision->GetWidth();
	const int Height = pCollision->GetHeight();
	const IGraphics::CTextureHandle Texture = GameClient()->m_MapImages.GetEntities(MAP_IMAGE_ENTITY_LAYER_TYPE_ALL_EXCEPT_SWITCH);
	if(!Texture.IsValid() || Width <= 0 || Height <= 0)
		return;

	// large ranges only look at every second tile
	const int Step = Range > 60 ? 2 : 1;
	const float Cell = Area.w / (2.0f * Range);
	const float Size = Cell * Step;
	const int FirstX = (int)std::floor(CenterTile.x) - Range, LastX = (int)std::floor(CenterTile.x) + Range;
	const int FirstY = (int)std::floor(CenterTile.y) - Range, LastY = (int)std::floor(CenterTile.y) + Range;
	const bool Arrays = Graphics()->HasTextureArraysSupport();

	Graphics()->TextureSet(Texture);
	if(Arrays)
		Graphics()->QuadsTex3DBegin();
	else
		Graphics()->QuadsBegin();
	Graphics()->SetColor(1.0f, 1.0f, 1.0f, 0.95f);

	// draws one tile and cuts off what is outside of the radar
	const auto Draw = [&](int Tile, float PosX, float PosY) {
		if(Tile <= 0 || Tile > 255)
			return;
		const float x0 = std::max(PosX, Area.x), x1 = std::min(PosX + Size, Area.x + Area.w);
		const float y0 = std::max(PosY, Area.y), y1 = std::min(PosY + Size, Area.y + Area.h);
		if(x1 <= x0 || y1 <= y0)
			return;
		float u0 = (x0 - PosX) / Size, u1 = (x1 - PosX) / Size;
		float v0 = (y0 - PosY) / Size, v1 = (y1 - PosY) / Size;
		const IGraphics::CQuadItem Item(x0, y0, x1 - x0, y1 - y0);
		if(Arrays)
		{
			Graphics()->QuadsSetSubsetFree(u0, v0, u1, v0, u0, v1, u1, v1, Tile);
			Graphics()->QuadsTex3DDrawTL(&Item, 1);
		}
		else
		{
			// the tile in the 16x16 atlas, a bit smaller so that the neighbours do not bleed in
			const float Inset = 0.03f;
			const float Tx = (float)(Tile % 16), Ty = (float)(Tile / 16);
			u0 = (Tx + Inset + u0 * (1.0f - 2.0f * Inset)) / 16.0f;
			u1 = (Tx + Inset + u1 * (1.0f - 2.0f * Inset)) / 16.0f;
			v0 = (Ty + Inset + v0 * (1.0f - 2.0f * Inset)) / 16.0f;
			v1 = (Ty + Inset + v1 * (1.0f - 2.0f * Inset)) / 16.0f;
			Graphics()->QuadsSetSubset(u0, v0, u1, v1);
			Graphics()->QuadsDrawTL(&Item, 1);
		}
	};

	for(int y = FirstY; y <= LastY; y += Step)
	{
		const int TileY = std::clamp(y, 0, Height - 1);
		const float PosY = Area.y + Area.h / 2.0f + (y - CenterTile.y) * Cell;
		for(int x = FirstX; x <= LastX; x += Step)
		{
			const int Index = TileY * Width + std::clamp(x, 0, Width - 1);
			const float PosX = Area.x + Area.w / 2.0f + (x - CenterTile.x) * Cell;
			Draw(pCollision->GetTileIndex(Index), PosX, PosY);
			Draw(pCollision->GetFrontTileIndex(Index), PosX, PosY);
			if(pCollision->TeleLayer())
				Draw(pCollision->TeleLayer()[Index].m_Type, PosX, PosY);
		}
	}

	if(Arrays)
		Graphics()->QuadsTex3DEnd();
	else
		Graphics()->QuadsEnd();
	Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
}

void CHud::RenderRadar()
{
	const int ViewedId = ViewedClientId();
	if(ViewedId < 0)
		return;
	const CUIRect Area = CHudLayout::DefaultRect(CHudLayout::RADAR, m_Width);
	const bool Spectating = GameClient()->m_Snap.m_SpecInfo.m_Active;
	const vec2 Center = Spectating ? GameClient()->m_Camera.m_Center : GameClient()->m_LocalCharacterPos;
	const int Range = g_Config.m_ClHudRadarRange;
	const float Cell = Area.w / (2.0f * Range);

	Area.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, 0.55f), IGraphics::CORNER_ALL, 4.0f);

	if(g_Config.m_ClHudRadarMap && g_Config.m_ClHudRadarTextures)
		RenderRadarTiles(Area, Center / 32.0f, Range);
	else if(g_Config.m_ClHudRadarMap)
	{
		const CCollision *pCollision = Collision();
		const int Width = pCollision->GetWidth();
		const int Height = pCollision->GetHeight();
		// large ranges only look at every second tile
		const int Step = Range > 60 ? 2 : 1;
		const float CenterX = Center.x / 32.0f, CenterY = Center.y / 32.0f;
		const int FirstX = (int)std::floor(CenterX) - Range, LastX = (int)std::floor(CenterX) + Range;
		const int FirstY = (int)std::floor(CenterY) - Range, LastY = (int)std::floor(CenterY) + Range;

		const auto Kind = [&](int x, int y) {
			const int Index = std::clamp(y, 0, Height - 1) * Width + std::clamp(x, 0, Width - 1);
			const int Game = pCollision->GetTileIndex(Index);
			const int Front = pCollision->GetFrontTileIndex(Index);
			if(Game == TILE_SOLID || Game == TILE_NOHOOK)
				return 1;
			if(Game == TILE_FREEZE || Game == TILE_DFREEZE || Front == TILE_FREEZE || Front == TILE_DFREEZE)
				return 2;
			if(Game == TILE_DEATH || Front == TILE_DEATH)
				return 3;
			if(Game == TILE_UNFREEZE || Game == TILE_DUNFREEZE || Front == TILE_UNFREEZE || Front == TILE_DUNFREEZE)
				return 4;
			return 0;
		};
		static const ColorRGBA s_aColors[5] = {
			ColorRGBA(0, 0, 0, 0), ColorRGBA(0.75f, 0.75f, 0.8f, 0.75f), ColorRGBA(0.15f, 0.3f, 0.55f, 0.8f),
			ColorRGBA(0.85f, 0.2f, 0.2f, 0.8f), ColorRGBA(0.95f, 0.8f, 0.3f, 0.8f)};

		Graphics()->TextureClear();
		Graphics()->QuadsBegin();
		// runs of equal tiles of a row are one quad
		const auto Flush = [&](int Type, int Start, int End, int y) {
			if(Type == 0)
				return;
			const float x0 = std::clamp(Area.x + Area.w / 2.0f + (Start - CenterX) * Cell, Area.x, Area.x + Area.w);
			const float x1 = std::clamp(Area.x + Area.w / 2.0f + (End - CenterX) * Cell, Area.x, Area.x + Area.w);
			const float y0 = std::clamp(Area.y + Area.h / 2.0f + (y - CenterY) * Cell, Area.y, Area.y + Area.h);
			const float y1 = std::clamp(Area.y + Area.h / 2.0f + (y + Step - CenterY) * Cell, Area.y, Area.y + Area.h);
			if(x1 <= x0 || y1 <= y0)
				return;
			Graphics()->SetColor(s_aColors[Type]);
			const IGraphics::CQuadItem Item(x0, y0, x1 - x0, y1 - y0);
			Graphics()->QuadsDrawTL(&Item, 1);
		};
		for(int y = FirstY; y <= LastY; y += Step)
		{
			int Type = 0, Start = FirstX;
			for(int x = FirstX; x <= LastX; x += Step)
			{
				const int Next = Kind(x, y);
				if(Next != Type)
				{
					Flush(Type, Start, x, y);
					Type = Next;
					Start = x;
				}
			}
			Flush(Type, Start, LastX + 1, y);
		}
		Graphics()->QuadsEnd();
		Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
	}

	const int ViewedTeam = GameClient()->m_Teams.Team(ViewedId);
	for(int ClientId = 0; ClientId < MAX_CLIENTS; ClientId++)
	{
		if(ClientId == ViewedId || !GameClient()->m_Snap.m_aCharacters[ClientId].m_Active)
			continue;
		if(g_Config.m_ClHudRadarTeam && GameClient()->m_Teams.Team(ClientId) != ViewedTeam)
			continue;
		const vec2 Delta = (GameClient()->m_aClients[ClientId].m_RenderPos - Center) / 32.0f * Cell;
		// players outside of the range stick to the border
		const float Limit = Area.w / 2.0f - 3.0f;
		const bool Outside = std::max(std::fabs(Delta.x), std::fabs(Delta.y)) > Limit;
		const vec2 Pos(Area.x + Area.w / 2.0f + std::clamp(Delta.x, -Limit, Limit), Area.y + Area.h / 2.0f + std::clamp(Delta.y, -Limit, Limit));
		if(IsFrozen(GameClient()->m_aClients[ClientId]))
			CUIRect{Pos.x - 3.8f, Pos.y - 3.8f, 7.6f, 7.6f}.Draw(FROZEN_COLOR.WithAlpha(0.8f), IGraphics::CORNER_ALL, 3.8f);
		RenderSmallTee(ClientId, Pos, 9.0f, Outside ? 0.55f : 1.0f);
	}

	// yourself in the middle
	CUIRect{Area.x + Area.w / 2.0f - 2.0f, Area.y + Area.h / 2.0f - 2.0f, 4.0f, 4.0f}.Draw(ColorRGBA(0.4f, 1.0f, 0.4f, 1.0f), IGraphics::CORNER_ALL, 2.0f);
}

void CHud::RenderFrozenTees()
{
	const int ViewedId = ViewedClientId();
	if(ViewedId < 0)
		return;
	const int ViewedTeam = GameClient()->m_Teams.Team(ViewedId);
	int aFrozen[MAX_CLIENTS];
	int Num = 0;
	for(int ClientId = 0; ClientId < MAX_CLIENTS; ClientId++)
	{
		if(!GameClient()->m_Snap.m_aCharacters[ClientId].m_Active || !IsFrozen(GameClient()->m_aClients[ClientId]))
			continue;
		if(ClientId == ViewedId && !g_Config.m_ClHudFrozenSelf)
			continue;
		if(g_Config.m_ClHudFrozenTeam && GameClient()->m_Teams.Team(ClientId) != ViewedTeam)
			continue;
		aFrozen[Num++] = ClientId;
	}
	if(Num == 0)
		return;

	const CUIRect Area = CHudLayout::DefaultRect(CHudLayout::FROZEN, m_Width);
	const int Shown = std::min(Num, 10);
	const float Slot = std::min(22.0f, Area.w / Shown);
	const float Left = Area.x + Area.w / 2.0f - Slot * Shown / 2.0f;
	for(int i = 0; i < Shown; i++)
	{
		const int ClientId = aFrozen[i];
		const CUIRect Back{Left + i * Slot + 1.0f, Area.y, Slot - 2.0f, Area.h};
		Back.Draw(ColorRGBA(0.1f, 0.3f, 0.55f, 0.45f), IGraphics::CORNER_ALL, 4.0f);
		RenderSmallTee(ClientId, vec2(Back.x + Back.w / 2.0f, Back.y + 9.0f), std::min(16.0f, Slot - 4.0f), 1.0f);

		// the name is cut to the width of its box
		const float FontSize = 4.0f;
		CTextCursor Cursor;
		Cursor.SetPosition(vec2(Back.x + 1.0f, Back.y + Back.h - FontSize - 1.5f));
		Cursor.m_FontSize = FontSize;
		Cursor.m_Flags = TEXTFLAG_RENDER | TEXTFLAG_ELLIPSIS_AT_END;
		Cursor.m_LineWidth = Back.w - 2.0f;
		TextRender()->TextEx(&Cursor, GameClient()->m_aClients[ClientId].m_aName);
	}
	if(Num > Shown)
	{
		char aMore[16];
		str_format(aMore, sizeof(aMore), "+%d", Num - Shown);
		TextRender()->Text(Left + Shown * Slot + 2.0f, Area.y + 8.0f, 6.0f, aMore);
	}
}

void CHud::RenderTeamArrows()
{
	const int ViewedId = ViewedClientId();
	if(ViewedId < 0)
		return;
	float ViewWidth, ViewHeight;
	Graphics()->CalcScreenParams(Graphics()->ScreenAspect(), GameClient()->m_Camera.m_Zoom, &ViewWidth, &ViewHeight);
	const vec2 Center = GameClient()->m_Camera.m_Center;
	const vec2 ViewedPos = GameClient()->m_aClients[ViewedId].m_RenderPos;
	const int ViewedTeam = GameClient()->m_Teams.Team(ViewedId);
	const float Margin = 18.0f;

	for(int ClientId = 0; ClientId < MAX_CLIENTS; ClientId++)
	{
		if(ClientId == ViewedId || !GameClient()->m_Snap.m_aCharacters[ClientId].m_Active)
			continue;
		if(g_Config.m_ClHudArrowsTeam && GameClient()->m_Teams.Team(ClientId) != ViewedTeam)
			continue;
		const vec2 Pos = GameClient()->m_aClients[ClientId].m_RenderPos;
		const vec2 Delta = Pos - Center;
		if(std::fabs(Delta.x) < ViewWidth / 2.0f && std::fabs(Delta.y) < ViewHeight / 2.0f)
			continue;

		// the place on the border of the screen in the direction of the player
		const vec2 Screen(Delta.x / ViewWidth * m_Width, Delta.y / ViewHeight * m_Height);
		const float Fit = std::min((m_Width / 2.0f - Margin) / std::max(std::fabs(Screen.x), 0.001f), (m_Height / 2.0f - Margin) / std::max(std::fabs(Screen.y), 0.001f));
		const vec2 Border = vec2(m_Width / 2.0f, m_Height / 2.0f) + Screen * std::min(Fit, 1.0f);
		const vec2 Dir = normalize(Screen);
		const vec2 Side(-Dir.y, Dir.x);
		const bool Frozen = IsFrozen(GameClient()->m_aClients[ClientId]);

		Graphics()->TextureClear();
		Graphics()->QuadsBegin();
		Graphics()->SetColor(Frozen ? FROZEN_COLOR : ColorRGBA(1.0f, 1.0f, 1.0f, 0.85f));
		const vec2 Tip = Border + Dir * 13.0f;
		const vec2 LeftCorner = Border + Dir * 8.0f + Side * 4.0f;
		const vec2 RightCorner = Border + Dir * 8.0f - Side * 4.0f;
		const IGraphics::CFreeformItem Arrow(Tip.x, Tip.y, LeftCorner.x, LeftCorner.y, RightCorner.x, RightCorner.y, RightCorner.x, RightCorner.y);
		Graphics()->QuadsDrawFreeform(&Arrow, 1);
		Graphics()->QuadsEnd();
		Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);

		RenderSmallTee(ClientId, Border, 13.0f, 0.9f);

		char aDistance[16];
		str_format(aDistance, sizeof(aDistance), "%d", round_to_int(distance(Pos, ViewedPos) / 32.0f));
		TextRender()->Text(Border.x - TextRender()->TextWidth(4.5f, aDistance) / 2.0f, Border.y + 7.0f, 4.5f, aDistance);
	}
}
