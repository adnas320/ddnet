#include "gameclient.h"

#include <base/vmath.h>

#include <engine/client.h>
#include <engine/shared/config.h>

#include <generated/protocol.h>

#include <game/client/components/spectator.h>

#include <algorithm>
#include <cmath>

void CGameClient::ResetMultiView()
{
	m_Camera.SetZoom(CCamera::ZoomStepsToValue(g_Config.m_ClDefaultZoom - 10), g_Config.m_ClSmoothZoomTime, true);
	m_MultiViewPersonalZoom = 0.0f;
	m_MultiViewActivated = false;
	m_MultiView.m_Solo = false;
	m_MultiView.m_IsInit = false;
	m_MultiView.m_Teleported = false;
	m_MultiView.m_OldCameraDistance = 0.0f;
}

int CGameClient::FindFirstMultiViewId()
{
	int ClientId = -1;
	for(int i = 0; i < MAX_CLIENTS; i++)
	{
		if(m_aMultiViewId[i] && !m_MultiView.m_aVanish[i])
			return i;
	}
	return ClientId;
}

void CGameClient::CleanMultiViewId(int ClientId)
{
	if(ClientId >= MAX_CLIENTS || ClientId < 0)
		return;

	m_aMultiViewId[ClientId] = false;
	m_MultiView.m_aLastFreeze[ClientId] = 0.0f;
	m_MultiView.m_aVanish[ClientId] = false;
}

bool CGameClient::InitMultiView(int Team)
{
	float Width, Height;
	CleanMultiViewIds();
	m_MultiView.m_IsInit = true;

	// get the current view coordinates
	Graphics()->CalcScreenParams(Graphics()->ScreenAspect(), m_Camera.m_Zoom, &Width, &Height);
	vec2 AxisX = vec2(m_Camera.m_Center.x - (Width / 2.0f), m_Camera.m_Center.x + (Width / 2.0f));
	vec2 AxisY = vec2(m_Camera.m_Center.y - (Height / 2.0f), m_Camera.m_Center.y + (Height / 2.0f));

	if(Team > 0)
	{
		m_MultiViewTeam = Team;
		for(int ClientId = 0; ClientId < MAX_CLIENTS; ClientId++)
			m_aMultiViewId[ClientId] = m_Teams.Team(ClientId) == Team;
	}
	else
	{
		// we want to allow spectating players in teams directly if there is no other team on screen
		// to do that, -1 is used temporarily for "we don't know which team to spectate yet"
		m_MultiViewTeam = -1;

		int Count = 0;
		for(int ClientId = 0; ClientId < MAX_CLIENTS; ClientId++)
		{
			vec2 PlayerPos;

			// get the position of the player
			if(m_Snap.m_aCharacters[ClientId].m_Active)
				PlayerPos = vec2(m_Snap.m_aCharacters[ClientId].m_Cur.m_X, m_Snap.m_aCharacters[ClientId].m_Cur.m_Y);
			else if(m_aClients[ClientId].m_Spec)
				PlayerPos = m_aClients[ClientId].m_SpecChar;
			else
				continue;

			if(PlayerPos.x == 0 || PlayerPos.y == 0)
				continue;

			// skip players that aren't in view
			if(PlayerPos.x <= AxisX.x || PlayerPos.x >= AxisX.y || PlayerPos.y <= AxisY.x || PlayerPos.y >= AxisY.y)
				continue;

			if(m_MultiViewTeam == -1)
			{
				// use the current player's team for now, but it might switch to team 0 if any other team is found
				m_MultiViewTeam = m_Teams.Team(ClientId);
			}
			else if(m_MultiViewTeam != 0 && m_Teams.Team(ClientId) != m_MultiViewTeam)
			{
				// mismatched teams; remove all previously added players again and switch to team 0 instead
				std::fill_n(m_aMultiViewId, ClientId, false);
				m_MultiViewTeam = 0;
			}

			m_aMultiViewId[ClientId] = true;
			Count++;
		}

		// might still be -1 if not a single player was in view; fallback to team 0 in that case
		if(m_MultiViewTeam == -1)
			m_MultiViewTeam = 0;

		// we are spectating only one player
		m_MultiView.m_Solo = Count == 1;
	}

	if(IsMultiViewIdSet())
	{
		int SpectatorId = m_Snap.m_SpecInfo.m_SpectatorId;
		int NewSpectatorId = -1;

		vec2 CurPosition = m_Camera.m_Center;
		if(SpectatorId != SPEC_FREEVIEW && m_Snap.m_aCharacters[SpectatorId].m_Active)
		{
			const CNetObj_Character &CurCharacter = m_Snap.m_aCharacters[SpectatorId].m_Cur;
			CurPosition.x = CurCharacter.m_X;
			CurPosition.y = CurCharacter.m_Y;
		}

		int ClosestDistance = std::numeric_limits<int>::max();
		for(int ClientId = 0; ClientId < MAX_CLIENTS; ClientId++)
		{
			if(!m_Snap.m_apPlayerInfos[ClientId] || m_Snap.m_apPlayerInfos[ClientId]->m_Team == TEAM_SPECTATORS || m_Teams.Team(ClientId) != m_MultiViewTeam)
				continue;

			vec2 PlayerPos;
			if(m_Snap.m_aCharacters[ClientId].m_Active)
				PlayerPos = vec2(m_aClients[ClientId].m_RenderPos.x, m_aClients[ClientId].m_RenderPos.y);
			else if(m_aClients[ClientId].m_Spec) // tee is in spec
				PlayerPos = m_aClients[ClientId].m_SpecChar;
			else
				continue;

			int Distance = distance(CurPosition, PlayerPos);
			if(NewSpectatorId == -1 || Distance < ClosestDistance)
			{
				NewSpectatorId = ClientId;
				ClosestDistance = Distance;
			}
		}

		if(NewSpectatorId > -1)
			m_Spectator.Spectate(NewSpectatorId);
	}

	return IsMultiViewIdSet();
}

