#ifndef GAME_CLIENT_COMPONENTS_LOOKS_H
#define GAME_CLIENT_COMPONENTS_LOOKS_H

#include <engine/graphics.h>

#include <game/client/component.h>

#include <string>
#include <vector>

// How the other players look on this client only: a gunpack and a skin of your choice can be put on
// them, and the ones whose hook holds you are marked. Nothing of this is seen by anyone else.
class CLooks : public CComponent
{
	// the parts of a gunpack which are seen in the hands and on the hooks of players
	struct SPack
	{
		IGraphics::CTextureHandle m_HookHead;
		IGraphics::CTextureHandle m_HookChain;
		IGraphics::CTextureHandle m_aWeapons[6];
		IGraphics::CTextureHandle m_aaMuzzles[6][3];
		bool m_Loaded = false;
	};
	SPack m_Pack;
	char m_aPackName[64] = "";

	void UnloadPack();
	void LoadPack();
	bool UsesPack(int ClientId) const;

public:
	int Sizeof() const override { return sizeof(*this); }
	void OnRender() override;

	// whether this is a player other than yourself and your dummy
	bool IsOther(int ClientId) const;

	// the textures with which the given player is drawn
	IGraphics::CTextureHandle HookHead(int ClientId) const;
	IGraphics::CTextureHandle HookChain(int ClientId) const;
	IGraphics::CTextureHandle Weapon(int ClientId, int Weapon) const;
	IGraphics::CTextureHandle Muzzle(int ClientId, int Weapon, int Index) const;

	// the names of the gunpacks which are in the folder assets/game
	std::vector<std::string> PackNames() const;
};

#endif
