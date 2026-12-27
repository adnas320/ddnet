#ifndef GAME_CLIENT_COMPONENTS_HOLIDAY_H
#define GAME_CLIENT_COMPONENTS_HOLIDAY_H

#include <base/vmath.h>

#include <game/client/component.h>

// Things which the client puts on the floor of the map (fir trees, snowmen and more) and the pet which
// follows the own tee. Both are only visible for you.
class CHoliday : public CComponent
{
	struct CDecor
	{
		vec2 m_Pos; // middle of the floor under the thing
		int m_Type;
		int m_Seed;
	};
	static constexpr int MAX_DECOR = 600;
	CDecor m_aDecor[MAX_DECOR];
	int m_NumDecor = 0;
	// the settings for which the places were chosen
	int m_PlacedMask = -1;
	int m_PlacedGap = -1;

	bool m_PetActive = false;
	int m_PetOwner = -1;
	vec2 m_PetPos = vec2(0.0f, 0.0f);
	float m_PetFacing = 1.0f;
	float m_PetWalk = 0.0f;
	float m_PetStep = 0.0f;

	void Place();
	bool IsFree(int x, int y) const;
	void RenderPet();

public:
	int Sizeof() const override { return sizeof(*this); }
	void OnMapLoad() override;
	void OnRender() override;
};

#endif