void CGameClient::HandleMultiView()
{
	bool IsTeamZero = IsMultiViewIdSet();
	bool Init = false;
	vec2 MinPos, MaxPos;
	float SumVel = 0.0f;
	int AmountPlayers = 0;

	for(int ClientId = 0; ClientId < MAX_CLIENTS; ClientId++)
	{
		// look at players who are vanished
		if(m_MultiView.m_aVanish[ClientId])
		{
			// not in freeze anymore and the delay is over
			if(m_MultiView.m_aLastFreeze[ClientId] + 6.0f <= Client()->LocalTime() && m_aClients[ClientId].m_FreezeEnd == 0)
			{
				m_MultiView.m_aVanish[ClientId] = false;
				m_MultiView.m_aLastFreeze[ClientId] = 0.0f;
			}
		}

		// we look at team 0 and the player is not in the spec list
		if(IsTeamZero && !m_aMultiViewId[ClientId])
			continue;

		// player is vanished
		if(m_MultiView.m_aVanish[ClientId])
			continue;

		// the player is not in the team we are spectating
		if(m_Teams.Team(ClientId) != m_MultiViewTeam)
			continue;

		vec2 PlayerPos;
		if(m_Snap.m_aCharacters[ClientId].m_Active)
			PlayerPos = m_aClients[ClientId].m_RenderPos;
		else if(m_aClients[ClientId].m_Spec) // tee is in spec
			PlayerPos = m_aClients[ClientId].m_SpecChar;
		else
			continue;

		// player is far away and frozen
		if(distance(m_MultiView.m_OldPos, PlayerPos) > 1100 && m_aClients[ClientId].m_FreezeEnd != 0)
		{
			// check if the player is frozen for more than 3 seconds, if so vanish them
			if(m_MultiView.m_aLastFreeze[ClientId] == 0.0f)
			{
				m_MultiView.m_aLastFreeze[ClientId] = Client()->LocalTime();
			}
			else if(m_MultiView.m_aLastFreeze[ClientId] + 3.0f <= Client()->LocalTime())
			{
				m_MultiView.m_aVanish[ClientId] = true;
				// player we want to be vanished is our "main" tee, so lets switch the tee
				if(ClientId == m_Snap.m_SpecInfo.m_SpectatorId)
					m_Spectator.Spectate(FindFirstMultiViewId());
			}
		}
		else if(m_MultiView.m_aLastFreeze[ClientId] != 0)
		{
			m_MultiView.m_aLastFreeze[ClientId] = 0;
		}

		// set the minimum and maximum position
		if(!Init)
		{
			MinPos = PlayerPos;
			MaxPos = PlayerPos;
			Init = true;
		}
		else
		{
			MinPos.x = std::min(MinPos.x, PlayerPos.x);
			MaxPos.x = std::max(MaxPos.x, PlayerPos.x);
			MinPos.y = std::min(MinPos.y, PlayerPos.y);
			MaxPos.y = std::max(MaxPos.y, PlayerPos.y);
		}

		// sum up the velocity of all players we are spectating
		const CNetObj_Character &CurrentCharacter = m_Snap.m_aCharacters[ClientId].m_Cur;
		SumVel += length(vec2(CurrentCharacter.m_VelX / 256.0f, CurrentCharacter.m_VelY / 256.0f)) * 50.0f / 32.0f;
		AmountPlayers++;
	}

	// if we have found no players, we disable multi view
	if(AmountPlayers == 0)
	{
		if(m_MultiView.m_SecondChance == 0.0f)
		{
			m_MultiView.m_SecondChance = Client()->LocalTime() + 0.3f;
		}
		else if(m_MultiView.m_SecondChance < Client()->LocalTime())
		{
			ResetMultiView();
		}
		return;
	}
	else if(m_MultiView.m_SecondChance != 0.0f)
	{
		m_MultiView.m_SecondChance = 0.0f;
	}

	// if we only have one tee that's in the list, we activate solo-mode
	m_MultiView.m_Solo = std::count(std::begin(m_aMultiViewId), std::end(m_aMultiViewId), true) == 1;

	vec2 TargetPos = vec2((MinPos.x + MaxPos.x) / 2.0f, (MinPos.y + MaxPos.y) / 2.0f);
	// dont hide the position hud if its only one player
	m_MultiViewShowHud = AmountPlayers == 1;
	// get the average velocity
	float AvgVel = std::clamp(SumVel / AmountPlayers, 0.0f, 1000.0f);

	if(m_MultiView.m_OldPersonalZoom == m_MultiViewPersonalZoom)
		m_Camera.SetZoom(CalculateMultiViewZoom(MinPos, MaxPos, AvgVel), g_Config.m_ClMultiViewZoomSmoothness, false);
	else
		m_Camera.SetZoom(CalculateMultiViewZoom(MinPos, MaxPos, AvgVel), 50, false);

	m_Snap.m_SpecInfo.m_Position = m_MultiView.m_OldPos + ((TargetPos - m_MultiView.m_OldPos) * CalculateMultiViewMultiplier(TargetPos));
	m_MultiView.m_OldPos = m_Snap.m_SpecInfo.m_Position;
	m_Snap.m_SpecInfo.m_UsePosition = true;
}

