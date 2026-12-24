#include "ddstats.h"

#include <base/str.h>

#include <engine/client.h>
#include <engine/engine.h>
#include <engine/external/json-parser/json.h>

#include <game/client/gameclient.h>

#include <algorithm>

namespace
{

	constexpr float CACHE_SECONDS = 600.0f;
	constexpr float ERROR_SECONDS = 30.0f;

	int64_t Number(const json_value &Value)
	{
		if(Value.type == json_integer)
			return Value.u.integer;
		if(Value.type == json_double)
			return (int64_t)Value.u.dbl;
		return -1;
	}

	template<size_t Size>
	void String(char (&aBuf)[Size], const json_value &Value)
	{
		if(Value.type == json_string)
			str_copy(aBuf, Value.u.string.ptr);
	}

	CDdStats::SRank Rank(const json_value &Value)
	{
		CDdStats::SRank Result;
		if(Value.type == json_object)
		{
			Result.m_Points = Number(Value["points"]);
			Result.m_Rank = Number(Value["rank"]);
		}
		return Result;
	}

	// key with the most played time in a list like [{"key": .., "seconds_played": ..}]
	template<size_t Size>
	void MostPlayed(char (&aBuf)[Size], const json_value &List, const char *pKey)
	{
		if(List.type != json_array)
			return;
		int64_t Best = 0;
		for(unsigned i = 0; i < List.u.array.length; i++)
		{
			const int64_t Seconds = Number(List[i]["seconds_played"]);
			if(Seconds > Best)
			{
				Best = Seconds;
				String(aBuf, List[i][pKey]);
			}
		}
	}

	void AddTopMap(CDdStats::SPlayer &Player, const char *pName, int64_t Seconds)
	{
		int Pos = Player.m_NumTopMaps;
		while(Pos > 0 && Player.m_aTopMaps[Pos - 1].m_Seconds < Seconds)
			Pos--;
		if(Pos >= CDdStats::MAX_TOP_MAPS)
			return;
		Player.m_NumTopMaps = std::min(Player.m_NumTopMaps + 1, CDdStats::MAX_TOP_MAPS);
		for(int i = Player.m_NumTopMaps - 1; i > Pos; i--)
			Player.m_aTopMaps[i] = Player.m_aTopMaps[i - 1];
		str_copy(Player.m_aTopMaps[Pos].m_aName, pName);
		Player.m_aTopMaps[Pos].m_Seconds = Seconds;
	}

	// pDate starts with YYYY-MM, only the latest months are kept
	void AddMonth(CDdStats::SPlayer &Player, const char *pDate, float Hours)
	{
		char aMonth[8];
		str_copy(aMonth, pDate);
		int Pos = 0;
		while(Pos < Player.m_NumMonths && str_comp(Player.m_aMonths[Pos].m_aMonth, aMonth) < 0)
			Pos++;
		if(Pos < Player.m_NumMonths && str_comp(Player.m_aMonths[Pos].m_aMonth, aMonth) == 0)
		{
			Player.m_aMonths[Pos].m_Hours += Hours;
			return;
		}
		if(Player.m_NumMonths == CDdStats::MAX_MONTHS)
		{
			if(Pos == 0)
				return;
			for(int i = 1; i < Pos; i++)
				Player.m_aMonths[i - 1] = Player.m_aMonths[i];
			Pos--;
		}
		else
		{
			for(int i = Player.m_NumMonths; i > Pos; i--)
				Player.m_aMonths[i] = Player.m_aMonths[i - 1];
			Player.m_NumMonths++;
		}
		str_copy(Player.m_aMonths[Pos].m_aMonth, aMonth);
		Player.m_aMonths[Pos].m_Hours = Hours;
	}

	void AddRecent(CDdStats::SPlayer &Player, const char *pDate, const char *pMap, int64_t Seconds)
	{
		CDdStats::SRecent Entry;
		str_copy(Entry.m_aDate, pDate);
		str_copy(Entry.m_aMap, pMap);
		Entry.m_Seconds = Seconds;
		int Pos = Player.m_NumRecent;
		while(Pos > 0 && str_comp(Player.m_aRecent[Pos - 1].m_aDate, Entry.m_aDate) < 0)
			Pos--;
		if(Pos >= CDdStats::MAX_RECENT)
			return;
		Player.m_NumRecent = std::min(Player.m_NumRecent + 1, CDdStats::MAX_RECENT);
		for(int i = Player.m_NumRecent - 1; i > Pos; i--)
			Player.m_aRecent[i] = Player.m_aRecent[i - 1];
		Player.m_aRecent[Pos] = Entry;
	}

