#ifndef GAME_CLIENT_COMPONENTS_DDSTATS_H
#define GAME_CLIENT_COMPONENTS_DDSTATS_H

#include <engine/http.h>
#include <engine/shared/jobs.h>

#include <game/client/component.h>

#include <cstdint>
#include <memory>

// Player statistics from ddstats.tw with the official ddnet.org JSON as fallback.
// Requests run in the background, parsing runs in a job, results are cached.
class CDdStats : public CComponent
{
public:
	enum class EState
	{
		IDLE,
		LOADING,
		READY,
		FAILED,
	};
	enum class ESource
	{
		DDSTATS,
		DDNET,
	};

	struct SRank
	{
		int64_t m_Points = -1; // -1: unknown
		int64_t m_Rank = -1;
	};

	// Fixed size, so showing it never allocates.
	struct SPlayer
	{
		ESource m_Source = ESource::DDSTATS;
		char m_aName[64] = "";
		char m_aClan[64] = "";
		SRank m_Total;
		SRank m_Rank;
		SRank m_TeamRank;
		SRank m_Year;
		SRank m_Month;
		SRank m_Week;
		int64_t m_SecondsTotal = -1; // ddstats only
		int64_t m_HoursPastYear = -1; // ddnet only
		int m_Finishes = -1;
		int m_Top10 = -1;
		int m_Top1 = -1;
		char m_aFavoriteMap[128] = "";
		char m_aFavoriteCategory[64] = "";
		char m_aFavoriteServer[16] = "";
		char m_aPlayingSince[32] = "";
	};

private:
	struct SEntry
	{
		char m_aName[64] = "";
		EState m_State = EState::IDLE;
		float m_Time = 0.0f; // when it was finished
		SPlayer m_Player;
		char m_aError[128] = "";
	};

	class CParseJob : public IJob
	{
		std::shared_ptr<IHttpRequest> m_pRequest;
		void Run() override;

	public:
		const ESource m_Source;
		SPlayer m_Player;
		bool m_Valid = false;
		CParseJob(std::shared_ptr<IHttpRequest> pRequest, ESource Source);
	};

	static constexpr int CACHE_SIZE = 16;
	SEntry m_aCache[CACHE_SIZE];
	int m_Current = -1;
	int m_Pending = -1; // entry that is being loaded
	ESource m_PendingSource = ESource::DDSTATS;
	std::shared_ptr<IHttpRequest> m_pRequest;
	std::shared_ptr<CParseJob> m_pJob;
	char m_aPrimaryError[64] = "";

	void StartRequest(ESource Source);
	void Fail(const char *pReason);
	void Abort();

public:
	int Sizeof() const override { return sizeof(*this); }
	void OnRender() override;
	void OnShutdown() override { Abort(); }

	// Shows the player, from the cache if it is fresh enough.
	void Request(const char *pName, bool Force = false);

	EState State() const { return m_Current < 0 ? EState::IDLE : m_aCache[m_Current].m_State; }
	const char *Name() const { return m_Current < 0 ? "" : m_aCache[m_Current].m_aName; }
	const char *Error() const { return m_Current < 0 ? "" : m_aCache[m_Current].m_aError; }
	const SPlayer *Player() const { return State() == EState::READY ? &m_aCache[m_Current].m_Player : nullptr; }
};

#endif