bool CGameClient::IsMultiViewIdSet()
{
	return std::any_of(std::begin(m_aMultiViewId), std::end(m_aMultiViewId), [](bool IsSet) { return IsSet; });
}

void CGameClient::CleanMultiViewIds()
{
	std::fill(std::begin(m_aMultiViewId), std::end(m_aMultiViewId), false);
	std::fill(std::begin(m_MultiView.m_aLastFreeze), std::end(m_MultiView.m_aLastFreeze), 0.0f);
	std::fill(std::begin(m_MultiView.m_aVanish), std::end(m_MultiView.m_aVanish), false);
}

float CGameClient::CalculateMultiViewMultiplier(vec2 TargetPos)
{
	float MaxCameraDist = 200.0f;
	float MinCameraDist = 20.0f;
	float MaxVel = g_Config.m_ClMultiViewSensitivity / 150.0f;
	float MinVel = 0.007f;
	float CurrentCameraDistance = distance(m_MultiView.m_OldPos, TargetPos);
	float UpperLimit = 1.0f;

	if(m_MultiView.m_Teleported && CurrentCameraDistance <= 100.0f)
		m_MultiView.m_Teleported = false;

	// somebody got teleported very likely
	if((m_MultiView.m_Teleported || CurrentCameraDistance - m_MultiView.m_OldCameraDistance > 100.0f) && m_MultiView.m_OldCameraDistance != 0.0f)
	{
		UpperLimit = 0.1f; // dont try to compensate it by flickering
		m_MultiView.m_Teleported = true;
	}
	m_MultiView.m_OldCameraDistance = CurrentCameraDistance;

	return std::clamp(MapValue(MaxCameraDist, MinCameraDist, MaxVel, MinVel, CurrentCameraDistance), MinVel, UpperLimit);
}

