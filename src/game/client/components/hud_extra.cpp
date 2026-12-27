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
#include <game/client/components/players.h>
#include <game/client/gameclient.h>
#include <game/client/render.h>
#include <game/client/ui_rect.h>
#include <game/collision.h>
#include <game/mapitems.h>

#include <algorithm>
#include <cmath>

namespace
{
	const ColorRGBA FROZEN_COLOR(0.72f, 0.86f, 1.0f, 1.0f);
	// the outlines and boxes of these parts of the hud: a very dark violet
	const ColorRGBA FRAME_COLOR(0.34f, 0.16f, 0.52f, 0.95f);
	const ColorRGBA PANEL_COLOR(0.09f, 0.04f, 0.15f, 1.0f);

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

void CHud::RenderSmallTee(int ClientId, vec2 Pos, float Size, float Alpha, bool OwnSkin)
{
	const CGameClient::CClientData &Data = GameClient()->m_aClients[ClientId];
	// a frozen tee looks like in the game: a ninja which has its eyes closed
	const bool Frozen = !OwnSkin && IsFrozen(Data);
	CTeeRenderInfo Info = Data.m_RenderInfo;
	// like in the game a frozen tee becomes a ninja, unless that is switched off
	const auto &pNinja = GameClient()->m_Players.NinjaTeeRenderInfo();
	if(Frozen && g_Config.m_ClShowNinja && !GameClient()->m_GameInfo.m_NoSkinChangeForFrozen && pNinja)
	{
		const bool TeamPlay = GameClient()->IsTeamPlay();
		Info.m_aSixup[g_Config.m_ClDummy].Reset();
		Info.ApplySkin(pNinja->TeeRenderInfo());
		Info.m_CustomColoredSkin = TeamPlay;
		if(!TeamPlay)
		{
			Info.m_ColorBody = ColorRGBA(1.0f, 1.0f, 1.0f);
			Info.m_ColorFeet = ColorRGBA(1.0f, 1.0f, 1.0f);
		}
	}
	Info.m_Size = Size;
	RenderTools()->RenderTee(CAnimState::GetIdle(), &Info, Frozen ? EMOTE_BLINK : EMOTE_NORMAL, vec2(1.0f, 0.0f), Pos, Alpha);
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
	const float Now = Client()->LocalTime();
	if(Input()->KeyPress(KEY_MOUSE_WHEEL_UP))
		m_WheelUpTime = Now;
	if(Input()->KeyPress(KEY_MOUSE_WHEEL_DOWN))
		m_WheelDownTime = Now;

	const int Style = std::clamp(g_Config.m_ClHudKeysMouse, 0, 2);
	constexpr float MOUSE_W = 33.0f, MOUSE_H = 46.0f, SPLIT = 19.0f, GAP = 1.0f, WHEEL_HALF = 2.5f;
	const float TopRadius = Style == 1 ? 16.5f : Style == 2 ? 1.0f :
								  8.0f;
	const float BottomRadius = Style == 1 ? 16.5f : Style == 2 ? 1.0f :
								     12.0f;
	const float Left = Area.x + 76.0f, Top = Area.y;
	const float Center = Left + MOUSE_W / 2.0f;
	// how far the outline is pulled in at height Y
	const auto Inset = [&](float Y) {
		const float Radius = Y < TopRadius ? TopRadius : BottomRadius;
		const float Into = std::max(TopRadius - Y, Y - (MOUSE_H - BottomRadius));
		if(Into <= 0.0f)
			return 0.0f;
		return Radius - std::sqrt(std::max(0.0f, Radius * Radius - Into * Into));
	};
	// fills the part between the heights Y0 and Y1, Side -1 is left of the wheel, 1 right of it, 0 the whole width
	const auto Fill = [&](float Y0, float Y1, int Side, ColorRGBA Color, float Move) {
		Graphics()->TextureClear();
		Graphics()->QuadsBegin();
		Graphics()->SetColor(Color);
		const int Steps = (int)std::ceil((Y1 - Y0) * 2.0f);
		for(int i = 0; i < Steps; i++)
		{
			const float A = Y0 + (Y1 - Y0) * i / Steps, B = Y0 + (Y1 - Y0) * (i + 1) / Steps;
			const float LeftA = Side > 0 ? Center + WHEEL_HALF + GAP : Left + Inset(A);
			const float LeftB = Side > 0 ? Center + WHEEL_HALF + GAP : Left + Inset(B);
			const float RightA = Side < 0 ? Center - WHEEL_HALF - GAP : Left + MOUSE_W - Inset(A);
			const float RightB = Side < 0 ? Center - WHEEL_HALF - GAP : Left + MOUSE_W - Inset(B);
			const IGraphics::CFreeformItem Item(LeftA, Top + A + Move, RightA, Top + A + Move, LeftB, Top + B + Move, RightB, Top + B + Move);
			Graphics()->QuadsDrawFreeform(&Item, 1);
		}
		Graphics()->QuadsEnd();
		Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
	};
	for(int Button = 0; Button < 2; Button++)
	{
		const bool Pressed = Input()->KeyIsPressed(Button == 0 ? KEY_MOUSE_1 : KEY_MOUSE_2);
		Fill(0.0f, SPLIT - GAP, Button == 0 ? -1 : 1, Pressed ? Active : Idle, Pressed ? 0.6f : 0.0f);
		const char *pLabel = Button == 0 ? "L" : "R";
		const float LabelX = Center + (Button == 0 ? -1.0f : 1.0f) * 9.0f;
		TextRender()->Text(LabelX - TextRender()->TextWidth(6.0f, pLabel) / 2.0f, Top + 7.0f, 6.0f, pLabel);
	}
	Fill(SPLIT, MOUSE_H, 0, Idle, 0.0f);

	// the wheel between the buttons, its upper or lower half flashes when it is turned
	const bool Middle = Input()->KeyIsPressed(KEY_MOUSE_3);
	const bool WheelUp = Now - m_WheelUpTime < 0.15f, WheelDown = Now - m_WheelDownTime < 0.15f;
	const float WheelRound = Style == 2 ? 0.0f : WHEEL_HALF;
	const CUIRect Wheel{Center - WHEEL_HALF, Top + 3.0f, WHEEL_HALF * 2.0f, 13.0f};
	Wheel.Draw(Middle ? Active : Idle, IGraphics::CORNER_ALL, WheelRound);
	if(!Middle && (WheelUp || WheelDown))
	{
		const CUIRect Half{Wheel.x, WheelUp ? Wheel.y : Wheel.y + Wheel.h / 2.0f, Wheel.w, Wheel.h / 2.0f};
		Half.Draw(Active, WheelUp ? IGraphics::CORNER_T : IGraphics::CORNER_B, WheelRound);
	}

	const int SideCorners = Style == 2 ? IGraphics::CORNER_NONE : IGraphics::CORNER_ALL;
	const CUIRect Upper{Left - 3.5f, Top + 20.0f, 2.5f, 7.0f}, Lower{Left - 3.5f, Top + 28.0f, 2.5f, 7.0f};
	Upper.Draw(Input()->KeyIsPressed(KEY_MOUSE_5) ? Active : Idle, SideCorners, 1.2f);
	Lower.Draw(Input()->KeyIsPressed(KEY_MOUSE_4) ? Active : Idle, SideCorners, 1.2f);

	// a dot which shows where you aim
	vec2 Aim = GameClient()->m_Controls.m_aMousePos[g_Config.m_ClDummy];
	const float Length = length(Aim);
	if(Length > 0.0001f)
		Aim = Aim / Length * 9.0f * std::min(1.0f, Length / 200.0f);
	const CUIRect Dot{Center + Aim.x - 2.0f, Top + 32.0f + Aim.y - 2.0f, 4.0f, 4.0f};
	Dot.Draw(Active, Style == 2 ? IGraphics::CORNER_NONE : IGraphics::CORNER_ALL, 2.0f);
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
		// the pictures of the weapons are drawn on their own
		if(Tile <= 0 || Tile > 255 || (Tile >= ENTITY_OFFSET && g_Config.m_ClHudRadarItems))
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
	// like zooming out it is only there where the server allows to see further than the screen
	if(ViewedId < 0 || !GameClient()->m_Camera.ZoomAllowed())
		return;
	const CUIRect Area = CHudLayout::DefaultRect(CHudLayout::RADAR, m_Width);
	const bool Spectating = GameClient()->m_Snap.m_SpecInfo.m_Active;
	const vec2 Center = Spectating ? GameClient()->m_Camera.m_Center : GameClient()->m_LocalCharacterPos;
	const int Range = g_Config.m_ClHudRadarRange;
	const float Cell = Area.w / (2.0f * Range);

	const CUIRect Frame{Area.x - 2.0f, Area.y - 2.0f, Area.w + 4.0f, Area.h + 4.0f};
	Frame.Draw(FRAME_COLOR, IGraphics::CORNER_ALL, 5.0f);
	Area.Draw(ColorRGBA(PANEL_COLOR.r, PANEL_COLOR.g, PANEL_COLOR.b, 1.0f), IGraphics::CORNER_ALL, 3.0f);
	// the darker the background is set, the less the frame color shines through
	Area.Draw(ColorRGBA(0.45f, 0.4f, 0.6f, 0.45f * (1.0f - g_Config.m_ClHudRadarBack / 100.0f)), IGraphics::CORNER_ALL, 3.0f);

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

	if(g_Config.m_ClHudRadarMap && g_Config.m_ClHudRadarItems)
		RenderRadarItems(Area, Center / 32.0f, Range);

	const int ViewedTeam = GameClient()->m_Teams.Team(ViewedId);
	const float TeeSize = 9.0f * g_Config.m_ClHudRadarTeeSize / 100.0f;
	const auto DrawPlayer = [&](int ClientId, vec2 Pos, float Alpha, bool Own) {
		if(g_Config.m_ClHudRadarTees == 1)
		{
			const float R = TeeSize * 0.3f;
			const ColorRGBA Color = Own ? ColorRGBA(0.45f, 1.0f, 0.5f, Alpha) : IsFrozen(GameClient()->m_aClients[ClientId]) ? FROZEN_COLOR.WithAlpha(Alpha) :
																	   ColorRGBA(0.85f, 0.55f, 1.0f, Alpha);
			CUIRect{Pos.x - R - 0.8f, Pos.y - R - 0.8f, 2.0f * R + 1.6f, 2.0f * R + 1.6f}.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, Alpha), IGraphics::CORNER_ALL, R + 0.8f);
			CUIRect{Pos.x - R, Pos.y - R, 2.0f * R, 2.0f * R}.Draw(Color, IGraphics::CORNER_ALL, R);
		}
		else
			RenderSmallTee(ClientId, Pos, TeeSize, Alpha);
		if(g_Config.m_ClHudRadarNames && !Own)
		{
			const char *pName = GameClient()->m_aClients[ClientId].m_aName;
			TextRender()->Text(Pos.x - TextRender()->TextWidth(3.5f, pName) / 2.0f, Pos.y - TeeSize / 2.0f - 4.2f, 3.5f, pName);
		}
	};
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
		DrawPlayer(ClientId, Pos, Outside ? 0.55f : 1.0f, false);
	}

	// yourself in the middle
	if(GameClient()->m_Snap.m_aCharacters[ViewedId].m_Active)
	{
		const vec2 Delta = (GameClient()->m_aClients[ViewedId].m_RenderPos - Center) / 32.0f * Cell;
		if(std::max(std::fabs(Delta.x), std::fabs(Delta.y)) < Area.w / 2.0f - 3.0f)
			DrawPlayer(ViewedId, Area.Center() + Delta, 1.0f, true);
	}
}

