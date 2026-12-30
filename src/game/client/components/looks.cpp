#include "looks.h"

#include <base/str.h>

#include <engine/image.h>
#include <engine/shared/config.h>
#include <engine/storage.h>

#include <generated/client_data.h>
#include <generated/protocol.h>

#include <game/client/gameclient.h>

#include <algorithm>
#include <cmath>

static int PackScan(const char *pName, int IsDir, int DirType, void *pUser)
{
	auto *pNames = static_cast<std::vector<std::string> *>(pUser);
	if(IsDir)
	{
		if(pName[0] != '.')
			pNames->emplace_back(pName);
	}
	else if(str_endswith(pName, ".png"))
		pNames->emplace_back(pName, str_length(pName) - 4);
	return 0;
}

std::vector<std::string> CLooks::PackNames() const
{
	std::vector<std::string> vNames;
	Storage()->ListDirectory(IStorage::TYPE_ALL, "assets/game", PackScan, &vNames);
	std::sort(vNames.begin(), vNames.end());
	vNames.erase(std::unique(vNames.begin(), vNames.end()), vNames.end());
	return vNames;
}

void CLooks::UnloadPack()
{
	if(!m_Pack.m_Loaded)
		return;
	Graphics()->UnloadTexture(&m_Pack.m_HookHead);
	Graphics()->UnloadTexture(&m_Pack.m_HookChain);
	for(auto &Texture : m_Pack.m_aWeapons)
		Graphics()->UnloadTexture(&Texture);
	for(auto &aTextures : m_Pack.m_aaMuzzles)
		for(auto &Texture : aTextures)
			Graphics()->UnloadTexture(&Texture);
	m_Pack = SPack();
}

void CLooks::LoadPack()
{
	UnloadPack();
	const char *pName = g_Config.m_ClOthersGunpack;
	if(pName[0] == '\0')
		return;
	char aPath[IO_MAX_PATH_LENGTH];
	CImageInfo Image;
	str_format(aPath, sizeof(aPath), "assets/game/%s.png", pName);
	bool Loaded = Graphics()->LoadPng(Image, aPath, IStorage::TYPE_ALL);
	if(!Loaded)
	{
		str_format(aPath, sizeof(aPath), "assets/game/%s/game.png", pName);
		Loaded = Graphics()->LoadPng(Image, aPath, IStorage::TYPE_ALL);
	}
	if(!Loaded)
		return;
	const CDataSprite *pGrid = &g_pData->m_aSprites[SPRITE_HEALTH_FULL];
	if(!Graphics()->CheckImageDivisibility(aPath, Image, pGrid->m_pSet->m_Gridx, pGrid->m_pSet->m_Gridy, true) || !Graphics()->IsImageFormatRgba(aPath, Image))
	{
		Image.Free();
		return;
	}

	const auto Load = [&](const CDataSprite *pSprite) {
		return pSprite ? Graphics()->LoadSpriteTexture(Image, std::nullopt, pSprite) : IGraphics::CTextureHandle();
	};
	m_Pack.m_HookHead = Load(&g_pData->m_aSprites[SPRITE_HOOK_HEAD]);
	m_Pack.m_HookChain = Load(&g_pData->m_aSprites[SPRITE_HOOK_CHAIN]);
	for(int Weapon = 0; Weapon < NUM_WEAPONS; Weapon++)
	{
		const auto &Info = g_pData->m_Weapons.m_aId[Weapon];
		m_Pack.m_aWeapons[Weapon] = Load(Info.m_pSpriteBody);
		for(int i = 0; i < std::min(Info.m_NumSpriteMuzzles, 3); i++)
			m_Pack.m_aaMuzzles[Weapon][i] = Load(Info.m_aSpriteMuzzles[i]);
	}
	m_Pack.m_Loaded = true;
	Image.Free();
}

void CLooks::OnRender()
{
	// the choice in the settings changed
	if(str_comp(m_aPackName, g_Config.m_ClOthersGunpack) != 0)
	{
		str_copy(m_aPackName, g_Config.m_ClOthersGunpack);
		LoadPack();
	}

	// an arrow over everyone whose hook holds you
	const auto &Snap = GameClient()->m_Snap;
	if(!g_Config.m_ClHookedMarker || Client()->State() != IClient::STATE_ONLINE || Snap.m_LocalClientId < 0 || Snap.m_SpecInfo.m_Active)
		return;
	const float Bounce = std::sin((float)std::fmod(Client()->LocalTime(), 100.0) * 7.0f) * 3.0f;
	Graphics()->TextureClear();
	Graphics()->QuadsBegin();
	for(int ClientId = 0; ClientId < MAX_CLIENTS; ClientId++)
	{
		const auto &Character = Snap.m_aCharacters[ClientId];
		if(ClientId == Snap.m_LocalClientId || !Character.m_Active || Character.m_Cur.m_HookedPlayer != Snap.m_LocalClientId)
			continue;
		const vec2 Tip = GameClient()->m_aClients[ClientId].m_RenderPos + vec2(0.0f, -62.0f + Bounce);
		for(int Pass = 0; Pass < 2; Pass++)
		{
			const float Grow = Pass == 0 ? 3.0f : 0.0f;
			if(Pass == 0)
				Graphics()->SetColor(0.1f, 0.03f, 0.16f, 0.9f);
			else
				Graphics()->SetColor(1.0f, 0.36f, 0.6f, 1.0f);
			const IGraphics::CFreeformItem Item(Tip.x - 12.0f - Grow, Tip.y - 13.0f - Grow * 0.6f, Tip.x + 12.0f + Grow, Tip.y - 13.0f - Grow * 0.6f, Tip.x, Tip.y + Grow, Tip.x, Tip.y + Grow);
			Graphics()->QuadsDrawFreeform(&Item, 1);
		}
	}
	Graphics()->QuadsEnd();
	Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
}

bool CLooks::IsOther(int ClientId) const
{
	return ClientId >= 0 && ClientId < MAX_CLIENTS && ClientId != GameClient()->m_aLocalIds[0] && (!Client()->DummyConnected() || ClientId != GameClient()->m_aLocalIds[1]);
}

bool CLooks::UsesPack(int ClientId) const
{
	return m_Pack.m_Loaded && IsOther(ClientId);
}

IGraphics::CTextureHandle CLooks::HookHead(int ClientId) const
{
	return UsesPack(ClientId) ? m_Pack.m_HookHead : GameClient()->m_GameSkin.m_SpriteHookHead;
}

IGraphics::CTextureHandle CLooks::HookChain(int ClientId) const
{
	return UsesPack(ClientId) ? m_Pack.m_HookChain : GameClient()->m_GameSkin.m_SpriteHookChain;
}

IGraphics::CTextureHandle CLooks::Weapon(int ClientId, int Weapon) const
{
	return UsesPack(ClientId) ? m_Pack.m_aWeapons[Weapon] : GameClient()->m_GameSkin.m_aSpriteWeapons[Weapon];
}

IGraphics::CTextureHandle CLooks::Muzzle(int ClientId, int Weapon, int Index) const
{
	return UsesPack(ClientId) ? m_Pack.m_aaMuzzles[Weapon][Index] : GameClient()->m_GameSkin.m_aaSpriteWeaponsMuzzles[Weapon][Index];
}