float CGameClient::CalculateMultiViewZoom(vec2 MinPos, vec2 MaxPos, float Vel)
{
	float Ratio = Graphics()->ScreenAspect();
	float ZoomX = 0.0f, ZoomY;

	// only calc two axis if the aspect ratio is not 1:1
	if(Ratio != 1.0f)
		ZoomX = (0.001309f - 0.000328f * Ratio) * (MaxPos.x - MinPos.x) + (0.741413f - 0.032959f * Ratio);

	// calculate the according zoom with linear function
	ZoomY = 0.001309f * (MaxPos.y - MinPos.y) + 0.741413f;
	// choose the highest zoom
	float Zoom = std::max(ZoomX, ZoomY);
	// zoom out to maximum 10 percent of the current zoom for 70 velocity
	float Diff = std::clamp(MapValue(70.0f, 15.0f, Zoom * 0.10f, 0.0f, Vel), 0.0f, Zoom * 0.10f);
	// zoom should stay between 1.1 and 20.0
	Zoom = std::clamp(Zoom + Diff, 1.1f, 20.0f);
	// dont go below default zoom
	Zoom = std::max(CCamera::ZoomStepsToValue(g_Config.m_ClDefaultZoom - 10), Zoom);
	// add the user preference
	Zoom -= Zoom * 0.1f * m_MultiViewPersonalZoom;
	m_MultiView.m_OldPersonalZoom = m_MultiViewPersonalZoom;

	return Zoom;
}

float CGameClient::MapValue(float MaxValue, float MinValue, float MaxRange, float MinRange, float Value)
{
	return (MaxRange - MinRange) / (MaxValue - MinValue) * (Value - MinValue) + MinRange;
}

void CGameClient::ResetSelfCam()
{
	std::fill(std::begin(m_aSelfCamId), std::end(m_aSelfCamId), false);
	m_SelfCamOffset = vec2(0.0f, 0.0f);
	m_SelfCamZooming = false;
	m_SelfCamGroup = vec2(0.0f, 0.0f);
	m_SelfCamPan = vec2(0.0f, 0.0f);
	m_SelfCamPanVel = vec2(0.0f, 0.0f);
	m_SelfCamVel = vec2(0.0f, 0.0f);
	m_SelfCamZoomValue = 1.0f;
	m_SelfCamZoomVel = 0.0f;
	m_SelfCamLastPos = vec2(0.0f, 0.0f);
}

// critically damped spring: starts and stops softly, never overshoots and does not depend on the frame rate
static float SelfCamDamp(float Current, float Target, float &Velocity, float SmoothTime, float DeltaTime)
{
	const float Omega = 2.0f / SmoothTime;
	const float x = Omega * DeltaTime;
	const float Decay = 1.0f / (1.0f + x + 0.48f * x * x + 0.235f * x * x * x);
	const float Change = Current - Target;
	const float Temp = (Velocity + Omega * Change) * DeltaTime;
	Velocity = (Velocity - Omega * Temp) * Decay;
	return Target + (Change + Temp) * Decay;
}