// weapons, hearts and shields which the map places around
void CHud::RenderRadarItems(const CUIRect &Area, vec2 CenterTile, int Range)
{
	const CCollision *pCollision = Collision();
	const int Width = pCollision->GetWidth();
	const int Height = pCollision->GetHeight();
	const float Cell = Area.w / (2.0f * Range);
	const float Size = std::max(Cell * 1.7f, 4.5f);
	const CGameClient::CGameSkin &Skin = GameClient()->m_GameSkin;
	const int FirstX = std::max(0, (int)std::floor(CenterTile.x) - Range), LastX = std::min(Width - 1, (int)std::floor(CenterTile.x) + Range);
	const int FirstY = std::max(0, (int)std::floor(CenterTile.y) - Range), LastY = std::min(Height - 1, (int)std::floor(CenterTile.y) + Range);
	int Num = 0;
	for(int y = FirstY; y <= LastY && Num < 120; y++)
	{
		for(int x = FirstX; x <= LastX && Num < 120; x++)
		{
			const int Index = y * Width + x;
			for(int Layer = 0; Layer < 2; Layer++)
			{
				const int Entity = (Layer == 0 ? pCollision->GetTileIndex(Index) : pCollision->GetFrontTileIndex(Index)) - ENTITY_OFFSET;
				IGraphics::CTextureHandle Texture;
				float Wide = 1.0f;
				switch(Entity)
				{
				case ENTITY_HEALTH_1: Texture = Skin.m_SpritePickupHealth; break;
				case ENTITY_ARMOR_1: Texture = Skin.m_SpritePickupArmor; break;
				case ENTITY_ARMOR_SHOTGUN: Texture = Skin.m_SpritePickupArmorShotgun; break;
				case ENTITY_ARMOR_GRENADE: Texture = Skin.m_SpritePickupArmorGrenade; break;
				case ENTITY_ARMOR_NINJA: Texture = Skin.m_SpritePickupArmorNinja; break;
				case ENTITY_ARMOR_LASER: Texture = Skin.m_SpritePickupArmorLaser; break;
				case ENTITY_WEAPON_SHOTGUN: Texture = Skin.m_SpritePickupShotgun, Wide = 2.2f; break;
				case ENTITY_WEAPON_GRENADE: Texture = Skin.m_SpritePickupGrenade, Wide = 1.8f; break;
				case ENTITY_WEAPON_LASER: Texture = Skin.m_SpritePickupLaser, Wide = 2.0f; break;
				case ENTITY_POWERUP_NINJA: Texture = Skin.m_SpritePickupNinja, Wide = 2.6f; break;
				default: continue;
				}
				const float W = Size * Wide * 0.8f, H = Size * 0.8f;
				const float PosX = Area.x + Area.w / 2.0f + (x + 0.5f - CenterTile.x) * Cell;
				const float PosY = Area.y + Area.h / 2.0f + (y + 0.5f - CenterTile.y) * Cell;
				if(!Texture.IsValid() || PosX - W / 2.0f < Area.x || PosX + W / 2.0f > Area.x + Area.w || PosY - H / 2.0f < Area.y || PosY + H / 2.0f > Area.y + Area.h)
					continue;
				Graphics()->TextureSet(Texture);
				Graphics()->QuadsBegin();
				Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
				IGraphics::CQuadItem Item(PosX, PosY, W, H);
				Graphics()->QuadsDraw(&Item, 1);
				Graphics()->QuadsEnd();
				Num++;
			}
		}
	}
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
	const float Left = Area.x + Area.w - Slot * Shown;
	for(int i = 0; i < Shown; i++)
	{
		const int ClientId = aFrozen[i];
		const CUIRect Back{Left + i * Slot + 1.0f, Area.y, Slot - 2.0f, Area.h};
		CUIRect Inner;
		Back.Draw(FRAME_COLOR, IGraphics::CORNER_ALL, 4.0f);
		Back.Margin(1.0f, &Inner);
		Inner.Draw(PANEL_COLOR.WithAlpha(0.85f), IGraphics::CORNER_ALL, 3.0f);
		RenderSmallTee(ClientId, vec2(Back.x + Back.w / 2.0f, Back.y + 9.0f), std::min(16.0f, Slot - 4.0f), 1.0f, true);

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
		TextRender()->Text(Left - TextRender()->TextWidth(6.0f, aMore) - 2.0f, Area.y + 8.0f, 6.0f, aMore);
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
		// a violet arrow with a dark edge, it turns icy when the player is frozen
		for(int Pass = 0; Pass < 2; Pass++)
		{
			const float Grow = Pass == 0 ? 1.4f : 0.0f;
			Graphics()->SetColor(Pass == 0 ? PANEL_COLOR : Frozen ? FROZEN_COLOR :
										ColorRGBA(0.72f, 0.45f, 1.0f, 1.0f));
			const vec2 Tip = Border + Dir * (15.0f + Grow * 1.6f);
			const vec2 LeftCorner = Border + Dir * (9.5f - Grow) + Side * (4.5f + Grow);
			const vec2 RightCorner = Border + Dir * (9.5f - Grow) - Side * (4.5f + Grow);
			const IGraphics::CFreeformItem Arrow(Tip.x, Tip.y, LeftCorner.x, LeftCorner.y, RightCorner.x, RightCorner.y, RightCorner.x, RightCorner.y);
			Graphics()->QuadsDrawFreeform(&Arrow, 1);
		}
		Graphics()->QuadsEnd();
		Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);

		CUIRect{Border.x - 9.5f, Border.y - 9.5f, 19.0f, 19.0f}.Draw(FRAME_COLOR, IGraphics::CORNER_ALL, 9.5f);
		CUIRect{Border.x - 8.3f, Border.y - 8.3f, 16.6f, 16.6f}.Draw(PANEL_COLOR.WithAlpha(0.85f), IGraphics::CORNER_ALL, 8.3f);
		RenderSmallTee(ClientId, Border, 13.0f, 1.0f);

		char aDistance[16];
		str_format(aDistance, sizeof(aDistance), "%d", round_to_int(distance(Pos, ViewedPos) / 32.0f));
		TextRender()->Text(Border.x - TextRender()->TextWidth(4.5f, aDistance) / 2.0f, Border.y + 10.0f, 4.5f, aDistance);
	}
}