	// maps, months and latest days of a ddstats answer
	void ParseDdStatsActivity(const json_value &Root, CDdStats::SPlayer &Player)
	{
		const json_value &Maps = Root["most_played_maps"];
		if(Maps.type == json_array)
		{
			for(unsigned i = 0; i < Maps.u.array.length; i++)
			{
				const json_value &Name = Maps[i]["map_name"];
				const int64_t Seconds = Number(Maps[i]["seconds_played"]);
				if(Name.type == json_string && Seconds > 0)
					AddTopMap(Player, Name.u.string.ptr, Seconds);
			}
		}
		const json_value &Months = Root["playtime_per_month"];
		if(Months.type == json_array)
		{
			for(unsigned i = 0; i < Months.u.array.length; i++)
			{
				const json_value &Month = Months[i]["year_month"];
				const int64_t Seconds = Number(Months[i]["seconds_played"]);
				if(Month.type == json_string && Seconds >= 0)
					AddMonth(Player, Month.u.string.ptr, Seconds / 3600.0f);
			}
		}
		const json_value &Recent = Root["recent_activity"];
		if(Recent.type == json_array)
		{
			for(unsigned i = 0; i < Recent.u.array.length; i++)
			{
				const json_value &Date = Recent[i]["date"];
				const json_value &Map = Recent[i]["map_name"];
				if(Date.type == json_string && Map.type == json_string)
					AddRecent(Player, Date.u.string.ptr, Map.u.string.ptr, Number(Recent[i]["seconds_played"]));
			}
		}
	}

	bool ParseDdStats(const json_value &Root, CDdStats::SPlayer &Player)
	{
		const json_value &Profile = Root["profile"];
		if(Profile.type != json_object || Profile["name"].type != json_string || Number(Profile["points"]) < 0)
			return false;
		String(Player.m_aName, Profile["name"]);
		String(Player.m_aClan, Profile["clan"]);
		Player.m_Total.m_Points = Number(Profile["points"]);

		const json_value &Points = Root["points"];
		Player.m_Rank = Rank(Points["points"]["Total"]);
		Player.m_TeamRank = Rank(Points["team_points"]["Total"]);
		Player.m_Year = Rank(Points["yearly_points"]);
		Player.m_Month = Rank(Points["monthly_points"]);
		Player.m_Week = Rank(Points["weekly_points"]);

		const json_value &Activity = Root["general_activity"];
		Player.m_SecondsTotal = Number(Activity["total_seconds_played"]);
		String(Player.m_aPlayingSince, Activity["start_of_playtime"]);

		if(Root["finishes"].type == json_array)
			Player.m_Finishes = Root["finishes"].u.array.length;
		const json_value &Top10 = Root["all_top_10s"];
		if(Top10.type == json_array)
		{
			Player.m_Top10 = Top10.u.array.length;
			Player.m_Top1 = 0;
			for(unsigned i = 0; i < Top10.u.array.length; i++)
				if(Number(Top10[i]["rank"]) == 1)
					Player.m_Top1++;
		}
		ParseDdStatsActivity(Root, Player);
		if(Player.m_NumTopMaps > 0)
			str_copy(Player.m_aFavoriteMap, Player.m_aTopMaps[0].m_aName);
		MostPlayed(Player.m_aFavoriteCategory, Root["most_played_categories"], "key");
		return true;
	}

	bool ParseDdNet(const json_value &Root, CDdStats::SPlayer &Player)
	{
		const json_value &Points = Root["points"];
		if(Root["player"].type != json_string || Points.type != json_object)
			return false;
		String(Player.m_aName, Root["player"]);
		Player.m_Total.m_Points = Number(Points["points"]);
		Player.m_Rank = Rank(Root["rank"]);
		// "points" is missing for players without a single point
		if(Player.m_Total.m_Points < 0)
			Player.m_Total.m_Points = 0;
		Player.m_TeamRank = Rank(Root["team_rank"]);
		Player.m_Year = Rank(Root["points_last_year"]);
		Player.m_Month = Rank(Root["points_last_month"]);
		Player.m_Week = Rank(Root["points_last_week"]);
		Player.m_HoursPastYear = Number(Root["hours_played_past_365_days"]);
		String(Player.m_aFavoriteServer, Root["favorite_server"]["server"]);
		const json_value &Days = Root["activity"];
		if(Days.type == json_array)
		{
			for(unsigned i = 0; i < Days.u.array.length; i++)
			{
				const json_value &Date = Days[i]["date"];
				const int64_t Hours = Number(Days[i]["hours_played"]);
				if(Date.type == json_string && Hours >= 0)
					AddMonth(Player, Date.u.string.ptr, (float)Hours);
			}
		}
		return true;
	}

} // namespace

CDdStats::CParseJob::CParseJob(std::shared_ptr<IHttpRequest> pRequest, ESource Source) :
	m_pRequest(std::move(pRequest)),
	m_Source(Source)
{
}