void CGameClient::UpdateSelfCam()
{
	const float Time = std::min(Client()->RenderFrameTime(), 0.1f);
	const float Blend = 1.0f - std::exp(-Time * g_Config.m_ClSelfCamSpeed);
	const int LocalId = m_Snap.m_LocalClientId;
	if(!g_Config.m_ClSelfCam || m_Snap.m_SpecInfo.m_Active || !m_Snap.m_pLocalCharacter || LocalId < 0)
	{
		// glide back to the own tee, the camera restores the zoom of the user by itself
		if(m_Snap.m_SpecInfo.m_Active)
			m_SelfCamOffset = vec2(0.0f, 0.0f);
		else
			m_SelfCamOffset += (vec2(0.0f, 0.0f) - m_SelfCamOffset) * Blend;
		m_SelfCamGroup = vec2(0.0f, 0.0f);
		m_SelfCamPan = m_SelfCamOffset;
		m_SelfCamPanVel = vec2(0.0f, 0.0f);
		m_SelfCamVel = vec2(0.0f, 0.0f);
		m_SelfCamZooming = false;
		return;
	}

	// forget players who left the server
	for(int ClientId = 0; ClientId < MAX_CLIENTS; ClientId++)
	{
		if(!m_Snap.m_apPlayerInfos[ClientId])
			m_aSelfCamId[ClientId] = false;
	}

	// without a selection everyone nearby is framed (only the own team if you are in one)
	const bool HasSelection = std::any_of(std::begin(m_aSelfCamId), std::end(m_aSelfCamId), [](bool IsSet) { return IsSet; });
	const int LocalTeam = m_Teams.Team(LocalId);
	const float MaxDistance = g_Config.m_ClSelfCamDistance * 32.0f;
	vec2 MinPos = m_LocalCharacterPos;
	vec2 MaxPos = m_LocalCharacterPos;
	for(int ClientId = 0; ClientId < MAX_CLIENTS; ClientId++)
	{
		if(!g_Config.m_ClSelfCamOthers || ClientId == LocalId || !m_Snap.m_aCharacters[ClientId].m_Active)
			continue;
		if(HasSelection ? !m_aSelfCamId[ClientId] : (LocalTeam != TEAM_FLOCK && m_Teams.Team(ClientId) != LocalTeam))
			continue;
		const vec2 Pos = m_aClients[ClientId].m_RenderPos;
		if(distance(Pos, m_LocalCharacterPos) > MaxDistance)
			continue;
		MinPos.x = std::min(MinPos.x, Pos.x);
		MinPos.y = std::min(MinPos.y, Pos.y);
		MaxPos.x = std::max(MaxPos.x, Pos.x);
		MaxPos.y = std::max(MaxPos.y, Pos.y);
	}

	float Width, Height;
	Graphics()->CalcScreenParams(Graphics()->ScreenAspect(), 1.0f, &Width, &Height);

	// the own movement, smoothed so that bumps, jumps and hook pulls do not shake the view
	if(distance(m_SelfCamLastPos, m_LocalCharacterPos) > 600.0f)
	{
		// teleport or respawn
		m_SelfCamVel = vec2(0.0f, 0.0f);
		m_SelfCamPan = vec2(0.0f, 0.0f);
		m_SelfCamPanVel = vec2(0.0f, 0.0f);
	}
	else
		m_SelfCamVel += (m_PredictedChar.m_Vel - m_SelfCamVel) * (1.0f - std::exp(-Time * 4.0f));
	m_SelfCamLastPos = m_LocalCharacterPos;

	// slow movement and normal jumps do not move the camera at all
	const auto Deadzone = [](float Value, float Zone) {
		return Value > Zone ? Value - Zone : (Value < -Zone ? Value + Zone : 0.0f);
	};
	const float Look = g_Config.m_ClSelfCamLook * 0.36f;
	vec2 PanTarget = vec2(Deadzone(m_SelfCamVel.x, 4.0f) * Look, Deadzone(m_SelfCamVel.y, 14.0f) * Look * 0.6f);

	float Zoom = m_Camera.m_Zoom;
	const float SmoothTime = mix(0.2f, 1.0f, g_Config.m_ClSelfCamSmooth / 100.0f);
	if(g_Config.m_ClSelfCamZoom && m_Camera.ZoomAllowed())
	{
		if(!m_SelfCamZooming)
		{
			m_SelfCamZoomValue = m_Camera.m_Zoom;
			m_SelfCamZoomVel = 0.0f;
		}
		const float Margin = 360.0f;
		const float Needed = std::max((MaxPos.x - MinPos.x + Margin) / Width, (MaxPos.y - MinPos.y + Margin) / Height);
		// zooms out a bit while moving fast
		const float Fast = std::clamp((length(m_SelfCamVel) - 6.0f) / 18.0f, 0.0f, 1.0f);
		const float SpeedZoom = m_Camera.m_UserZoomTarget * (1.0f + g_Config.m_ClSelfCamSpeedZoom / 100.0f * Fast);
		const float Target = std::max({m_Camera.m_UserZoomTarget, Needed, SpeedZoom});
		m_SelfCamZoomValue = SelfCamDamp(m_SelfCamZoomValue, Target, m_SelfCamZoomVel, SmoothTime + 0.2f, Time);
		m_SelfCamZooming = true;
		// set directly: restarting the zoom animation of the camera every frame would stutter
		m_Camera.m_Zoom = m_SelfCamZoomValue;
		m_Camera.m_Zooming = false;
		Zoom = m_SelfCamZoomValue;
	}
	else
		m_SelfCamZooming = false;

	PanTarget.x = std::clamp(PanTarget.x, -0.25f * Width * Zoom, 0.25f * Width * Zoom);
	PanTarget.y = std::clamp(PanTarget.y, -0.22f * Height * Zoom, 0.22f * Height * Zoom);
	m_SelfCamPan.x = SelfCamDamp(m_SelfCamPan.x, PanTarget.x, m_SelfCamPanVel.x, SmoothTime, Time);
	m_SelfCamPan.y = SelfCamDamp(m_SelfCamPan.y, PanTarget.y, m_SelfCamPanVel.y, SmoothTime, Time);

	const vec2 Group = (MinPos + MaxPos) / 2.0f - m_LocalCharacterPos;
	m_SelfCamGroup += (Group - m_SelfCamGroup) * Blend;

	// the own tee always stays on the screen
	vec2 Offset = m_SelfCamGroup + m_SelfCamPan;
	Offset.x = std::clamp(Offset.x, -0.38f * Width * Zoom, 0.38f * Width * Zoom);
	Offset.y = std::clamp(Offset.y, -0.38f * Height * Zoom, 0.38f * Height * Zoom);
	m_SelfCamOffset = Offset;
}