// the own text in the middle of the screen when everyone else of your team is frozen
void CHud::RenderLastAlive()
{
	const int ViewedId = ViewedClientId();
	if(ViewedId < 0 || g_Config.m_ClHudLastAliveText[0] == '\0' || !GameClient()->m_Snap.m_aCharacters[ViewedId].m_Active || IsFrozen(GameClient()->m_aClients[ViewedId]))
		return;
	const bool TeamPlay = GameClient()->IsTeamPlay();
	const auto TeamOf = [&](int ClientId) { return TeamPlay ? GameClient()->m_aClients[ClientId].m_Team : GameClient()->m_Teams.Team(ClientId); };
	const int Team = TeamOf(ViewedId);
	int Mates = 0;
	for(int ClientId = 0; ClientId < MAX_CLIENTS; ClientId++)
	{
		if(ClientId == ViewedId || !GameClient()->m_Snap.m_apPlayerInfos[ClientId] || GameClient()->m_aClients[ClientId].m_Team == TEAM_SPECTATORS || TeamOf(ClientId) != Team)
			continue;
		// someone who is not seen is not known to be frozen
		if(!GameClient()->m_Snap.m_aCharacters[ClientId].m_Active || !IsFrozen(GameClient()->m_aClients[ClientId]))
			return;
		Mates++;
	}
	if(Mates == 0)
		return;
	const float FontSize = 10.0f * g_Config.m_ClHudLastAliveSize / 100.0f;
	const float Pulse = 0.85f + 0.15f * std::sin((float)std::fmod(Client()->LocalTime(), 1000.0f) * 5.0f);
	const float Width = TextRender()->TextWidth(FontSize, g_Config.m_ClHudLastAliveText);
	TextRender()->TextColor(color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClHudLastAliveColor)).WithAlpha(Pulse));
	TextRender()->Text((m_Width - Width) / 2.0f, 34.0f, FontSize, g_Config.m_ClHudLastAliveText);
	TextRender()->TextColor(TextRender()->DefaultTextColor());
}