void CDdStats::CParseJob::Run()
{
	json_value *pRoot = m_pRequest->ResultJson();
	if(!pRoot)
		return;
	m_Player.m_Source = m_Source;
	if(pRoot->type == json_object)
		m_Valid = m_Source == ESource::DDSTATS ? ParseDdStats(*pRoot, m_Player) : ParseDdNet(*pRoot, m_Player);
	json_value_free(pRoot);
}

void CDdStats::Abort()
{
	if(m_pRequest)
		m_pRequest->Abort();
	m_pRequest = nullptr;
	m_pJob = nullptr; // a running job keeps itself alive, its result is ignored
	m_Pending = -1;
}

void CDdStats::Request(const char *pName, bool Force)
{
	if(pName[0] == '\0')
		return;
	const float Now = Client()->LocalTime();

	int Slot = -1;
	int Oldest = 0;
	for(int i = 0; i < CACHE_SIZE; i++)
	{
		if(str_comp(m_aCache[i].m_aName, pName) == 0)
			Slot = i;
		if(m_aCache[i].m_Time < m_aCache[Oldest].m_Time)
			Oldest = i;
	}
	if(Slot >= 0)
	{
		const SEntry &Entry = m_aCache[Slot];
		m_Current = Slot;
		if(Slot == m_Pending)
			return;
		const float MaxAge = Entry.m_State == EState::READY ? CACHE_SECONDS : ERROR_SECONDS;
		if(!Force && Entry.m_State != EState::IDLE && Now - Entry.m_Time < MaxAge)
			return;
	}
	else
		Slot = Oldest;

	// only one player is loaded at a time, an interrupted one is requested again later
	if(m_Pending >= 0)
		m_aCache[m_Pending].m_State = EState::IDLE;
	Abort();

	SEntry &Entry = m_aCache[Slot];
	str_copy(Entry.m_aName, pName);
	Entry.m_State = EState::LOADING;
	Entry.m_Time = Now;
	Entry.m_aError[0] = '\0';
	m_Current = m_Pending = Slot;
	StartRequest(ESource::DDSTATS);
}

void CDdStats::StartRequest(ESource Source)
{
	char aName[256];
	EscapeUrl(aName, m_aCache[m_Pending].m_aName);
	char aUrl[384];
	if(Source == ESource::DDSTATS)
		str_format(aUrl, sizeof(aUrl), "https://ddstats.tw/player/json?player=%s", aName);
	else
		str_format(aUrl, sizeof(aUrl), "https://ddnet.org/players/?json2=%s", aName);
	m_PendingSource = Source;
	m_pRequest = HttpGet(aUrl);
	m_pRequest->WriteToMemory();
	m_pRequest->Timeout(CTimeout{4000, 15000, 500, 5});
	m_pRequest->MaxResponseSize(16 * 1024 * 1024);
	m_pRequest->LogProgress(HTTPLOG::FAILURE);
	Http()->Run(m_pRequest);
}

void CDdStats::Fail(const char *pReason)
{
	if(m_PendingSource == ESource::DDSTATS)
	{
		str_copy(m_aPrimaryError, pReason);
		StartRequest(ESource::DDNET);
		return;
	}
	SEntry &Entry = m_aCache[m_Pending];
	Entry.m_State = EState::FAILED;
	Entry.m_Time = Client()->LocalTime();
	str_format(Entry.m_aError, sizeof(Entry.m_aError), "ddstats.tw: %s, ddnet.org: %s", m_aPrimaryError, pReason);
	m_Pending = -1;
}

void CDdStats::OnRender()
{
	if(m_Pending < 0)
		return;

	if(m_pRequest)
	{
		const EHttpState HttpState = m_pRequest->State();
		if(HttpState == EHttpState::QUEUED || HttpState == EHttpState::RUNNING)
			return;
		std::shared_ptr<IHttpRequest> pRequest = std::move(m_pRequest);
		m_pRequest = nullptr;
		if(HttpState != EHttpState::DONE)
		{
			Fail("нет ответа");
			return;
		}
		m_pJob = std::make_shared<CParseJob>(std::move(pRequest), m_PendingSource);
		Engine()->AddJob(m_pJob);
		return;
	}

	if(!m_pJob || !m_pJob->Done())
		return;
	std::shared_ptr<CParseJob> pJob = std::move(m_pJob);
	m_pJob = nullptr;
	if(!pJob->m_Valid)
	{
		Fail(pJob->m_Source == ESource::DDNET ? "игрок не найден" : "неизвестный формат ответа");
		return;
	}
	SEntry &Entry = m_aCache[m_Pending];
	Entry.m_Player = pJob->m_Player;
	Entry.m_State = EState::READY;
	Entry.m_Time = Client()->LocalTime();
	m_Pending = -1;
}
