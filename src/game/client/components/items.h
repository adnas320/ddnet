/* (c) Magnus Auvinen. See licence.txt in the root of the distribution for more information. */
/* If you are missing that file, acquire a complete release at teeworlds.com.                */
#ifndef GAME_CLIENT_COMPONENTS_ITEMS_H
#define GAME_CLIENT_COMPONENTS_ITEMS_H

#include <base/color.h>

#include <generated/protocol.h>

#include <game/client/component.h>
#include <game/client/components/visuals.h>

class CProjectileData;
class CLaserData;
class CScreenRect;

class CItems : public CComponent
{
	void RenderProjectile(const CProjectileData *pCurrent, int ItemId, const CScreenRect &ScreenRect);
	void RenderPickup(const CNetObj_Pickup *pPrev, const CNetObj_Pickup *pCurrent, bool IsPredicted, int Flags);
	void RenderFlags();
	void RenderFlag(const CNetObj_Flag *pPrev, const CNetObj_Flag *pCurrent, const CNetObj_GameData *pPrevGameData, const CNetObj_GameData *pCurGameData);
	void RenderLaser(const CLaserData *pCurrent, bool IsPredicted = false);

	int m_ItemsQuadContainerIndex;

	// light of the grenades which were drawn lately, it fades after the grenade is gone
	struct CGlowMemory
	{
		bool m_Used = false;
		bool m_Seen = false;
		int m_Id = 0;
		float m_Gone = 0.0f;
		float m_Alpha = 1.0f;
		vec2 m_Pos = vec2(0.0f, 0.0f);
		vec2 m_aTail[CVisuals::MAX_GLOW_TAIL];
		int m_NumTail = 0;
	};
	static constexpr int MAX_GLOW_MEMORY = 48;
	CGlowMemory m_aGlowMemory[MAX_GLOW_MEMORY];
	void RememberGlow(int ItemId, vec2 Pos, const vec2 *pTail, int NumTail, float Alpha);
	void RenderGoneGlows();

public:
	int Sizeof() const override { return sizeof(*this); }
	void OnRender() override;
	void OnInit() override;

	void ReconstructSmokeTrail(const CProjectileData *pCurrent, int DestroyTick);
	void RenderLaser(vec2 From, vec2 Pos, ColorRGBA OuterColor, ColorRGBA InnerColor, float TicksBody, float TicksHead, int Type) const;

private:
	int m_BlueFlagOffset;
	int m_RedFlagOffset;
	int m_PickupHealthOffset;
	int m_PickupArmorOffset;
	int m_PickupFreezeOffset;
	int m_aPickupWeaponOffset[NUM_WEAPONS];
	int m_PickupNinjaOffset;
	int m_aPickupWeaponArmorOffset[4];
	int m_aProjectileOffset[NUM_WEAPONS];
	int m_aParticleSplatOffset[3];
	int m_DoorHeadOffset;
	int m_PulleyHeadOffset;
	int m_FreezeHeadOffset;
};

#endif
